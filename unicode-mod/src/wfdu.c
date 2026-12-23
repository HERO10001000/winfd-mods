/*
 * wfdu - WinFD Unicode filename bridge (version.dll proxy)
 *
 * WinFD is an ANSI (CP932) program.  Characters that CP932 cannot represent
 * (emoji, accented latin, hangul, U+301C ...) are lost when Windows converts
 * file names for the A APIs, so such files cannot be opened.
 *
 * This DLL is loaded instead of the system version.dll (WinFD imports it).
 * It patches the import tables of WinFD and of the non-Microsoft DLLs it loads
 * (archiver DLLs, Susie plug-ins) so that file-name related A APIs go through
 * here.  Names are converted with an "escape" encoding:
 *
 *   - characters exactly representable in CP932 -> normal CP932 bytes
 *   - every other code point (also all PUA and lone surrogates) -> 4 bytes:
 *       two CP932 user-defined characters  [F0-F9][80-FC] [F0-F9][80-FC]
 *       value = idx1 * 1250 + idx2,  idx = (lead-0xF0)*125 + (trail-0x80)
 *
 * The escape bytes are a valid CP932 DBCS sequence, so WinFD handles them as
 * ordinary (gaiji) characters, and they are converted back to the real code
 * point whenever a path is handed to Windows (W APIs are used for that).
 */
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#define CP_SJIS 932

static HMODULE g_self, g_main, g_k32, g_kbase, g_sh32, g_gdi, g_user, g_realver;
static ULONG_PTR g_mainLo, g_mainHi;
static WCHAR g_windir[MAX_PATH];
static int g_windirLen;
static CRITICAL_SECTION g_cs;
static HANDLE g_log = INVALID_HANDLE_VALUE;

/* ------------------------------------------------------------------ util */
static void *xalloc(SIZE_T n) { return HeapAlloc(GetProcessHeap(), 0, n ? n : 1); }
static void xfree(void *p) { if (p) { DWORD e = GetLastError(); HeapFree(GetProcessHeap(), 0, p); SetLastError(e); } }

static void logf(const char *fmt, ...)
{
    if (g_log == INVALID_HANDLE_VALUE) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt);
    int n = wvsprintfA(buf, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 3) n = (int)sizeof(buf) - 3;
    buf[n++] = '\r'; buf[n++] = '\n';
    DWORD e = GetLastError(), w;
    WriteFile(g_log, buf, n, &w, NULL);
    SetLastError(e);
}

/* ------------------------------------------------------------- encoding */
static unsigned short g_map[65536];   /* 0 unknown, 1 escape, 0x180-0x1FF single byte, >=0x8140 DBCS */

static unsigned short probe(unsigned cp)
{
    if ((cp >= 0xE000 && cp <= 0xF8FF) || (cp >= 0xD800 && cp <= 0xDFFF)) return 1;
    WCHAR c = (WCHAR)cp, back[2];
    char b[4];
    BOOL used = FALSE;
    int n = WideCharToMultiByte(CP_SJIS, WC_NO_BEST_FIT_CHARS, &c, 1, b, 4, NULL, &used);
    if (n <= 0 || used) return 1;
    int k = MultiByteToWideChar(CP_SJIS, MB_ERR_INVALID_CHARS, b, n, back, 2);
    if (k != 1 || back[0] != c) return 1;
    if (n == 1) return (unsigned short)(0x100 | (unsigned char)b[0]);
    if (n == 2) return (unsigned short)(((unsigned char)b[0] << 8) | (unsigned char)b[1]);
    return 1;
}

static int esc(unsigned cp, unsigned char *o)
{
    unsigned hi = cp / 1250, lo = cp % 1250;
    o[0] = (unsigned char)(0xF0 + hi / 125); o[1] = (unsigned char)(0x80 + hi % 125);
    o[2] = (unsigned char)(0xF0 + lo / 125); o[3] = (unsigned char)(0x80 + lo % 125);
    return 4;
}

/* one character of UTF-16 -> escaped CP932, returns byte count */
static int conv1(const WCHAR *s, int avail, unsigned char *o, int *used)
{
    unsigned cp = s[0];
    *used = 1;
    if (cp < 0x80) { o[0] = (unsigned char)cp; return 1; }
    if (cp >= 0xD800 && cp <= 0xDBFF && avail >= 2 && s[1] >= 0xDC00 && s[1] <= 0xDFFF) {
        *used = 2;
        return esc(0x10000 + ((cp - 0xD800) << 10) + (s[1] - 0xDC00), o);
    }
    unsigned short m = g_map[cp];
    if (!m) g_map[cp] = m = probe(cp);
    if (m == 1) return esc(cp, o);
    if (m < 0x200) { o[0] = (unsigned char)m; return 1; }
    o[0] = (unsigned char)(m >> 8); o[1] = (unsigned char)m;
    return 2;
}

/* UTF-16 -> escaped CP932.  srclen -1 = NUL terminated (NUL is converted).
   dst NULL / dstsize 0 -> returns required size.  0 on insufficient buffer. */
static int w2a(const WCHAR *src, int srclen, char *dst, int dstsize)
{
    if (srclen < 0) srclen = lstrlenW(src) + 1;
    int pos = 0;
    for (int i = 0; i < srclen;) {
        unsigned char t[4];
        int used, n = conv1(src + i, srclen - i, t, &used);
        if (dst && dstsize) {
            if (pos + n > dstsize) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
            for (int k = 0; k < n; k++) dst[pos + k] = (char)t[k];
        }
        pos += n;
        i += used;
    }
    return pos;
}

static int is_lead(unsigned char b) { return (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC); }

/* Long-name tokens.  A name whose escaped form does not fit in MAX_PATH bytes
   (WIN32_FIND_DATAA.cFileName) is shown to WinFD as an alias:
       head + TOKEN + extension
   TOKEN is an escape with a value above U+10FFFF (0x110000 + id); the table
   keeps the omitted middle part, and a2w puts it back, so the alias works
   everywhere a path is handed to Windows.  Tokens live only in this process. */
#define TOK_BASE 0x110000u
#define TOK_LIMIT (1562500u - TOK_BASE)     /* escape values go up to 1249*1250+1249 */
typedef struct { DWORD h; int n; WCHAR *s; } TOKENT;
static TOKENT *g_tok;
static volatile LONG g_ntok;
static int g_captok, *g_tokix, g_tokixsz;
static SRWLOCK g_toklock = SRWLOCK_INIT;

static DWORD tok_hash(const WCHAR *s, int n)
{
    DWORD h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= s[i]; h *= 16777619u; }
    return h;
}

static int tok_get(unsigned id, const WCHAR **s)
{
    int r = -1;
    AcquireSRWLockShared(&g_toklock);
    if (id < (unsigned)g_ntok) { *s = g_tok[id].s; r = g_tok[id].n; }
    ReleaseSRWLockShared(&g_toklock);
    return r;
}

static int tok_add(const WCHAR *s, int n)
{
    DWORD h = tok_hash(s, n);
    int id = -1;
    AcquireSRWLockExclusive(&g_toklock);
    if (g_tokixsz) {
        for (int k = (int)(h & (DWORD)(g_tokixsz - 1));; k = (k + 1) & (g_tokixsz - 1)) {
            int e = g_tokix[k] - 1;
            if (e < 0) break;
            if (g_tok[e].h == h && g_tok[e].n == n && !memcmp(g_tok[e].s, s, n * sizeof(WCHAR))) { id = e; goto done; }
        }
    }
    if ((unsigned)g_ntok >= TOK_LIMIT) goto done;
    if (g_ntok == g_captok) {
        int nc = g_captok ? g_captok * 2 : 64;
        TOKENT *t = (TOKENT *)xalloc(nc * sizeof(TOKENT));
        if (g_ntok) memcpy(t, g_tok, g_ntok * sizeof(TOKENT));
        TOKENT *old = g_tok; g_tok = t; g_captok = nc;
        xfree(old);
    }
    if ((g_ntok + 1) * 2 > g_tokixsz) {
        int ns = g_tokixsz ? g_tokixsz * 2 : 128;
        int *ix = (int *)xalloc(ns * sizeof(int));
        memset(ix, 0, ns * sizeof(int));
        for (int e = 0; e < g_ntok; e++) {
            int k = (int)(g_tok[e].h & (DWORD)(ns - 1));
            while (ix[k]) k = (k + 1) & (ns - 1);
            ix[k] = e + 1;
        }
        xfree(g_tokix); g_tokix = ix; g_tokixsz = ns;
    }
    id = g_ntok;
    g_tok[id].h = h; g_tok[id].n = n;
    g_tok[id].s = (WCHAR *)xalloc((n + 1) * sizeof(WCHAR));
    memcpy(g_tok[id].s, s, n * sizeof(WCHAR)); g_tok[id].s[n] = 0;
    {
        int k = (int)(h & (DWORD)(g_tokixsz - 1));
        while (g_tokix[k]) k = (k + 1) & (g_tokixsz - 1);
        g_tokix[k] = id + 1;
    }
    InterlockedIncrement(&g_ntok);
done:
    ReleaseSRWLockExclusive(&g_toklock);
    return id;
}

/* returns 1 for an escaped character (*cp <= 0x10FFFF) or a known token (*cp > 0x10FFFF) */
static int esc_at(const unsigned char *s, int i, int len, unsigned *cp)
{
    if (i + 3 >= len) return 0;
    if (s[i] < 0xF0 || s[i] > 0xF9 || s[i + 1] < 0x80 || s[i + 1] > 0xFC) return 0;
    if (s[i + 2] < 0xF0 || s[i + 2] > 0xF9 || s[i + 3] < 0x80 || s[i + 3] > 0xFC) return 0;
    unsigned hi = (s[i] - 0xF0) * 125 + (s[i + 1] - 0x80);
    unsigned lo = (s[i + 2] - 0xF0) * 125 + (s[i + 3] - 0x80);
    unsigned v = hi * 1250 + lo;
    if (v > 0x10FFFF && v - TOK_BASE >= (unsigned)g_ntok) return 0;
    *cp = v;
    return 1;
}

static int has_esc_bytes(const char *s, int len)
{
    const unsigned char *u = (const unsigned char *)s;
    if (len < 0) { for (; *u; u++) if (*u >= 0xF0 && *u <= 0xF9) return 1; return 0; }
    for (int i = 0; i < len; i++) if (u[i] >= 0xF0 && u[i] <= 0xF9) return 1;
    return 0;
}

/* escaped CP932 -> UTF-16. srclen -1 = NUL terminated (NUL converted). */
static int a2w_flags(const char *src, int srclen, WCHAR *dst, int dstsize, DWORD mbflags)
{
    const unsigned char *s = (const unsigned char *)src;
    if (srclen < 0) srclen = lstrlenA(src) + 1;
    int pos = 0, i = 0;
    while (i < srclen) {
        unsigned cp;
        if (esc_at(s, i, srclen, &cp)) {
            if (cp > 0x10FFFF) {                  /* long-name token: the omitted middle */
                const WCHAR *t; int n = tok_get(cp - TOK_BASE, &t);
                if (n < 0) n = 0;
                if (dst && dstsize) {
                    if (pos + n > dstsize) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
                    memcpy(dst + pos, t, n * sizeof(WCHAR));
                }
                pos += n; i += 4;
                continue;
            }
            WCHAR t[2]; int n;
            if (cp >= 0x10000) { cp -= 0x10000; t[0] = (WCHAR)(0xD800 + (cp >> 10)); t[1] = (WCHAR)(0xDC00 + (cp & 0x3FF)); n = 2; }
            else { t[0] = (WCHAR)cp; n = 1; }
            if (dst && dstsize) {
                if (pos + n > dstsize) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
                for (int k = 0; k < n; k++) dst[pos + k] = t[k];
            }
            pos += n; i += 4;
            continue;
        }
        int start = i;
        while (i < srclen && !esc_at(s, i, srclen, &cp)) i += (is_lead(s[i]) && i + 1 < srclen) ? 2 : 1;
        int n = MultiByteToWideChar(CP_SJIS, mbflags, src + start, i - start,
                                    (dst && dstsize) ? dst + pos : NULL,
                                    (dst && dstsize) ? dstsize - pos : 0);
        if (n <= 0) return 0;
        pos += n;
    }
    return pos;
}
static int a2w(const char *src, int srclen, WCHAR *dst, int dstsize) { return a2w_flags(src, srclen, dst, dstsize, 0); }

static WCHAR *dupw(const char *s)
{
    if (!s) return NULL;
    int n = a2w(s, -1, NULL, 0);
    WCHAR *w = (WCHAR *)xalloc((SIZE_T)(n > 0 ? n : 1) * sizeof(WCHAR));
    if (n <= 0 || !a2w(s, -1, w, n)) w[0] = 0;
    return w;
}

static WCHAR *dupw_multi(const char *s)
{
    if (!s) return NULL;
    const char *p = s;
    while (*p) p += lstrlenA(p) + 1;
    int len = (int)(p - s) + 1;
    int n = a2w(s, len, NULL, 0);
    WCHAR *w = (WCHAR *)xalloc((SIZE_T)(n + 1) * sizeof(WCHAR));
    if (n <= 0 || !a2w(s, len, w, n)) { w[0] = 0; w[1] = 0; }
    return w;
}

/* alias for one path component: head (as much as fits in cap bytes) + token
   + extension.  -1 if out of tokens. */
#define ALIAS_CAP 200
#define ALIAS_MIN 24          /* never shorten a component below this */
#define APATH_LIM 247         /* WinFD expects A paths below MAX_PATH; folders keep room for a 12-byte name like CreateDirectory */
static int is_combining(WCHAR ch);
static int alias_comp(const WCHAR *c, int n, char *o, int cap)
{
    int end = n, elen = 0;
    for (int k = n - 1; k > 0 && n - k <= 16; k--)
        if (c[k] == L'.') {
            int l = w2a(c + k, n - k, NULL, 0);
            if (l <= 48) { end = k; elen = l; }
            break;
        }
    int i = 0, plen = 0;
    while (i < end) {
        int step = (c[i] >= 0xD800 && c[i] <= 0xDBFF && i + 1 < end && c[i + 1] >= 0xDC00 && c[i + 1] <= 0xDFFF) ? 2 : 1;
        int b = w2a(c + i, step, NULL, 0);
        if (plen + b + 4 + elen > cap || i + step >= end) break;
        plen += b; i += step;
    }
    while (i > 0 && is_combining(c[i])) {      /* keep a base with its marks */
        i--;
        if (i > 0 && c[i] >= 0xDC00 && c[i] <= 0xDFFF && c[i - 1] >= 0xD800 && c[i - 1] <= 0xDBFF) i--;
    }
    int id = tok_add(c + i, end - i);
    if (id < 0) return -1;
    int pos = w2a(c, i, o, ALIAS_CAP + 8);
    pos += esc(TOK_BASE + (unsigned)id, (unsigned char *)o + pos);
    pos += w2a(c + end, n - end, o + pos, ALIAS_CAP + 8 - pos);
    return pos;
}

/* One component c[0..n) whose parent path takes par bytes (without the
   separator) in the A form.  WinFD was written for A paths of at most
   APATH_LIM bytes (more crashes it), so a component that is longer than 259
   bytes, or that would push the full path past APATH_LIM, becomes an alias.
   The result depends only on (component, par), so a name listed by
   FindFirstFileA and the same name inside a path from GetCurrentDirectoryA
   always get the same alias.  Returns the length written to o (size
   ALIAS_CAP + 8), or -1 when the plain form is to be used (length *plain). */
static int comp_out(const WCHAR *c, int n, int par, char *o, int *plain)
{
    int n0 = w2a(c, n, NULL, 0);
    *plain = n0;
    int avail = APATH_LIM - par - 1;
    if (n0 < MAX_PATH && n0 <= avail) return -1;
    int cap = avail / 2;                      /* leave half of the room for what is below */
    if (cap < ALIAS_MIN) cap = ALIAS_MIN;
    if (cap > ALIAS_CAP) cap = ALIAS_CAP;
    if (n0 <= cap) return -1;
    return alias_comp(c, n, o, cap);
}

/* w2a, but path components too long for WinFD become aliases (see TOK_BASE
   and comp_out).  Deterministic: the same path always gives the same result. */
static int w2a_names(const WCHAR *src, int srclen, char *dst, int dstsize)
{
    if (srclen < 0) srclen = lstrlenW(src) + 1;
    int pos = 0;
    for (int i = 0; i < srclen;) {
        int j = i;
        while (j < srclen && src[j] && src[j] != L'\\' && src[j] != L'/') j++;
        char al[ALIAS_CAP + 8];
        int n, a = (j > i) ? comp_out(src + i, j - i, pos > 0 ? pos - 1 : 0, al, &n) : -1;
        if (j == i) n = 0;
        if (a >= 0) {
            if (dst && dstsize) {
                if (pos + a > dstsize) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
                memcpy(dst + pos, al, a);
            }
            pos += a;
        } else if (j > i) {
            if (dst && dstsize) {
                if (pos + n > dstsize || !w2a(src + i, j - i, dst + pos, dstsize - pos)) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
            }
            pos += n;
        }
        if (j < srclen) {                          /* separator or NUL */
            if (dst && dstsize) {
                if (pos + 1 > dstsize) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
                dst[pos] = (char)src[j];
            }
            pos++; j++;
        }
        i = j;
    }
    return pos;
}

/* copy a W result into an A buffer of size cb; fallback to lossy if too long */
static void put_a(const WCHAR *w, char *dst, int cb)
{
    if (!dst || cb <= 0) return;
    if (!w2a_names(w, -1, dst, cb)) {
        if (!WideCharToMultiByte(CP_ACP, 0, w, -1, dst, cb, NULL, NULL)) dst[0] = 0;
        dst[cb - 1] = 0;
    }
}

/* ------------------------------------------------------- kernel32 hooks */
static WCHAR *dupwp(const char *s);
/* cFileName for a listing whose parent path is par bytes long (A form) */
static void name_a(const WCHAR *w, char *dst, int par)
{
    char al[ALIAS_CAP + 8];
    int n, k = comp_out(w, lstrlenW(w), par, al, &n);
    if (k >= 0 && k < MAX_PATH) { memcpy(dst, al, k); dst[k] = 0; return; }
    if (!w2a(w, -1, dst, MAX_PATH)) put_a(w, dst, MAX_PATH);
}

static void fd_w2a_par(const WIN32_FIND_DATAW *w, WIN32_FIND_DATAA *a, int par);
static void fd_w2a(const WIN32_FIND_DATAW *w, WIN32_FIND_DATAA *a) { fd_w2a_par(w, a, 0); }
static void fd_w2a_par(const WIN32_FIND_DATAW *w, WIN32_FIND_DATAA *a, int par)
{
    a->dwFileAttributes = w->dwFileAttributes;
    a->ftCreationTime = w->ftCreationTime;
    a->ftLastAccessTime = w->ftLastAccessTime;
    a->ftLastWriteTime = w->ftLastWriteTime;
    a->nFileSizeHigh = w->nFileSizeHigh;
    a->nFileSizeLow = w->nFileSizeLow;
    a->dwReserved0 = w->dwReserved0;
    a->dwReserved1 = w->dwReserved1;
    name_a(w->cFileName, a->cFileName, par);
    if (!w2a(w->cAlternateFileName, -1, a->cAlternateFileName, 14)) a->cAlternateFileName[0] = 0;
}

/* parent length (A bytes) of each open find handle, for FindNextFileA */
#define NFIND 64
static struct { HANDLE h; int par; } g_find[NFIND];
static int g_findNext;
static SRWLOCK g_findlock = SRWLOCK_INIT;
static int find_par(HANDLE h)
{
    int r = 0;
    AcquireSRWLockShared(&g_findlock);
    for (int i = 0; i < NFIND; i++) if (g_find[i].h == h) { r = g_find[i].par; break; }
    ReleaseSRWLockShared(&g_findlock);
    return r;
}
static void find_set(HANDLE h, int par)
{
    AcquireSRWLockExclusive(&g_findlock);
    int k = -1;
    for (int i = 0; i < NFIND; i++) if (g_find[i].h == h) { k = i; break; }
    if (k < 0) { k = g_findNext; g_findNext = (g_findNext + 1) % NFIND; }
    g_find[k].h = h; g_find[k].par = par;
    ReleaseSRWLockExclusive(&g_findlock);
}
static int pattern_par(const char *pat);

static HANDLE WINAPI H_FindFirstFileA(LPCSTR name, LPWIN32_FIND_DATAA fd)
{
    WCHAR *w = dupwp(name);
    WIN32_FIND_DATAW fw;
    HANDLE h = FindFirstFileW(w, &fw);
    xfree(w);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        int par = pattern_par(name);
        find_set(h, par);
        fd_w2a_par(&fw, fd, par);
        SetLastError(e);
    }
    return h;
}

static BOOL WINAPI H_FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA fd)
{
    WIN32_FIND_DATAW fw;
    BOOL r = FindNextFileW(h, &fw);
    if (r) fd_w2a_par(&fw, fd, find_par(h));
    return r;
}

static HANDLE WINAPI H_FindFirstFileExA(LPCSTR name, FINDEX_INFO_LEVELS lv, LPVOID fd, FINDEX_SEARCH_OPS op, LPVOID filt, DWORD fl)
{
    WCHAR *w = dupwp(name);
    WIN32_FIND_DATAW fw;
    HANDLE h = FindFirstFileExW(w, lv, &fw, op, filt, fl);
    xfree(w);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        int par = pattern_par(name);
        find_set(h, par);
        fd_w2a_par(&fw, (LPWIN32_FIND_DATAA)fd, par);
        SetLastError(e);
    }
    return h;
}

/* ---- long paths (v13)
   A folder whose full path is near MAX_PATH characters cannot be listed with
   the plain W APIs ("folder\*" is too long).  Paths handed to Windows get the
   \\?\ prefix when they are long, and a current directory too long for
   SetCurrentDirectoryW is kept here (g_vcwd) and used for relative paths. */
#define LONGP 240
static WCHAR *g_vcwd;                 /* virtual current directory, or NULL */
static SRWLOCK g_cwdlock = SRWLOCK_INIT;

static int is_rel(const WCHAR *w)
{
    if (!w[0]) return 0;
    if ((w[0] == L'\\' || w[0] == L'/')) return 0;          /* rooted / UNC */
    if (w[1] == L':') return 0;                               /* X: or X:\ */
    return 1;
}

/* absolute, normalized form of w (allocated), honoring g_vcwd; NULL on failure */
static WCHAR *full_w(const WCHAR *w)
{
    WCHAR *src = NULL;
    AcquireSRWLockShared(&g_cwdlock);
    if (g_vcwd && is_rel(w)) {
        int a = lstrlenW(g_vcwd), b = lstrlenW(w);
        src = (WCHAR *)xalloc((a + b + 2) * sizeof(WCHAR));
        lstrcpyW(src, g_vcwd);
        if (a && src[a - 1] != L'\\') lstrcatW(src, L"\\");
        lstrcatW(src, w);
    } else if (g_vcwd && (w[0] == L'\\' || w[0] == L'/') && w[1] != L'\\' && w[1] != L'/' && g_vcwd[1] == L':') {
        int b = lstrlenW(w);                                  /* "\x" = root of the current drive */
        src = (WCHAR *)xalloc((b + 3) * sizeof(WCHAR));
        src[0] = g_vcwd[0]; src[1] = L':'; lstrcpyW(src + 2, w);
    }
    ReleaseSRWLockShared(&g_cwdlock);
    const WCHAR *in = src ? src : w;
    DWORD n = GetFullPathNameW(in, 0, NULL, NULL);
    WCHAR *out = NULL;
    if (n) {
        out = (WCHAR *)xalloc((n + 1) * sizeof(WCHAR));
        DWORD r = GetFullPathNameW(in, n + 1, out, NULL);
        if (!r || r > n) { xfree(out); out = NULL; }
    }
    xfree(src);
    return out;
}

/* w (allocated by dupw) -> a form the W APIs accept even when long */
static WCHAR *lpfix(WCHAR *w)
{
    if (!w || !w[0]) return w;
    if (w[0] == L'\\' && w[1] == L'\\' && (w[2] == L'?' || w[2] == L'.') && w[3] == L'\\') return w;
    int vc = g_vcwd != NULL && is_rel(w);
    if (lstrlenW(w) < LONGP && !is_rel(w)) return w;
    WCHAR *f = full_w(w);
    if (!f) return w;
    int n = lstrlenW(f);
    if (n < LONGP) {                        /* short enough: keep what the caller gave */
        if (vc) { xfree(w); return f; }       /* ... unless it is relative to g_vcwd */
        xfree(f); return w;
    }
    WCHAR *o = (WCHAR *)xalloc((n + 8) * sizeof(WCHAR));
    if (f[0] == L'\\' && f[1] == L'\\') { lstrcpyW(o, L"\\\\?\\UNC\\"); lstrcatW(o, f + 2); }
    else if (f[1] == L':') { lstrcpyW(o, L"\\\\?\\"); lstrcatW(o, f); }
    else { xfree(o); xfree(f); return w; }
    xfree(f); xfree(w);
    return o;
}
static WCHAR *dupwp(const char *s) { return lpfix(dupw(s)); }

/* A length of the folder a find pattern lists (without the trailing separator) */
static int pattern_par(const char *pat)
{
    if (!pat) return 0;
    const unsigned char *u = (const unsigned char *)pat;
    int last = -1, len = lstrlenA(pat);
    for (int i = 0; i < len;) {
        if (u[i] == '\\' || u[i] == '/') last = i;
        i += (is_lead(u[i]) && i + 1 < len) ? 2 : 1;
    }
    int absolute = (u[0] == '\\' || u[0] == '/') || (len >= 2 && u[1] == ':' && (u[2] == '\\' || u[2] == '/'));
    if (absolute) return last > 0 ? last : 0;
    /* relative: the current directory, as WinFD sees it, plus the pattern's own folders */
    WCHAR *w = dupw(pat), *f = w ? full_w(w) : NULL;
    int r = 0;
    if (f) {
        int n = lstrlenW(f);
        while (n > 0 && f[n - 1] != L'\\' && f[n - 1] != L'/') n--;   /* drop the last part */
        if (n > 3) n--;                                                 /* and its separator */
        else if (n == 3) n = 2;                                         /* "X:\\" -> "X:" */
        r = w2a_names(f, n, NULL, 0);
    }
    xfree(f); xfree(w);
    return r;
}

static BOOL WINAPI H_SetCurrentDirectoryA(LPCSTR p)
{
    WCHAR *w = dupw(p);
    WCHAR *f = w ? full_w(w) : NULL;
    BOOL r = FALSE;
    /* WinFD's own path buffers overflow (crash) at about 290 bytes; aliases keep
       paths within APATH_LIM, but past many levels of very long names even the
       shortest aliases do not fit, so refuse those folders like Windows does */
    if (f && w2a_names(f, -1, NULL, 0) - 1 > APATH_LIM + 20) {
        xfree(f); xfree(w);
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }
    if (f && lstrlenW(f) < MAX_PATH - 2) {
        r = SetCurrentDirectoryW(f);
        if (r) { AcquireSRWLockExclusive(&g_cwdlock); xfree(g_vcwd); g_vcwd = NULL; ReleaseSRWLockExclusive(&g_cwdlock); }
    } else if (f) {
        WCHAR *x = lpfix(dupw(p));
        DWORD at = GetFileAttributesW(x);
        xfree(x);
        if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY)) {
            int n = lstrlenW(f);
            if (n > 3 && f[n - 1] == L'\\') f[n - 1] = 0;
            AcquireSRWLockExclusive(&g_cwdlock); xfree(g_vcwd); g_vcwd = f; f = NULL; ReleaseSRWLockExclusive(&g_cwdlock);
            r = TRUE;
        } else SetLastError(at == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_DIRECTORY);
    } else r = SetCurrentDirectoryW(w);
    xfree(f); xfree(w);
    return r;
}

static HANDLE WINAPI H_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    WCHAR *w = dupwp(n);
    HANDLE h = CreateFileW(w, a, s, sa, c, f, t);
    xfree(w);
    return h;
}

#define WRAP1(RT, NAME, FAIL)                                   \
    static RT WINAPI H_##NAME##A(LPCSTR p)                       \
    { WCHAR *w = dupwp(p); RT r = NAME##W(w); xfree(w); return r; }
WRAP1(BOOL, DeleteFile, FALSE)
WRAP1(BOOL, RemoveDirectory, FALSE)
WRAP1(DWORD, GetFileAttributes, INVALID_FILE_ATTRIBUTES)
static UINT WINAPI H_GetDriveTypeA(LPCSTR p)
{ WCHAR *w = dupw(p); UINT r = GetDriveTypeW(w); xfree(w); return r; }

static BOOL WINAPI H_SetFileAttributesA(LPCSTR p, DWORD at)
{ WCHAR *w = dupwp(p); BOOL r = SetFileAttributesW(w, at); xfree(w); return r; }

static BOOL WINAPI H_GetFileAttributesExA(LPCSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID i)
{ WCHAR *w = dupwp(p); BOOL r = GetFileAttributesExW(w, l, i); xfree(w); return r; }

static BOOL WINAPI H_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{ WCHAR *w = dupwp(p); BOOL r = CreateDirectoryW(w, sa); xfree(w); return r; }

static BOOL WINAPI H_CreateDirectoryExA(LPCSTR t, LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{ WCHAR *a = dupwp(t), *b = dupwp(p); BOOL r = CreateDirectoryExW(a, b, sa); xfree(a); xfree(b); return r; }

static BOOL WINAPI H_CopyFileA(LPCSTR s, LPCSTR d, BOOL f)
{ WCHAR *a = dupwp(s), *b = dupwp(d); BOOL r = CopyFileW(a, b, f); xfree(a); xfree(b); return r; }

static BOOL WINAPI H_CopyFileExA(LPCSTR s, LPCSTR d, LPPROGRESS_ROUTINE pr, LPVOID data, LPBOOL cancel, DWORD fl)
{ WCHAR *a = dupwp(s), *b = dupwp(d); BOOL r = CopyFileExW(a, b, pr, data, cancel, fl); xfree(a); xfree(b); return r; }

static BOOL WINAPI H_MoveFileA(LPCSTR s, LPCSTR d)
{ WCHAR *a = dupwp(s), *b = dupwp(d); BOOL r = MoveFileW(a, b); xfree(a); xfree(b); return r; }

static BOOL WINAPI H_MoveFileExA(LPCSTR s, LPCSTR d, DWORD fl)
{ WCHAR *a = dupwp(s), *b = dupwp(d); BOOL r = MoveFileExW(a, b, fl); xfree(a); xfree(b); return r; }

static HANDLE WINAPI H_FindFirstChangeNotificationA(LPCSTR p, BOOL sub, DWORD fl)
{ WCHAR *w = dupwp(p); HANDLE r = FindFirstChangeNotificationW(w, sub, fl); xfree(w); return r; }

static BOOL WINAPI H_GetDiskFreeSpaceA(LPCSTR p, LPDWORD a, LPDWORD b, LPDWORD c, LPDWORD d)
{ WCHAR *w = dupw(p); BOOL r = GetDiskFreeSpaceW(w, a, b, c, d); xfree(w); return r; }

static BOOL WINAPI H_GetDiskFreeSpaceExA(LPCSTR p, PULARGE_INTEGER a, PULARGE_INTEGER b, PULARGE_INTEGER c)
{ WCHAR *w = dupw(p); BOOL r = GetDiskFreeSpaceExW(w, a, b, c); xfree(w); return r; }

static BOOL WINAPI H_GetVolumeInformationA(LPCSTR root, LPSTR vol, DWORD nv, LPDWORD ser, LPDWORD mx, LPDWORD fl, LPSTR fs, DWORD nf)
{
    WCHAR *w = dupw(root), wv[MAX_PATH + 1], wf[MAX_PATH + 1];
    BOOL r = GetVolumeInformationW(w, vol ? wv : NULL, vol ? MAX_PATH + 1 : 0, ser, mx, fl, fs ? wf : NULL, fs ? MAX_PATH + 1 : 0);
    xfree(w);
    if (r) { if (vol) put_a(wv, vol, (int)nv); if (fs) put_a(wf, fs, (int)nf); }
    return r;
}

/* helper for APIs returning a path in an A buffer (count incl NUL when too small) */
static DWORD ret_path(const WCHAR *wres, LPSTR buf, DWORD n)
{
    int need = w2a_names(wres, -1, NULL, 0);
    if (!buf || (int)n < need) return (DWORD)need;
    w2a_names(wres, -1, buf, (int)n);
    return (DWORD)(need - 1);
}

#define BIGPATH 32768
static DWORD WINAPI H_GetFullPathNameA(LPCSTR p, DWORD n, LPSTR buf, LPSTR *part)
{
    WCHAR *w = dupw(p), *wb = (WCHAR *)xalloc(BIGPATH * sizeof(WCHAR)), *wp = NULL;
    if (g_vcwd && w) { WCHAR *f = full_w(w); if (f) { xfree(w); w = f; } }
    DWORD r = GetFullPathNameW(w, BIGPATH, wb, &wp);
    DWORD ret = 0;
    if (r && r < BIGPATH) {
        ret = ret_path(wb, buf, n);
        if (buf && ret < n && part) *part = wp ? buf + w2a_names(wb, (int)(wp - wb), NULL, 0) : NULL;
    }
    xfree(w); xfree(wb);
    return ret;
}

static DWORD WINAPI H_GetCurrentDirectoryA(DWORD n, LPSTR buf)
{
    WCHAR wb[BIGPATH / 8];
    AcquireSRWLockShared(&g_cwdlock);
    if (g_vcwd && lstrlenW(g_vcwd) < BIGPATH / 8) {
        lstrcpyW(wb, g_vcwd);
        ReleaseSRWLockShared(&g_cwdlock);
        return ret_path(wb, buf, n);
    }
    ReleaseSRWLockShared(&g_cwdlock);
    DWORD r = GetCurrentDirectoryW(BIGPATH / 8, wb);
    if (!r || r >= BIGPATH / 8) return 0;
    return ret_path(wb, buf, n);
}

static DWORD WINAPI H_GetTempPathA(DWORD n, LPSTR buf)
{
    WCHAR wb[MAX_PATH + 2];
    DWORD r = GetTempPathW(MAX_PATH + 2, wb);
    if (!r || r > MAX_PATH + 1) return 0;
    return ret_path(wb, buf, n);
}

static DWORD WINAPI H_GetShortPathNameA(LPCSTR in, LPSTR out, DWORD n)
{
    WCHAR *w = dupw(in), *wb = (WCHAR *)xalloc(BIGPATH * sizeof(WCHAR));
    DWORD r = GetShortPathNameW(w, wb, BIGPATH), ret = 0;
    if (r && r < BIGPATH) ret = ret_path(wb, out, n);
    xfree(w); xfree(wb);
    return ret;
}

static DWORD WINAPI H_GetLongPathNameA(LPCSTR in, LPSTR out, DWORD n)
{
    WCHAR *w = dupw(in), *wb = (WCHAR *)xalloc(BIGPATH * sizeof(WCHAR));
    DWORD r = GetLongPathNameW(w, wb, BIGPATH), ret = 0;
    if (r && r < BIGPATH) ret = ret_path(wb, out, n);
    xfree(w); xfree(wb);
    return ret;
}

static DWORD WINAPI H_SearchPathA(LPCSTR path, LPCSTR file, LPCSTR ext, DWORD n, LPSTR buf, LPSTR *part)
{
    WCHAR *a = dupw(path), *b = dupw(file), *c = dupw(ext), *wb = (WCHAR *)xalloc(BIGPATH * sizeof(WCHAR)), *wp = NULL;
    DWORD r = SearchPathW(a, b, c, BIGPATH, wb, &wp), ret = 0;
    if (r && r < BIGPATH) {
        ret = ret_path(wb, buf, n);
        if (buf && ret < n && part) *part = wp ? buf + w2a_names(wb, (int)(wp - wb), NULL, 0) : NULL;
    }
    xfree(a); xfree(b); xfree(c); xfree(wb);
    return ret;
}

static UINT WINAPI H_GetTempFileNameA(LPCSTR path, LPCSTR pre, UINT u, LPSTR out)
{
    WCHAR *a = dupw(path), *b = dupw(pre), wb[MAX_PATH];
    UINT r = GetTempFileNameW(a, b, u, wb);
    xfree(a); xfree(b);
    if (r) put_a(wb, out, MAX_PATH);
    return r;
}

static UINT WINAPI H_WinExec(LPCSTR cmd, UINT show)
{
    if (!has_esc_bytes(cmd, -1)) return WinExec(cmd, show);
    WCHAR *w = dupw(cmd);
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = (WORD)show;
    UINT ret;
    if (CreateProcessW(NULL, w, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        WaitForInputIdle(pi.hProcess, 10000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        ret = 33;
    } else {
        DWORD e = GetLastError();
        ret = (e == ERROR_FILE_NOT_FOUND) ? ERROR_FILE_NOT_FOUND : (e == ERROR_PATH_NOT_FOUND) ? ERROR_PATH_NOT_FOUND : 0;
    }
    xfree(w);
    return ret;
}

static HFILE WINAPI H__lopen(LPCSTR path, int mode)
{
    if (!has_esc_bytes(path, -1)) return _lopen(path, mode);
    static const DWORD acc[3] = { GENERIC_READ, GENERIC_WRITE, GENERIC_READ | GENERIC_WRITE };
    DWORD share;
    switch (mode & 0x70) {
    case OF_SHARE_EXCLUSIVE: share = 0; break;
    case OF_SHARE_DENY_WRITE: share = FILE_SHARE_READ; break;
    case OF_SHARE_DENY_READ: share = FILE_SHARE_WRITE; break;
    default: share = FILE_SHARE_READ | FILE_SHARE_WRITE; break;
    }
    WCHAR *w = dupw(path);
    HANDLE h = CreateFileW(w, acc[(mode & 3) < 3 ? (mode & 3) : 0], share, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    xfree(w);
    return h == INVALID_HANDLE_VALUE ? HFILE_ERROR : (HFILE)(LONG_PTR)h;
}

static int is_acp(UINT cp) { return cp == CP_ACP || cp == CP_THREAD_ACP || cp == CP_OEMCP || cp == CP_SJIS; }

static int WINAPI H_MultiByteToWideChar(UINT cp, DWORD fl, LPCCH s, int cb, LPWSTR d, int cch)
{
    if (!is_acp(cp) || !s || cb == 0 || !has_esc_bytes(s, cb)) return MultiByteToWideChar(cp, fl, s, cb, d, cch);
    int r = a2w_flags(s, cb, cch ? d : NULL, cch, fl & MB_ERR_INVALID_CHARS);
    return r;
}

static int WINAPI H_WideCharToMultiByte(UINT cp, DWORD fl, LPCWCH s, int cch, LPSTR d, int cb, LPCCH defc, LPBOOL used)
{
    if (!is_acp(cp) || !s || cch == 0) return WideCharToMultiByte(cp, fl, s, cch, d, cb, defc, used);
    int len = cch < 0 ? lstrlenW(s) : cch, ascii = 1;
    for (int i = 0; i < len; i++) if (s[i] >= 0x80) { ascii = 0; break; }
    if (ascii) return WideCharToMultiByte(cp, fl, s, cch, d, cb, defc, used);
    int r = w2a(s, cch, cb ? d : NULL, cb);
    if (r == 0 && cb) return WideCharToMultiByte(cp, fl, s, cch, d, cb, defc, used);  /* too small: lossy */
    if (used) *used = FALSE;
    return r;
}

/* Modules are patched only when they belong to WinFD: the exe and DLLs in its
   folder (at startup), and DLLs that patched code loads itself (archivers,
   Susie plug-ins and their dependencies).  DLLs that Windows loads on its own
   (shell extensions etc.) are left alone. */
#define MAXMODS 1024
static int snapshot(HMODULE *buf);
static void patch_new(const HMODULE *before, int nb, HMODULE h);
#define NOT_IMAGE(fl) ((fl) & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE | 0x40 /*AS_DATAFILE_EXCLUSIVE*/))

/* WinFD unloads a DLL with "FreeLibrary while GetModuleHandle still finds it"
   and no retry limit.  When another module depends on that DLL (e.g. WINMM.dll
   kept by QUARTZ.dll / shell extensions) it never goes away and WinFD spins
   forever on exit.  Fail after many consecutive frees of the same handle. */
#define FREE_REPEAT_LIMIT 64
static HMODULE g_lastFree;
static LONG g_freeRepeat;

static BOOL WINAPI H_FreeLibrary(HMODULE h)
{
    if (h == g_lastFree) {
        if (++g_freeRepeat > FREE_REPEAT_LIMIT) {
            if (g_freeRepeat == FREE_REPEAT_LIMIT + 1) {
                WCHAR p[MAX_PATH];
                if (!GetModuleFileNameW(h, p, MAX_PATH)) p[0] = 0;
                logf("FreeLibrary loop stopped after %d calls: %ls", FREE_REPEAT_LIMIT, p);
            }
            SetLastError(ERROR_BUSY);
            return FALSE;
        }
    } else {
        g_lastFree = h;
        g_freeRepeat = 1;
    }
    return FreeLibrary(h);
}

static HMODULE WINAPI H_LoadLibraryExW(LPCWSTR n, HANDLE f, DWORD fl)
{
    g_lastFree = NULL;
    if (NOT_IMAGE(fl)) return LoadLibraryExW(n, f, fl);
    HMODULE *before = (HMODULE *)xalloc(MAXMODS * sizeof(HMODULE));
    int nb = snapshot(before);
    HMODULE h = LoadLibraryExW(n, f, fl);
    if (h) { DWORD e = GetLastError(); patch_new(before, nb, h); SetLastError(e); }
    xfree(before);
    return h;
}

static HMODULE WINAPI H_LoadLibraryW(LPCWSTR n) { return H_LoadLibraryExW(n, NULL, 0); }

static HMODULE WINAPI H_LoadLibraryExA(LPCSTR n, HANDLE f, DWORD fl)
{
    WCHAR *w = dupw(n);
    HMODULE h = H_LoadLibraryExW(w, f, fl);
    xfree(w);
    return h;
}

static HMODULE WINAPI H_LoadLibraryA(LPCSTR n) { return H_LoadLibraryExA(n, NULL, 0); }

static FARPROC WINAPI H_GetProcAddress(HMODULE h, LPCSTR name);

/* -------------------------------------------------------- shell32 hooks */
static int WINAPI H_SHFileOperationA(LPSHFILEOPSTRUCTA op)
{
    SHFILEOPSTRUCTW w;
    ZeroMemory(&w, sizeof w);
    w.hwnd = op->hwnd;
    w.wFunc = op->wFunc;
    w.pFrom = dupw_multi(op->pFrom);
    w.pTo = dupw_multi(op->pTo);
    w.fFlags = op->fFlags & ~FOF_WANTMAPPINGHANDLE;
    w.lpszProgressTitle = (op->fFlags & FOF_SIMPLEPROGRESS) ? dupw(op->lpszProgressTitle) : NULL;
    int r = SHFileOperationW(&w);
    op->fAnyOperationsAborted = w.fAnyOperationsAborted;
    op->hNameMappings = NULL;
    xfree((void *)w.pFrom); xfree((void *)w.pTo); xfree((void *)w.lpszProgressTitle);
    return r;
}

static HINSTANCE WINAPI H_ShellExecuteA(HWND hw, LPCSTR op, LPCSTR f, LPCSTR par, LPCSTR dir, INT show)
{
    WCHAR *a = dupw(op), *b = dupw(f), *c = dupw(par), *d = dupw(dir);
    HINSTANCE r = ShellExecuteW(hw, a, b, c, d, show);
    xfree(a); xfree(b); xfree(c); xfree(d);
    return r;
}

static BOOL WINAPI H_ShellExecuteExA(SHELLEXECUTEINFOA *e)
{
    SHELLEXECUTEINFOW w;
    ZeroMemory(&w, sizeof w);
    w.cbSize = sizeof w;
    w.fMask = e->fMask; w.hwnd = e->hwnd;
    w.lpVerb = dupw(e->lpVerb); w.lpFile = dupw(e->lpFile);
    w.lpParameters = dupw(e->lpParameters); w.lpDirectory = dupw(e->lpDirectory);
    w.nShow = e->nShow; w.lpIDList = e->lpIDList;
    if ((e->fMask & SEE_MASK_CLASSKEY) == SEE_MASK_CLASSNAME) w.lpClass = dupw(e->lpClass);
    w.hkeyClass = e->hkeyClass; w.dwHotKey = e->dwHotKey; w.hIcon = e->hIcon;
    BOOL r = ShellExecuteExW(&w);
    e->hInstApp = w.hInstApp; e->hProcess = w.hProcess;
    xfree((void *)w.lpVerb); xfree((void *)w.lpFile); xfree((void *)w.lpParameters);
    xfree((void *)w.lpDirectory); xfree((void *)w.lpClass);
    return r;
}

static DWORD_PTR WINAPI H_SHGetFileInfoA(LPCSTR path, DWORD attr, SHFILEINFOA *psfi, UINT cb, UINT fl)
{
    WCHAR *w = (fl & SHGFI_PIDL) ? (WCHAR *)path : dupw(path);
    SHFILEINFOW fw;
    ZeroMemory(&fw, sizeof fw);
    if (psfi) { fw.hIcon = psfi->hIcon; fw.iIcon = psfi->iIcon; fw.dwAttributes = psfi->dwAttributes; }
    DWORD_PTR r = SHGetFileInfoW(w, attr, psfi ? &fw : NULL, psfi ? sizeof fw : 0, fl);
    if (!(fl & SHGFI_PIDL)) xfree(w);
    if (psfi) {
        psfi->hIcon = fw.hIcon; psfi->iIcon = fw.iIcon; psfi->dwAttributes = fw.dwAttributes;
        if (fl & SHGFI_DISPLAYNAME) put_a(fw.szDisplayName, psfi->szDisplayName, MAX_PATH);
        if (fl & SHGFI_TYPENAME) put_a(fw.szTypeName, psfi->szTypeName, 80);
    }
    (void)cb;
    return r;
}

static UINT WINAPI H_DragQueryFileA(HDROP hd, UINT i, LPSTR buf, UINT cch)
{
    if (i == 0xFFFFFFFF) return DragQueryFileW(hd, i, NULL, 0);
    UINT n = DragQueryFileW(hd, i, NULL, 0);
    if (!n) return 0;
    WCHAR *w = (WCHAR *)xalloc((n + 1) * sizeof(WCHAR));
    DragQueryFileW(hd, i, w, n + 1);
    int need = w2a_names(w, -1, NULL, 0) - 1;
    UINT ret;
    if (!buf || !cch) ret = (UINT)need;
    else if ((UINT)need < cch) { w2a_names(w, -1, buf, (int)cch); ret = (UINT)need; }
    else { put_a(w, buf, (int)cch); ret = (UINT)lstrlenA(buf); }
    xfree(w);
    return ret;
}

static BOOL WINAPI H_SHGetPathFromIDListA(PCIDLIST_ABSOLUTE pidl, LPSTR buf)
{
    WCHAR w[MAX_PATH];
    BOOL r = SHGetPathFromIDListW(pidl, w);
    if (r) put_a(w, buf, MAX_PATH);
    return r;
}

/* ---------------------------------------------------------- text drawing */
/* Escaped characters are drawn as the real character with the W API, but every
   character keeps exactly the advance it would have had in the A call, so the
   layout WinFD computed (with GetTextExtentPoint32A / fixed cells) is unchanged. */
static int has_escape(const char *s, int c)
{
    const unsigned char *u = (const unsigned char *)s;
    unsigned cp;
    for (int i = 0; i < c;) {
        if (esc_at(u, i, c, &cp)) return 1;
        i += (is_lead(u[i]) && i + 1 < c) ? 2 : 1;
    }
    return 0;
}

static int is_combining(WCHAR ch)
{
    WORD t = 0;
    if (ch >= 0xD800 && ch <= 0xDFFF) return 0;
    /* precomposed letters (é, ü, ñ ...) are also flagged C3_NONSPACING, but with C3_ALPHA */
    return GetStringTypeW(CT_CTYPE3, &ch, 1, &t) && (t & C3_NONSPACING) && !(t & C3_ALPHA);
}

static BOOL WINAPI H_ExtTextOutA(HDC dc, int x, int y, UINT opt, const RECT *rc, LPCSTR s, UINT c, const INT *dx)
{
    if (!s || !c || c > 8192 || (opt & ETO_GLYPH_INDEX) || !has_escape(s, (int)c))
        return ExtTextOutA(dc, x, y, opt, rc, s, c, dx);
    const unsigned char *u = (const unsigned char *)s;
    WCHAR *w = (WCHAR *)xalloc((c + 1) * sizeof(WCHAR));
    INT *wd = (INT *)xalloc((c + 1) * sizeof(INT));
    int nw = 0;
    /* Combining marks (e.g. the U+3099 dakuten of NFD names from macOS) take a
       4-byte escape, i.e. two full-width cells, but draw on the previous char,
       which left a visible gap. They get zero advance (composed with the base
       when NFC has a precomposed form), and the freed width ("slack") is given
       to the next run of two or more spaces, i.e. WinFD's column padding, so the
       columns after it stay where WinFD put them. Without such a run the slack
       goes to the end of the string (see below). */
    int slack = 0, no = 0;
    for (int i = 0; i < (int)c;) {
        if (slack && u[i] == ' ' && i + 1 < (int)c && u[i + 1] == ' ') {
            int adv = dx ? dx[i] : 0;
            if (!dx) { SIZE sz; if (GetTextExtentPoint32A(dc, " ", 1, &sz)) adv = sz.cx; }
            w[nw] = L' '; wd[nw++] = adv + slack;
            slack = 0; no = 0;
            i++;
            continue;
        }
        unsigned cp;
        int isEsc = esc_at(u, i, (int)c, &cp);
        int alen = isEsc ? 4 : ((is_lead(u[i]) && i + 1 < (int)c) ? 2 : 1);
        int adv = 0;
        if (dx) {
            for (int k = 0; k < alen; k++) adv += dx[i + k];
        } else {
            SIZE sz;
            if (GetTextExtentPoint32A(dc, s + i, alen, &sz)) adv = sz.cx;
        }
        if (isEsc) {
            /* An escape is 4 bytes, so WinFD gives it four half-width cells, but
               most characters need one (é) or two (艺, emoji). Draw it in the
               cells it really needs (measured, rounded up so the glyph never
               overlaps the next char) and pass the rest on as slack, like a
               combining mark. */
            if (cp > 0x10FFFF) cp = 0x2026;          /* long-name token: drawn as an ellipsis */
            int full = adv;
            if (!(nw > 0 && cp < 0x10000 && is_combining((WCHAR)cp)) && adv >= 4) {
                WCHAR m[2]; int mn = 1;
                if (cp >= 0x10000) { m[0] = (WCHAR)(0xD800 + ((cp - 0x10000) >> 10)); m[1] = (WCHAR)(0xDC00 + ((cp - 0x10000) & 0x3FF)); mn = 2; }
                else m[0] = (WCHAR)cp;
                SIZE sz;
                int cell = adv / 4;
                if (GetTextExtentPoint32W(dc, m, mn, &sz) && sz.cx > 0) {
                    int cells = (sz.cx + cell - 2) / cell;
                    if (cells < 1) cells = 1;
                    if (cells < 4) {
                        adv = cells * cell;
                        no++;
                        slack += full - adv;
                    }
                }
            }
            if (cp >= 0x10000) {
                cp -= 0x10000;
                w[nw] = (WCHAR)(0xD800 + (cp >> 10)); wd[nw++] = adv;
                w[nw] = (WCHAR)(0xDC00 + (cp & 0x3FF)); wd[nw++] = 0;
            } else if (nw > 0 && is_combining((WCHAR)cp)) {
                WCHAR pair[2] = { w[nw - 1], (WCHAR)cp }, nfc[4];
                int k = (w[nw - 1] < 0xD800 || w[nw - 1] > 0xDFFF)
                        ? NormalizeString(NormalizationC, pair, 2, nfc, 4) : 0;
                if (k == 1) w[nw - 1] = nfc[0];
                else { w[nw] = (WCHAR)cp; wd[nw++] = 0; }
                no++;
                slack += adv;
            } else { w[nw] = (WCHAR)cp; wd[nw++] = adv; }
        } else {
            WCHAR t[2];
            int k = MultiByteToWideChar(CP_SJIS, 0, s + i, alen, t, 2);
            if (k <= 0) { t[0] = L'?'; k = 1; }
            w[nw] = t[0]; wd[nw++] = adv;
            if (k == 2) { w[nw] = t[1]; wd[nw++] = 0; }
        }
        i += alen;
    }
    /* No padding run after them (e.g. a name drawn alone in the archive
       dialog): the slack goes to the end of the string, so the chars stay
       packed and the total width (and whatever WinFD draws next) is unchanged. */
    if (no && nw > 0) wd[nw - 1] += slack;    BOOL r = ExtTextOutW(dc, x, y, opt, rc, w, (UINT)nw, wd);
    xfree(w); xfree(wd);
    return r;
}

static BOOL WINAPI H_TextOutA(HDC dc, int x, int y, LPCSTR s, int c)
{
    if (!s || c <= 0 || !has_escape(s, c)) return TextOutA(dc, x, y, s, c);
    return H_ExtTextOutA(dc, x, y, 0, NULL, s, (UINT)c, NULL);
}

static int WINAPI H_DrawTextA(HDC dc, LPCSTR s, int c, LPRECT rc, UINT fmt)
{
    if (!s || (fmt & DT_MODIFYSTRING)) return DrawTextA(dc, s, c, rc, fmt);
    int len = c < 0 ? lstrlenA(s) : c;
    if (!has_escape(s, len)) return DrawTextA(dc, s, c, rc, fmt);
    int n = a2w(s, len, NULL, 0);
    if (n <= 0) return DrawTextA(dc, s, c, rc, fmt);
    WCHAR *w = (WCHAR *)xalloc((SIZE_T)(n + 1) * sizeof(WCHAR));
    a2w(s, len, w, n);
    w[n] = 0;
    int r = DrawTextW(dc, w, n, rc, fmt);
    xfree(w);
    return r;
}

/* ---------------------------------------------------------- hook table */
#define HK_K32 1
#define HK_SH32 2
#define HK_GDI 4
#define HK_USER 8
#define HK_NOT_MAIN 0x10     /* do not install in WinFD.exe itself */
#define HK_MAIN_ONLY 0x20    /* install only in WinFD.exe */
#define HK_OLE 0x40

#include "shlink.c"
#include "clipbd.c"
#include "heapfix.c"
#include "codefix.c"

/* 7-zip32.dll 19.00+ calls SetDefaultDllDirectories(SYSTEM32 | USER_DIRS) for the
   whole process; WinFD could then no longer load archiver DLLs / WfdTool.dll from
   its own folder by name.  Archiver DLLs are not allowed to change that. */
static BOOL WINAPI H_SetDefaultDllDirectories(DWORD fl)
{
    logf("SetDefaultDllDirectories(%lx) from an archiver DLL ignored", fl);
    return TRUE;
}

typedef struct { const char *name; void *hook; BYTE flags; FARPROC real; } HOOK;
static HOOK g_hooks[] = {
    { "FindFirstFileA", (void *)H_FindFirstFileA, HK_K32 },
    { "CoCreateInstance", (void *)H_CoCreateInstance, HK_OLE },
    { "SetDefaultDllDirectories", (void *)H_SetDefaultDllDirectories, HK_K32 | HK_NOT_MAIN },
    { "FindNextFileA", (void *)H_FindNextFileA, HK_K32 },
    { "FindFirstFileExA", (void *)H_FindFirstFileExA, HK_K32 },
    { "CreateFileA", (void *)H_CreateFileA, HK_K32 },
    { "DeleteFileA", (void *)H_DeleteFileA, HK_K32 },
    { "RemoveDirectoryA", (void *)H_RemoveDirectoryA, HK_K32 },
    { "CreateDirectoryA", (void *)H_CreateDirectoryA, HK_K32 },
    { "CreateDirectoryExA", (void *)H_CreateDirectoryExA, HK_K32 },
    { "CopyFileA", (void *)H_CopyFileA, HK_K32 },
    { "CopyFileExA", (void *)H_CopyFileExA, HK_K32 },
    { "MoveFileA", (void *)H_MoveFileA, HK_K32 },
    { "MoveFileExA", (void *)H_MoveFileExA, HK_K32 },
    { "GetFileAttributesA", (void *)H_GetFileAttributesA, HK_K32 },
    { "GetFileAttributesExA", (void *)H_GetFileAttributesExA, HK_K32 },
    { "SetFileAttributesA", (void *)H_SetFileAttributesA, HK_K32 },
    { "SetCurrentDirectoryA", (void *)H_SetCurrentDirectoryA, HK_K32 },
    { "GetCurrentDirectoryA", (void *)H_GetCurrentDirectoryA, HK_K32 },
    { "GetFullPathNameA", (void *)H_GetFullPathNameA, HK_K32 },
    { "GetShortPathNameA", (void *)H_GetShortPathNameA, HK_K32 },
    { "GetLongPathNameA", (void *)H_GetLongPathNameA, HK_K32 },
    { "GetTempPathA", (void *)H_GetTempPathA, HK_K32 },
    { "GetTempFileNameA", (void *)H_GetTempFileNameA, HK_K32 },
    { "SearchPathA", (void *)H_SearchPathA, HK_K32 },
    { "FindFirstChangeNotificationA", (void *)H_FindFirstChangeNotificationA, HK_K32 },
    { "GetDiskFreeSpaceA", (void *)H_GetDiskFreeSpaceA, HK_K32 },
    { "GetDiskFreeSpaceExA", (void *)H_GetDiskFreeSpaceExA, HK_K32 },
    { "GetDriveTypeA", (void *)H_GetDriveTypeA, HK_K32 },
    { "GetVolumeInformationA", (void *)H_GetVolumeInformationA, HK_K32 },
    { "WinExec", (void *)H_WinExec, HK_K32 },
    { "_lopen", (void *)H__lopen, HK_K32 },
    { "MultiByteToWideChar", (void *)H_MultiByteToWideChar, HK_K32 },
    { "WideCharToMultiByte", (void *)H_WideCharToMultiByte, HK_K32 | HK_NOT_MAIN },
    { "LoadLibraryA", (void *)H_LoadLibraryA, HK_K32 },
    { "LoadLibraryExA", (void *)H_LoadLibraryExA, HK_K32 },
    { "LoadLibraryW", (void *)H_LoadLibraryW, HK_K32 },
    { "LoadLibraryExW", (void *)H_LoadLibraryExW, HK_K32 },
    { "GetProcAddress", (void *)H_GetProcAddress, HK_K32 },
    { "FreeLibrary", (void *)H_FreeLibrary, HK_K32 | HK_MAIN_ONLY },
    { "LocalAlloc", (void *)H_LocalAlloc, HK_K32 | HK_MAIN_ONLY },
    { "SHFileOperationA", (void *)H_SHFileOperationA, HK_SH32 },
    { "ShellExecuteA", (void *)H_ShellExecuteA, HK_SH32 },
    { "ShellExecuteExA", (void *)H_ShellExecuteExA, HK_SH32 },
    { "SHGetFileInfoA", (void *)H_SHGetFileInfoA, HK_SH32 },
    { "DragQueryFileA", (void *)H_DragQueryFileA, HK_SH32 },
    { "SHGetPathFromIDListA", (void *)H_SHGetPathFromIDListA, HK_SH32 },
    { "ExtTextOutA", (void *)H_ExtTextOutA, HK_GDI },
    { "TextOutA", (void *)H_TextOutA, HK_GDI },
    { "DrawTextA", (void *)H_DrawTextA, HK_USER },
    { "SetClipboardData", (void *)H_SetClipboardData, HK_USER },
};
#define NHOOKS (sizeof g_hooks / sizeof g_hooks[0])

static int caller_is_main(void *ra) { return (ULONG_PTR)ra >= g_mainLo && (ULONG_PTR)ra < g_mainHi; }

#include "zipredir.c"
#include "propsheet.c"
#include "mci.c"

static FARPROC WINAPI H_GetProcAddress(HMODULE h, LPCSTR name)
{
    FARPROC r = GetProcAddress(h, name);
    if (r && HIWORD((ULONG_PTR)name) && caller_is_main(__builtin_return_address(0))) {
        r = zip_redirect(h, name, r);
        r = prop_redirect(h, name, r);
        r = mci_redirect(h, name, r);
    }
    if (r && HIWORD((ULONG_PTR)name)) {
        for (unsigned i = 0; i < NHOOKS; i++) {
            if (g_hooks[i].real == r && !lstrcmpA(g_hooks[i].name, name)) {
                int fromMain = caller_is_main(__builtin_return_address(0));
                if ((g_hooks[i].flags & HK_NOT_MAIN) && fromMain) return r;
                if ((g_hooks[i].flags & HK_MAIN_ONLY) && !fromMain) return r;
                return (FARPROC)g_hooks[i].hook;
            }
        }
    }
    return r;
}

/* ---------------------------------------------------------- IAT patch */
static int patch_module(HMODULE m, BOOL isMain)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return 0;
    int count = 0;
    for (IMAGE_IMPORT_DESCRIPTOR *id = (IMAGE_IMPORT_DESCRIPTOR *)(base + dd->VirtualAddress); id->Name; id++) {
        const char *dll = (const char *)(base + id->Name);
        BYTE grp = !lstrcmpiA(dll, "kernel32.dll") ? HK_K32 : !lstrcmpiA(dll, "shell32.dll") ? HK_SH32 :
                   !lstrcmpiA(dll, "gdi32.dll") ? HK_GDI : !lstrcmpiA(dll, "user32.dll") ? HK_USER :
                   !lstrcmpiA(dll, "ole32.dll") ? HK_OLE : 0;
        if (!grp || !id->FirstThunk) continue;
        IMAGE_THUNK_DATA32 *iat = (IMAGE_THUNK_DATA32 *)(base + id->FirstThunk);
        IMAGE_THUNK_DATA32 *oft = id->OriginalFirstThunk ? (IMAGE_THUNK_DATA32 *)(base + id->OriginalFirstThunk) : NULL;
        for (int i = 0; iat[i].u1.Function; i++) {
            const char *nm = NULL;
            if (oft && !(oft[i].u1.Ordinal & IMAGE_ORDINAL_FLAG32))
                nm = (const char *)((IMAGE_IMPORT_BY_NAME *)(base + oft[i].u1.AddressOfData))->Name;
            for (unsigned k = 0; k < NHOOKS; k++) {
                HOOK *hk = &g_hooks[k];
                if (!(hk->flags & grp)) continue;
                if (isMain && (hk->flags & HK_NOT_MAIN)) continue;
                if (!isMain && (hk->flags & HK_MAIN_ONLY)) continue;
                int match = nm ? !lstrcmpA(nm, hk->name) : (hk->real && (FARPROC)(ULONG_PTR)iat[i].u1.Function == hk->real);
                if (!match) continue;
                if ((void *)(ULONG_PTR)iat[i].u1.Function != hk->hook) {
                    DWORD old;
                    if (VirtualProtect(&iat[i].u1.Function, sizeof(DWORD), PAGE_READWRITE, &old)) {
                        iat[i].u1.Function = (DWORD)(ULONG_PTR)hk->hook;
                        VirtualProtect(&iat[i].u1.Function, sizeof(DWORD), old, &old);
                        count++;
                    }
                }
                break;
            }
        }
    }
    return count;
}

/* is this module made by Microsoft?  (only asked for modules under %windir%) */
typedef DWORD(WINAPI *PFN_GFVIS)(LPCWSTR, LPDWORD);
typedef BOOL(WINAPI *PFN_GFVI)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL(WINAPI *PFN_VQV)(LPCVOID, LPCWSTR, LPVOID *, PUINT);
static HMODULE real_version(void);

static int is_microsoft(const WCHAR *path)
{
    HMODULE v = real_version();
    if (!v) return 1;
    PFN_GFVIS sz = (PFN_GFVIS)GetProcAddress(v, "GetFileVersionInfoSizeW");
    PFN_GFVI gi = (PFN_GFVI)GetProcAddress(v, "GetFileVersionInfoW");
    PFN_VQV q = (PFN_VQV)GetProcAddress(v, "VerQueryValueW");
    if (!sz || !gi || !q) return 1;
    DWORD dummy, n = sz(path, &dummy);
    if (!n) return 0;
    BYTE *buf = (BYTE *)xalloc(n);
    int ms = 0;
    if (gi(path, 0, n, buf)) {
        struct { WORD lang, cp; } *tr; UINT len;
        if (q(buf, L"\\VarFileInfo\\Translation", (LPVOID *)&tr, &len) && len >= 4) {
            for (UINT t = 0; t < len / 4 && !ms; t++) {
                WCHAR key[64]; WCHAR *val; UINT vl;
                wsprintfW(key, L"\\StringFileInfo\\%04x%04x\\CompanyName", tr[t].lang, tr[t].cp);
                if (q(buf, key, (LPVOID *)&val, &vl) && vl) {
                    int L = lstrlenW(val);
                    for (int p = 0; p + 9 <= L && !ms; p++)
                        if (CompareStringW(LOCALE_INVARIANT, NORM_IGNORECASE, val + p, 9, L"microsoft", 9) == CSTR_EQUAL) ms = 1;
                }
            }
        }
    }
    xfree(buf);
    return ms;
}

/* decision cache for modules under %windir% (by base address + path hash) */
typedef struct { HMODULE h; DWORD hash; BYTE patch; } DECISION;
static DECISION g_dec[256];
static int g_ndec;

static DWORD hashw(const WCHAR *s) { DWORD h = 2166136261u; for (; *s; s++) h = (h ^ (*s | 0x20)) * 16777619u; return h; }

typedef BOOL(WINAPI *PFN_EPM)(HANDLE, HMODULE *, DWORD, LPDWORD);
static PFN_EPM g_epm;

static WCHAR g_exedir[MAX_PATH];
static int g_exedirLen;

static int path_under(const WCHAR *path, int pl, const WCHAR *dir, int dl)
{
    return dl && pl > dl && path[dl] == L'\\' &&
           CompareStringW(LOCALE_INVARIANT, NORM_IGNORECASE, path, dl, dir, dl) == CSTR_EQUAL;
}

static int snapshot(HMODULE *buf)
{
    DWORD need = 0;
    if (!g_epm || !g_epm(GetCurrentProcess(), buf, MAXMODS * sizeof(HMODULE), &need)) return 0;
    DWORD n = need / sizeof(HMODULE);
    return (int)(n > MAXMODS ? MAXMODS : n);
}

/* decide and patch one module.  atStartup: only exe + exe folder (loader lock held, no version queries) */
static void consider(HMODULE m, BOOL atStartup)
{
    if (m == g_self || m == g_realver) return;
    WCHAR path[MAX_PATH];
    DWORD pl = GetModuleFileNameW(m, path, MAX_PATH);
    if (!pl || pl >= MAX_PATH) return;
    if (atStartup) {
        if (m != g_main && !path_under(path, (int)pl, g_exedir, g_exedirLen)) return;
    } else if (path_under(path, (int)pl, g_windir, g_windirLen)) {
        DWORD hs = hashw(path);
        int found = -1;
        for (int k = 0; k < g_ndec; k++) if (g_dec[k].h == m && g_dec[k].hash == hs) { found = k; break; }
        int doPatch;
        if (found < 0) {
            int ms = is_microsoft(path);
            if (g_ndec < 256) { g_dec[g_ndec].h = m; g_dec[g_ndec].hash = hs; g_dec[g_ndec].patch = (BYTE)!ms; g_ndec++; }
            doPatch = !ms;
            if (!ms) logf("third-party module in windir: %ls", path);
        } else doPatch = g_dec[found].patch;
        if (!doPatch) return;
    }
    int c = patch_module(m, m == g_main);
    if (c) logf("patched %d imports in %ls", c, path);
}

static void patch_new(const HMODULE *before, int nb, HMODULE h)
{
    HMODULE *after = (HMODULE *)xalloc(MAXMODS * sizeof(HMODULE));
    int na = snapshot(after);
    EnterCriticalSection(&g_cs);
    consider(h, FALSE);
    for (int i = 0; i < na; i++) {
        int old = 0;
        for (int k = 0; k < nb; k++) if (before[k] == after[i]) { old = 1; break; }
        if (!old && after[i] != h) consider(after[i], FALSE);
    }
    LeaveCriticalSection(&g_cs);
    xfree(after);
}

static void scan_startup(void)
{
    HMODULE *mods = (HMODULE *)xalloc(MAXMODS * sizeof(HMODULE));
    int n = snapshot(mods);
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < n; i++) consider(mods[i], TRUE);
    LeaveCriticalSection(&g_cs);
    xfree(mods);
}

/* ------------------------------------------------- version.dll proxy */
static HMODULE real_version(void)
{
    if (!g_realver) {
        WCHAR p[MAX_PATH + 16];
        UINT n = GetSystemDirectoryW(p, MAX_PATH);
        if (!n || n >= MAX_PATH) return NULL;
        lstrcatW(p, L"\\version.dll");
        g_realver = LoadLibraryW(p);
    }
    return g_realver;
}
#define REALFN(name) GetProcAddress(real_version(), name)

typedef DWORD(WINAPI *T_SizeA)(LPCSTR, LPDWORD);
typedef DWORD(WINAPI *T_SizeW)(LPCWSTR, LPDWORD);
typedef DWORD(WINAPI *T_SizeExW)(DWORD, LPCWSTR, LPDWORD);
typedef BOOL(WINAPI *T_InfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL(WINAPI *T_InfoExW)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);

DWORD WINAPI P_GetFileVersionInfoSizeA(LPCSTR f, LPDWORD h)
{ WCHAR *w = dupw(f); DWORD r = ((T_SizeW)REALFN("GetFileVersionInfoSizeW"))(w, h); xfree(w); return r; }
BOOL WINAPI P_GetFileVersionInfoA(LPCSTR f, DWORD h, DWORD l, LPVOID d)
{ WCHAR *w = dupw(f); BOOL r = ((T_InfoW)REALFN("GetFileVersionInfoW"))(w, h, l, d); xfree(w); return r; }
DWORD WINAPI P_GetFileVersionInfoSizeExA(DWORD fl, LPCSTR f, LPDWORD h)
{ WCHAR *w = dupw(f); DWORD r = ((T_SizeExW)REALFN("GetFileVersionInfoSizeExW"))(fl, w, h); xfree(w); return r; }
BOOL WINAPI P_GetFileVersionInfoExA(DWORD fl, LPCSTR f, DWORD h, DWORD l, LPVOID d)
{ WCHAR *w = dupw(f); BOOL r = ((T_InfoExW)REALFN("GetFileVersionInfoExW"))(fl, w, h, l, d); xfree(w); return r; }

/* plain forwarders to the real version.dll */
static FARPROC resolve(FARPROC *slot, const char *name)
{
    if (!*slot) *slot = REALFN(name);
    return *slot;
}

#define FWDN(name, decl, args, rt)                                \
    static FARPROC s_##name;                                      \
    rt WINAPI P_##name decl                                       \
    { return ((rt(WINAPI *) decl)resolve(&s_##name, #name)) args; }

FWDN(GetFileVersionInfoW, (LPCWSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d), BOOL)
FWDN(GetFileVersionInfoSizeW, (LPCWSTR a, LPDWORD b), (a, b), DWORD)
FWDN(GetFileVersionInfoExW, (DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e), (a, b, c, d, e), BOOL)
FWDN(GetFileVersionInfoSizeExW, (DWORD a, LPCWSTR b, LPDWORD c), (a, b, c), DWORD)
FWDN(GetFileVersionInfoByHandle, (DWORD a, HANDLE b, LPVOID c, DWORD d), (a, b, c, d), BOOL)
FWDN(VerFindFileA, (DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h), DWORD)
FWDN(VerFindFileW, (DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h), DWORD)
FWDN(VerInstallFileA, (DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, LPSTR f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h), DWORD)
FWDN(VerInstallFileW, (DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, LPWSTR f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h), DWORD)
FWDN(VerLanguageNameA, (DWORD a, LPSTR b, DWORD c), (a, b, c), DWORD)
FWDN(VerLanguageNameW, (DWORD a, LPWSTR b, DWORD c), (a, b, c), DWORD)
FWDN(VerQueryValueA, (LPCVOID a, LPCSTR b, LPVOID *c, PUINT d), (a, b, c, d), BOOL)
FWDN(VerQueryValueW, (LPCVOID a, LPCWSTR b, LPVOID *c, PUINT d), (a, b, c, d), BOOL)

/* ------------------------------------------------------------- init */
static void init_hooks(void)
{
    g_k32 = GetModuleHandleW(L"kernel32.dll");
    g_kbase = GetModuleHandleW(L"kernelbase.dll");
    g_sh32 = GetModuleHandleW(L"shell32.dll");
    g_gdi = GetModuleHandleW(L"gdi32.dll");
    g_user = GetModuleHandleW(L"user32.dll");
    for (unsigned i = 0; i < NHOOKS; i++) {
        HMODULE m = (g_hooks[i].flags & HK_SH32) ? g_sh32 : (g_hooks[i].flags & HK_GDI) ? g_gdi :
                    (g_hooks[i].flags & HK_USER) ? g_user :
                    (g_hooks[i].flags & HK_OLE) ? GetModuleHandleW(L"ole32.dll") : g_k32;
        g_hooks[i].real = m ? GetProcAddress(m, g_hooks[i].name) : NULL;
    }
    g_epm = (PFN_EPM)GetProcAddress(g_k32, "K32EnumProcessModules");
}

static void open_log(void)
{
    WCHAR p[MAX_PATH + 16];
    DWORD n = GetModuleFileNameW(g_self, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    while (n && p[n - 1] != L'\\') n--;
    p[n] = 0;
    lstrcatW(p, L"wfdu.log");
    /* logging is enabled only when wfdu.log already exists */
    g_log = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID res)
{
    (void)res;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_cs);
        open_log();
        g_main = GetModuleHandleW(NULL);
        IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)((BYTE *)g_main + ((IMAGE_DOS_HEADER *)g_main)->e_lfanew);
        g_mainLo = (ULONG_PTR)g_main;
        g_mainHi = g_mainLo + nt->OptionalHeader.SizeOfImage;
        g_windirLen = (int)GetWindowsDirectoryW(g_windir, MAX_PATH);
        if (g_windirLen && g_windir[g_windirLen - 1] == L'\\') g_windir[--g_windirLen] = 0;
        init_hooks();
        logf("wfdu attach");
        logf("codefix: %d (3 = search and selection)", codefix(g_main));
        g_exedirLen = (int)GetModuleFileNameW(g_main, g_exedir, MAX_PATH);
        if (g_exedirLen >= MAX_PATH) g_exedirLen = 0;
        while (g_exedirLen && g_exedir[g_exedirLen - 1] != L'\\') g_exedirLen--;
        if (g_exedirLen) g_exedir[--g_exedirLen] = 0;   /* strip trailing backslash */
        scan_startup();          /* exe + its folder only (loader lock held) */
    }
    return TRUE;
}
