/*
 * zipredir.c - route WinFD's ZIP browsing / extraction through 7-zip32
 * (included from wfdu.c)
 *
 * LMZIP32.DLL (1997) and UNZIP32.DLL 5.42 hand ZIP entry names to WinFD as
 * raw bytes, so names stored as UTF-8 (the "language encoding" flag, used by
 * current zip tools) are garbled.  7-zip32 decodes them into Unicode and
 * returns them through WideCharToMultiByte, which wfdu already maps to the
 * CP932 + escape encoding, so every name becomes usable.
 *
 * When WinFD asks LMZIP32 / UNZIP32 for Unzip / CheckArchive / OpenArchive /
 * FindFirst / FindNext / CloseArchive, it gets the functions below.  They
 * call the 7-zip32 engine found in the WinFD folder:
 *     7-zip32.dll  (exports SevenZip*)   - preferred, e.g. the "ungarbled" build
 *     UNGCA32.DLL  (exports UnGCA*)      - the renamed 7-zip32 of the 7z mod
 * Compression (Zip), GetVersion and the rest stay with the original DLL.
 * Put a file named "wfdu_nozip" next to WinFD.exe to turn this off.
 *
 * WinFD commands seen (UNZIP32-style syntax):
 *     -v "arc"                                     list: WinFD reads the file list from
 *                                                  the text, so it is built in the
 *                                                  calling DLL's format (zip_list)
 *     -x|-u [-j] [-o] [-P pass] "arc" "dest\" "name" ... | @listfile
 *   -x extract, -u extract only if newer / missing, -o overwrite without asking,
 *   -j: UNZIP32 junks the paths; LMZIP32 is the other way round (with -j the
 *   folders are kept, without it everything goes flat into "dest\").
 */

typedef struct {
    DWORD dwOriginalSize, dwCompressedSize, dwCRC;
    UINT uFlag, uOSType;
    WORD wRatio, wDate, wTime;
    char szFileName[513], dummy1[3], szAttribute[8], szMode[8];
} ARCINFO;

typedef int(WINAPI *Z_CMD)(HWND, LPCSTR, LPSTR, DWORD);
typedef BOOL(WINAPI *Z_CHECK)(LPCSTR, int);
typedef HANDLE(WINAPI *Z_OPEN)(HWND, LPCSTR, DWORD);
typedef int(WINAPI *Z_CLOSE)(HANDLE);
typedef int(WINAPI *Z_FIRST)(HANDLE, LPCSTR, ARCINFO *);
typedef int(WINAPI *Z_NEXT)(HANDLE, ARCINFO *);

typedef struct { HMODULE m; Z_CMD cmd; Z_CHECK check; Z_OPEN open; Z_CLOSE close; Z_FIRST first; Z_NEXT next; } ENGINE;
typedef struct { DWORD magic; ENGINE e; HANDLE h; } ZHANDLE;
#define ZH_MAGIC 0x5A574655u

static Z_CMD z_origCmd;

static void loghex(const char *tag, const char *s)
{
    if (g_log == INVALID_HANDLE_VALUE) return;
    char b[900]; int n = 0;
    for (const unsigned char *p = (const unsigned char *)s; p && *p && n < 880; p++)
        n += (*p >= 0x20 && *p < 0x7F && *p != '<') ? (b[n] = (char)*p, 1) : wsprintfA(b + n, "<%02X>", *p);
    b[n] = 0;
    logf("%s %s", tag, b);
}

static int exe_dir(WCHAR *p)
{
    DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    while (n && p[n - 1] != L'\\') n--;
    p[n] = 0;
    return (int)n;
}

static BOOL eng_load(ENGINE *e)
{
    static const struct { const WCHAR *file; const char *pre; } list[] = {
        { L"7-zip32.dll", "SevenZip" }, { L"UNGCA32.DLL", "UnGCA" } };
    WCHAR p[MAX_PATH + 32];
    int n = exe_dir(p);
    if (!n) return FALSE;
    for (unsigned i = 0; i < sizeof list / sizeof list[0]; i++) {
        lstrcpyW(p + n, list[i].file);
        if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        HMODULE m = H_LoadLibraryW(p);      /* patched like any archiver DLL */
        if (!m) continue;
        char f[64];
#define EP(field, T, fn) (wsprintfA(f, "%s" fn, list[i].pre), e->field = (T)GetProcAddress(m, f))
        EP(cmd, Z_CMD, ""); EP(check, Z_CHECK, "CheckArchive"); EP(open, Z_OPEN, "OpenArchive");
        EP(close, Z_CLOSE, "CloseArchive"); EP(first, Z_FIRST, "FindFirst"); EP(next, Z_NEXT, "FindNext");
#undef EP
        if (e->cmd && e->check && e->open && e->close && e->first && e->next) { e->m = m; return TRUE; }
        FreeLibrary(m);
    }
    return FALSE;
}

static BOOL zip_enabled(void)
{
    WCHAR p[MAX_PATH + 32];
    int n = exe_dir(p);
    if (!n) return FALSE;
    lstrcpyW(p + n, L"wfdu_nozip");
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return FALSE;
    lstrcpyW(p + n, L"7-zip32.dll");
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return TRUE;
    lstrcpyW(p + n, L"UNGCA32.DLL");
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

/* ------------------------------------------------------ archive API */
static BOOL WINAPI Z_CheckArchive(LPCSTR arc, int mode)
{
    ENGINE e;
    if (!eng_load(&e)) return FALSE;
    BOOL r = e.check(arc, 0);   /* 7-zip32 rejects the "full check" modes */
    FreeLibrary(e.m);
    logf("zip check mode=%d -> %d", mode, r);
    return r;
}

static HANDLE WINAPI Z_OpenArchive(HWND w, LPCSTR arc, DWORD mode)
{
    ZHANDLE *z = (ZHANDLE *)xalloc(sizeof *z);
    if (!eng_load(&z->e)) { xfree(z); return NULL; }
    z->h = z->e.open(w, arc, mode);
    loghex("zip open:", arc);
    if (!z->h) { FreeLibrary(z->e.m); xfree(z); return NULL; }
    z->magic = ZH_MAGIC;
    return (HANDLE)z;
}

static int WINAPI Z_FindFirst(HANDLE h, LPCSTR wild, ARCINFO *ii)
{
    ZHANDLE *z = (ZHANDLE *)h;
    if (!z || z->magic != ZH_MAGIC) return -1;
    return z->e.first(z->h, wild, ii);
}

static int WINAPI Z_FindNext(HANDLE h, ARCINFO *ii)
{
    ZHANDLE *z = (ZHANDLE *)h;
    if (!z || z->magic != ZH_MAGIC) return -1;
    return z->e.next(z->h, ii);
}

static int WINAPI Z_CloseArchive(HANDLE h)
{
    ZHANDLE *z = (ZHANDLE *)h;
    if (!z || z->magic != ZH_MAGIC) return -1;
    int r = z->e.close(z->h);
    FreeLibrary(z->e.m);
    z->magic = 0;
    xfree(z);
    return r;
}

/* ------------------------------------------------------ command line */
typedef struct { char **v; int n, cap; } STRV;

static void sv_add(STRV *s, const char *p, int len)
{
    if (s->n == s->cap) {
        int nc = s->cap ? s->cap * 2 : 32;
        char **nv = (char **)xalloc(nc * sizeof(char *));
        for (int i = 0; i < s->n; i++) nv[i] = s->v[i];
        xfree(s->v); s->v = nv; s->cap = nc;
    }
    char *c = (char *)xalloc(len + 1);
    for (int i = 0; i < len; i++) c[i] = p[i];
    c[len] = 0;
    s->v[s->n++] = c;
}

static void sv_free(STRV *s)
{
    for (int i = 0; i < s->n; i++) xfree(s->v[i]);
    xfree(s->v);
    s->v = NULL; s->n = s->cap = 0;
}

/* split like the archiver DLLs do: blanks separate, "..." groups (quotes removed) */
static void split_args(const char *c, STRV *out)
{
    const unsigned char *p = (const unsigned char *)c;
    char *buf = (char *)xalloc(lstrlenA(c) + 1);
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        int n = 0, q = 0;
        while (*p && (q || (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n'))) {
            if (*p == '"') { q = !q; p++; continue; }
            if (is_lead(*p) && p[1]) buf[n++] = (char)*p++;
            buf[n++] = (char)*p++;
        }
        sv_add(out, buf, n);
    }
    xfree(buf);
}

/* names from a WinFD list file: one per line, optionally quoted */
static void read_list(const char *path, STRV *out)
{
    WCHAR *w = dupw(path);
    HANDLE f = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    xfree(w);
    if (f == INVALID_HANDLE_VALUE) { loghex("zip: cannot read list", path); return; }
    DWORD sz = GetFileSize(f, NULL), rd = 0;
    char *b = (char *)xalloc(sz + 1);
    if (!ReadFile(f, b, sz, &rd, NULL)) rd = 0;
    CloseHandle(f);
    b[rd] = 0;
    char *p = b;
    while (*p) {
        char *e = p;
        while (*e && *e != '\r' && *e != '\n') e++;
        char *s = p, *t = e;
        while (s < t && (*s == ' ' || *s == '\t')) s++;
        while (t > s && (t[-1] == ' ' || t[-1] == '\t')) t--;
        if (t - s >= 2 && *s == '"' && t[-1] == '"') { s++; t--; }
        if (t > s) sv_add(out, s, (int)(t - s));
        p = e;
        while (*p == '\r' || *p == '\n') p++;
    }
    xfree(b);
}

/* WinFD name -> 7-zip pattern: '/' -> '\', "*.*" -> "*" (7-zip's "*.*" needs a dot) */
static void norm_name(char *s)
{
    int n = lstrlenA(s);
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        if (is_lead(*p) && p[1]) { p++; continue; }
        if (*p == '/') *p = '\\';
    }
    if (n >= 3 && !lstrcmpA(s + n - 3, "*.*") && (n == 3 || s[n - 4] == '\\')) s[n - 2] = 0;
}

static int lower_a(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

/* wildcard match (* ?), ASCII case-insensitive, DBCS aware; a pattern that
   matches a folder also matches everything below it */
static int wmatch(const unsigned char *p, const unsigned char *s)
{
    while (*p) {
        if (*p == '*') {
            while (*p == '*') p++;
            if (!*p) return 1;
            for (const unsigned char *t = s; ; ) {
                if (wmatch(p, t)) return 1;
                if (!*t) return 0;
                t += (is_lead(*t) && t[1]) ? 2 : 1;
            }
        }
        if (!*s) return 0;
        int lp = (is_lead(*p) && p[1]) ? 2 : 1, ls = (is_lead(*s) && s[1]) ? 2 : 1;
        if (*p == '?') { p++; s += ls; continue; }
        if (lp != ls) return 0;
        if (lp == 2) { if (p[0] != s[0] || p[1] != s[1]) return 0; }
        else if (lower_a(*p) != lower_a(*s) && !((*p == '\\' || *p == '/') && (*s == '\\' || *s == '/'))) return 0;
        p += lp; s += ls;
    }
    return !*s || *s == '\\' || *s == '/';
}

static const char *base_name(const char *s)
{
    const char *b = s;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (is_lead(*p) && p[1]) { p++; continue; }
        if (*p == '\\' || *p == '/') b = (const char *)p + 1;
    }
    return b;
}

/* -u: keep entries that are missing at the destination or newer than the file there */
static void filter_update(ENGINE *e, const char *arc, const char *dest, BOOL junk, STRV *pats, STRV *out)
{
    HANDLE h = e->open(NULL, arc, 0);
    if (!h) return;
    ARCINFO ii;
    int dl = lstrlenA(dest);
    char *path = (char *)xalloc(dl + 600);
    for (int r = e->first(h, "*", &ii); r == 0; r = e->next(h, &ii)) {
        char name[520];
        lstrcpynA(name, ii.szFileName, sizeof name);
        norm_name(name);
        int hit = 0;
        for (int i = 0; i < pats->n && !hit; i++) hit = wmatch((const unsigned char *)pats->v[i], (const unsigned char *)name);
        if (!hit) continue;
        int nl = lstrlenA(name);
        if (nl && name[nl - 1] == '\\') continue;                         /* folder entry */
        if (ii.szAttribute[0] && (ii.szAttribute[0] == 'd' || ii.szAttribute[0] == 'D')) continue;
        lstrcpyA(path, dest);
        lstrcatA(path, junk ? base_name(name) : name);
        WCHAR *w = dupw(path);
        WIN32_FILE_ATTRIBUTE_DATA ad;
        BOOL exists = GetFileAttributesExW(w, GetFileExInfoStandard, &ad);
        xfree(w);
        if (exists) {
            FILETIME lt, ft;
            if (!DosDateTimeToFileTime(ii.wDate, ii.wTime, &lt) || !LocalFileTimeToFileTime(&lt, &ft)) continue;
            ULONGLONG a = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
            ULONGLONG b = ((ULONGLONG)ad.ftLastWriteTime.dwHighDateTime << 32) | ad.ftLastWriteTime.dwLowDateTime;
            if (a <= b + 20000000ULL) continue;                         /* not newer (2 s DOS granularity) */
        }
        sv_add(out, name, nl);
    }
    e->close(h);
    xfree(path);
}

/* -v: WinFD reads the file list from the text output, in the format of the
   DLL it called (LMZIP32 or UNZIP32), so build that text from the engine's
   FindFirst/FindNext instead of passing 7-zip's own "l" listing through. */
static int z_isUnzip32;               /* the hooked DLL is UNZIP32.DLL (else LMZIP32.DLL) */

typedef struct { char *p; DWORD n, cap; int full; } OUTBUF;
static void ob_line(OUTBUF *o, const char *s)
{
    DWORD l = (DWORD)lstrlenA(s);
    if (o->full || !o->p || o->n + l + 1 > o->cap) { o->full = 1; return; }   /* whole lines only */
    memcpy(o->p + o->n, s, l);
    o->n += l;
    o->p[o->n] = 0;
}

/* infozip: 0 = LMZIP32 (rounded), 1 = UNZIP32 entry (per mille, +5, /10), 2 = UNZIP32 total (per mille /10) */
static int ratio_pct(unsigned long long orig, unsigned long long comp, int infozip)
{
    if (!orig) return 0;
    long long d = ((long long)orig - (long long)comp) * 1000 / (long long)orig;   /* per mille, truncated */
    if (infozip == 1) return (int)((d + 5) / 10);
    if (infozip == 2) return (int)(d / 10);
    long long o = (long long)orig, x = (o - (long long)comp) * 100;
    return (int)(x >= 0 ? (x + o / 2) / o : -((-x + o / 2) / o));                /* LMZIP32: rounded */
}

static void z_method(const char *m, char *o)
{
    if (!lstrcmpiA(m, "Store")) lstrcpyA(o, "Stored");
    else if (!lstrcmpiA(m, "Deflate")) lstrcpyA(o, z_isUnzip32 ? "Deflate" : "DeflatN");
    else lstrcpynA(o, m, 8);
}

static int zip_list(ENGINE *e, HWND hwnd, const char *arc, char *out, DWORD outSize)
{
    (void)hwnd;
    HANDLE h = e->open(NULL, arc, 0);
    if (!h) return -1;
    OUTBUF o = { out, 0, outSize, 0 };
    if (out && outSize) out[0] = 0;
    int uz = z_isUnzip32;
    ob_line(&o, uz ? " Length  Method   Size  Ratio   Date    Time   CRC-32     Name\n"
                   : " Length  Method   Size  Ratio   Date      Time     CRC-32  Attr  Name\n");
    ob_line(&o, uz ? " ------  ------   ----  -----   ----    ----   ------     ----\n"
                   : " ------  ------   ----- -----   ----      ----    -------- ----  ----\n");
    ARCINFO ii;
    unsigned long tOrig = 0, tComp = 0, cnt = 0;      /* 32-bit sums, like the DLLs */
    char *line = (char *)xalloc(sizeof ii.szFileName + 128);
    for (int r = e->first(h, "*", &ii); r == 0; r = e->next(h, &ii)) {
        char name[sizeof ii.szFileName], meth[16], attr[8];
        lstrcpynA(name, ii.szFileName, sizeof name);
        for (unsigned char *p = (unsigned char *)name; *p; p++) {         /* '\' -> '/' as the zip DLLs give */
            if (is_lead(*p) && p[1]) { p++; continue; }
            if (*p == '\\') *p = '/';
        }
        z_method(ii.szMode, meth);
        int k = 0;
        for (; k < 4 && ii.szAttribute[k]; k++) attr[k] = (char)lower_a((unsigned char)ii.szAttribute[k]);
        for (; k < 4; k++) attr[k] = '-';
        attr[4] = 0;
        int rt = ratio_pct(ii.dwOriginalSize, ii.dwCompressedSize, uz);
        int mo = (ii.wDate >> 5) & 15, dy = ii.wDate & 31, yy = ((ii.wDate >> 9) + 80) % 100;
        int hh = ii.wTime >> 11, mi = (ii.wTime >> 5) & 63, ss = (ii.wTime & 31) * 2;
        if (uz)
            wsprintfA(line, "%7lu  %-7s%7lu %3d%%  %02d-%02d-%02d  %02d:%02d  %08lx   %s\n",
                      ii.dwOriginalSize, meth, ii.dwCompressedSize, rt, yy, mo, dy, hh, mi, ii.dwCRC, name);
        else
            wsprintfA(line, "%7lu  %-7s%7lu %s%3d%%  %02d-%02d-%02d  %02d:%02d:%02d  %08lx %s  %s\n",
                      ii.dwOriginalSize, meth, ii.dwCompressedSize, rt >= 100 ? " " : "", rt, mo, dy, yy, hh, mi, ss,
                      ii.dwCRC, attr, name);
        ob_line(&o, line);
        tOrig += ii.dwOriginalSize; tComp += ii.dwCompressedSize; cnt++;
    }
    e->close(h);
    int rt = ratio_pct(tOrig, tComp, uz ? 2 : 0);
    if (uz) {
        ob_line(&o, " ------          ------  ---                              -------\n");
        wsprintfA(line, "%7lu%16lu %3d%%                              %-7lu\n", tOrig, tComp, rt, cnt);
    } else {
        ob_line(&o, " ------          ------  ---                                     -------\n");
        wsprintfA(line, "%7lu%16lu %s%3d%%%44lu\n", tOrig, tComp, rt >= 100 ? " " : "", rt, cnt);
    }
    ob_line(&o, line);
    xfree(line);
    if (o.full) logf("zip list: output buffer too small (%lu bytes), list cut", (unsigned long)outSize);
    return 0;
}

static int WINAPI Z_Unzip(HWND hwnd, LPCSTR cmd, LPSTR out, DWORD outSize)
{
    loghex("zip cmd:", cmd);
    STRV a = { 0 }, names = { 0 }, sel = { 0 };
    split_args(cmd, &a);
    int extract = 0, update = 0, junk = 0, over = 0, list = 0;
    const char *pass = NULL, *arc = NULL, *dest = NULL;
    for (int i = 0; i < a.n; i++) {
        char *s = a.v[i];
        if (s[0] == '-' && !arc) {
            if (s[1] == 'P') { pass = s[2] ? s + 2 : (i + 1 < a.n ? a.v[++i] : ""); continue; }
            for (char *f = s + 1; *f; f++) {
                if (*f == 'x') extract = 1;
                else if (*f == 'u') update = extract = 1;
                else if (*f == 'j') junk = 1;
                else if (*f == 'o') over = 1;
                else if (*f == 'v' || *f == 'l') list = 1;
            }
        } else if (!arc) arc = s;
        else if (!dest && !(s[0] == '@') && (extract)) dest = s;
        else if (s[0] == '@') read_list(s + 1, &names);
        else sv_add(&names, s, lstrlenA(s));
    }
    int ret;
    ENGINE e;
    if (!arc || (!extract && !list) || !eng_load(&e)) {
        logf("zip cmd: passed to the original DLL");
        sv_free(&a); sv_free(&names);
        return z_origCmd ? z_origCmd(hwnd, cmd, out, outSize) : -1;
    }
    int arcLen = lstrlenA(arc);
    if (list) {
        ret = zip_list(&e, hwnd, arc, out, outSize);
        logf("zip list -> %d (out %lu bytes)", ret, (unsigned long)outSize);
        goto done;
    }
    /* destination folder with trailing '\' */
    char *dst = (char *)xalloc((dest ? lstrlenA(dest) : 0) + 4);
    lstrcpyA(dst, dest ? dest : ".");
    {
        int dl = lstrlenA(dst);
        if (dl && dst[dl - 1] != '\\' && dst[dl - 1] != '/') lstrcatA(dst, "\\");
    }
    if (!names.n) sv_add(&names, "*", 1);
    for (int i = 0; i < names.n; i++) norm_name(names.v[i]);
    /* -j is reversed between the two DLLs: UNZIP32 (Info-ZIP) junks the paths
       with it, LMZIP32 keeps the folders with it and junks them without it */
    int flat = z_isUnzip32 ? junk : !junk;
    STRV *use = &names;
    if (update) {
        filter_update(&e, arc, dst, flat, &names, &sel);
        use = &sel;
        logf("zip -u: %d of the requested entries are new or newer", sel.n);
        if (!sel.n) { ret = 0; xfree(dst); goto done; }
    }
    /* names go to a list file (CP932 + escape bytes; 7-zip32 reads it through the hooked MultiByteToWideChar) */
    WCHAR tmpDir[MAX_PATH], tmp[MAX_PATH];
    char tmpA[MAX_PATH * 2];
    DWORD td = GetTempPathW(MAX_PATH, tmpDir);
    if (!td || td >= MAX_PATH || !GetTempFileNameW(tmpDir, L"wzl", 0, tmp)) { ret = -1; xfree(dst); goto done; }
    w2a(tmp, -1, tmpA, sizeof tmpA);
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (f == INVALID_HANDLE_VALUE) { ret = -1; xfree(dst); goto done; }
    for (int i = 0; i < use->n; i++) {
        DWORD wr;
        WriteFile(f, use->v[i], lstrlenA(use->v[i]), &wr, NULL);
        WriteFile(f, "\r\n", 2, &wr, NULL);
        loghex("  name:", use->v[i]);
    }
    CloseHandle(f);
    {
        int cl = arcLen + lstrlenA(dst) + lstrlenA(tmpA) + (pass ? lstrlenA(pass) : 0) + 64;
        char *c = (char *)xalloc(cl);
        wsprintfA(c, "%s %s%s%s \"%s\" \"%s\" @\"%s\"", flat ? "e" : "x", over || update ? "-aoa" : "-aos",
                  pass ? " -p" : "", pass ? pass : "", arc, dst, tmpA);
        loghex("zip -> 7-zip32:", c);
        ret = e.cmd(hwnd, c, out, outSize);
        xfree(c);
    }
    DeleteFileW(tmp);
    xfree(dst);
    logf("zip extract -> %d", ret);
done:
    FreeLibrary(e.m);
    sv_free(&a); sv_free(&names); sv_free(&sel);
    return ret;
}

/* one entry point per DLL, so each call knows whose syntax and output format to use */
static Z_CMD z_origLm, z_origUz;
static int WINAPI Z_UnzipLm(HWND hwnd, LPCSTR cmd, LPSTR out, DWORD outSize)
{ z_isUnzip32 = 0; z_origCmd = z_origLm; return Z_Unzip(hwnd, cmd, out, outSize); }
static int WINAPI Z_UnzipUz(HWND hwnd, LPCSTR cmd, LPSTR out, DWORD outSize)
{ z_isUnzip32 = 1; z_origCmd = z_origUz; return Z_Unzip(hwnd, cmd, out, outSize); }

/* called from H_GetProcAddress for lookups made by WinFD.exe */
static FARPROC zip_redirect(HMODULE h, LPCSTR name, FARPROC r)
{
    if (lstrlenA(name) < 5) return r;
    if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, name, 5, "unzip", 5) != CSTR_EQUAL) return r;
    WCHAR p[MAX_PATH];
    DWORD n = GetModuleFileNameW(h, p, MAX_PATH);
    if (n < 11 || n >= MAX_PATH || (lstrcmpiW(p + n - 11, L"LMZIP32.DLL") && lstrcmpiW(p + n - 11, L"UNZIP32.DLL"))) return r;
    if (n > 11 && p[n - 12] != L'\\') return r;
    if (!zip_enabled()) return r;
    const char *s = name + 5;
    if (!*s) {
        if (!lstrcmpiW(p + n - 11, L"UNZIP32.DLL")) { z_origUz = (Z_CMD)r; return (FARPROC)Z_UnzipUz; }
        z_origLm = (Z_CMD)r; return (FARPROC)Z_UnzipLm;
    }
    if (!lstrcmpiA(s, "CheckArchive")) return (FARPROC)Z_CheckArchive;
    if (!lstrcmpiA(s, "OpenArchive")) return (FARPROC)Z_OpenArchive;
    if (!lstrcmpiA(s, "FindFirst")) return (FARPROC)Z_FindFirst;
    if (!lstrcmpiA(s, "FindNext")) return (FARPROC)Z_FindNext;
    if (!lstrcmpiA(s, "CloseArchive")) return (FARPROC)Z_CloseArchive;
    return r;
}
