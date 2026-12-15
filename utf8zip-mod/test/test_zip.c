/* zip redirect test: call LMZIP32 exactly like WinFD does and check names / extracted files.
   test_zip <work dir (ASCII)>; the work dir holds flag.zip noflag.zip sjis.zip.
   The exe folder must contain the new version.dll, LMZIP32.DLL and UNGCA32.DLL (or 7-zip32.dll). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef struct {
    DWORD dwOriginalSize, dwCompressedSize, dwCRC;
    UINT uFlag, uOSType;
    WORD wRatio, wDate, wTime;
    char szFileName[513], dummy1[3], szAttribute[8], szMode[8];
} INDIVIDUALINFO;
typedef int(WINAPI *CMD)(HWND, LPCSTR, LPSTR, DWORD);
typedef BOOL(WINAPI *CHECK)(LPCSTR, int);
typedef HANDLE(WINAPI *OPEN)(HWND, LPCSTR, DWORD);
typedef int(WINAPI *CLOSE)(HANDLE);
typedef int(WINAPI *FIRST)(HANDLE, LPCSTR, INDIVIDUALINFO *);
typedef int(WINAPI *NEXT)(HANDLE, INDIVIDUALINFO *);

static int pass, fail;
#define CHECKT(c, ...) do { if (c) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static CMD cmd; static CHECK chk; static OPEN op; static CLOSE cl; static FIRST ff; static NEXT fn;
static char work[MAX_PATH];

/* names WinFD would show, converted to UTF-16 via the hooked MultiByteToWideChar */
static int list(const char *arc, char names[][520], WCHAR wnames[][260])
{
    int n = 0;
    CHECKT(chk(arc, 0), "CheckArchive %s", arc);
    HANDLE h = op(NULL, arc, 1);
    CHECKT(h != NULL, "OpenArchive %s", arc);
    if (!h) return 0;
    INDIVIDUALINFO ii;
    for (int r = ff(h, "*", &ii); r == 0 && n < 16; r = fn(h, &ii), n++) {
        lstrcpyA(names[n], ii.szFileName);
        MultiByteToWideChar(CP_ACP, 0, ii.szFileName, -1, wnames[n], 260);
    }
    cl(h);
    return n;
}

static int has(WCHAR wn[][260], int n, const WCHAR *want)
{
    for (int i = 0; i < n; i++) {
        WCHAR t[260]; lstrcpyW(t, wn[i]);
        for (WCHAR *p = t; *p; p++) if (*p == L'/') *p = L'\\';
        if (!lstrcmpW(t, want)) return 1;
    }
    return 0;
}

static int exists_w(const WCHAR *dir, const WCHAR *name, const char *content_utf8)
{
    WCHAR p[MAX_PATH]; wsprintfW(p, L"%S\\%s\\%s", work, dir, name);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    char b[256]; DWORD rd = 0; ReadFile(f, b, sizeof b - 1, &rd, NULL); b[rd] = 0;
    CloseHandle(f);
    return !content_utf8 || strstr(b, content_utf8) != NULL;
}

static void mkd(const char *sub) { char p[MAX_PATH]; wsprintfA(p, "%s\\%s", work, sub); CreateDirectoryA(p, NULL); }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    lstrcpyA(work, argv[1]);
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    HMODULE h = LoadLibraryA("LMZIP32.DLL");
    CHECKT(h != NULL, "load LMZIP32");
    if (!h) return 1;
    cmd = (CMD)GetProcAddress(h, "Unzip");
    chk = (CHECK)GetProcAddress(h, "UnzipCheckArchive");
    op = (OPEN)GetProcAddress(h, "UnzipOpenArchive");
    cl = (CLOSE)GetProcAddress(h, "UnzipCloseArchive");
    ff = (FIRST)GetProcAddress(h, "UnzipFindFirst");
    fn = (NEXT)GetProcAddress(h, "UnzipFindNext");

    char arc[MAX_PATH], line[2048], msg[4096], names[16][520];
    WCHAR wn[16][260];

    /* 1. UTF-8 flagged zip: listing */
    wsprintfA(arc, "%s\\flag.zip", work);
    int n = list(arc, names, wn);
    CHECKT(n == 5, "flag.zip entries %d", n);
    CHECKT(has(wn, n, L"\x65E5\x672C\x8A9E\x30C6\x30B9\x30C8.txt"), "name 日本語テスト.txt");
    CHECKT(has(wn, n, L"\xD83C\xDF81\x30D7\x30EC\x30BC\x30F3\x30C8.txt"), "name 🎁プレゼント.txt");
    CHECKT(has(wn, n, L"caf\x00E9.txt"), "name café.txt");
    CHECKT(has(wn, n, L"\x30D5\x30A9\x30EB\x30C0\\\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt"), "name フォルダ\\中身ファイル.txt");

    /* 2. -v listing call (WinFD does it before opening) */
    wsprintfA(line, "-v \"%s\"", arc);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "-v");

    /* 3. view: -x -j -o arc tmp\ "name" with the emoji entry */
    int emoji = -1;
    for (int i = 0; i < n; i++) if (wn[i][0] == 0xD83C) emoji = i;
    mkd("v");
    wsprintfA(line, "-x -j -o \"%s\" \"%s\\v\\\" \"%s\"", arc, work, names[emoji]);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "view extract ret");
    CHECKT(exists_w(L"v", L"\xD83C\xDF81\x30D7\x30EC\x30BC\x30F3\x30C8.txt", "\xE5\x86\x85\xE5\xAE\xB9"), "view: emoji file extracted with content");

    /* 4. U key with a list file: -u -j -o arc dest\ @list
       (LMZIP32's -j keeps the folders; it is the other way round in UNZIP32) */
    mkd("u");
    char lst[MAX_PATH]; wsprintfA(lst, "%s\\$UNPACK.LST", work);
    HANDLE f = CreateFileA(lst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    for (int i = 0; i < n; i++) { DWORD w; char b[600]; int l = wsprintfA(b, "\"%s\"\r\n", names[i]); WriteFile(f, b, l, &w, NULL); }
    CloseHandle(f);
    wsprintfA(line, "-u -j -o \"%s\" \"%s\\u\\\" @%s", arc, work, lst);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "U extract ret");
    CHECKT(exists_w(L"u", L"\x65E5\x672C\x8A9E\x30C6\x30B9\x30C8.txt", NULL), "U: 日本語テスト.txt");
    CHECKT(exists_w(L"u", L"caf\x00E9.txt", NULL), "U: café.txt");
    CHECKT(exists_w(L"u", L"\x30D5\x30A9\x30EB\x30C0\\\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "U -j: フォルダ\\中身ファイル.txt (folder kept)");
    CHECKT(!exists_w(L"u", L"\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "U -j: not flattened");
    CHECKT(exists_w(L"u", L"ascii.txt", NULL), "U: ascii.txt");

    /* 5. -u again: nothing is newer -> success, file untouched */
    WCHAR p[MAX_PATH]; wsprintfW(p, L"%S\\u\\ascii.txt", work);
    HANDLE fh = CreateFileW(p, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    DWORD w; WriteFile(fh, "local", 5, &w, NULL); CloseHandle(fh);   /* now newer than the entry */
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "U again ret");
    CHECKT(exists_w(L"u", L"ascii.txt", "local"), "U again: newer local file kept");

    /* 6. -x -j (LMZIP32: folders kept), whole archive via "*.*" */
    mkd("x");
    wsprintfA(line, "-x -j -o \"%s\" \"%s\\x\\\" \"*.*\"", arc, work);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "x all ret");
    CHECKT(exists_w(L"x", L"\x30D5\x30A9\x30EB\x30C0\\\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "x: フォルダ\\中身ファイル.txt");
    CHECKT(exists_w(L"x", L"\xD83C\xDF81\x30D7\x30EC\x30BC\x30F3\x30C8.txt", NULL), "x: emoji file");

    /* 6b. -x without -j (LMZIP32: everything flat) */
    mkd("xf");
    wsprintfA(line, "-x -o \"%s\" \"%s\\xf\\\" \"*.*\"", arc, work);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "x flat ret");
    CHECKT(exists_w(L"xf", L"\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "x without -j: 中身ファイル.txt flat");
    CHECKT(!exists_w(L"xf", L"\x30D5\x30A9\x30EB\x30C0\\\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "x without -j: no folder");

    /* 7. folder pattern like WinFD's "dir\*.*" */
    mkd("d");
    char dir[520]; lstrcpyA(dir, names[3]); *strrchr(dir, (strchr(dir, '/') ? '/' : '\\')) = 0;
    wsprintfA(line, "-x -j -o \"%s\" \"%s\\d\\\" \"%s\\*.*\"", arc, work, dir);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "dir ret");
    CHECKT(exists_w(L"d", L"\x30D5\x30A9\x30EB\x30C0\\\x4E2D\x8EAB\x30D5\x30A1\x30A4\x30EB.txt", NULL), "dir: content extracted");
    CHECKT(!exists_w(L"d", L"ascii.txt", NULL), "dir: other files not extracted");

    /* 8. traditional CP932 zip still works */
    wsprintfA(arc, "%s\\sjis.zip", work);
    n = list(arc, names, wn);
    CHECKT(n == 3, "sjis.zip entries %d", n);
    CHECKT(has(wn, n, L"\x65E5\x672C\x8A9E\x30C6\x30B9\x30C8.txt"), "sjis name 日本語テスト.txt");
    mkd("s");
    wsprintfA(line, "-x -j -o \"%s\" \"%s\\s\\\" \"%s\"", arc, work, names[0]);
    CHECKT(cmd(NULL, line, msg, sizeof msg) == 0, "sjis extract ret");
    CHECKT(exists_w(L"s", L"\x65E5\x672C\x8A9E\x30C6\x30B9\x30C8.txt", NULL), "sjis: extracted");

    /* 9. UTF-8 zip without the flag (needs the ungarbled 7-zip32; informational) */
    wsprintfA(arc, "%s\\noflag.zip", work);
    n = list(arc, names, wn);
    printf("noflag.zip (host MS-DOS): %s\n", has(wn, n, L"\x65E5\x672C\x8A9E\x30C6\x30B9\x30C8.txt") ? "names OK" : "names garbled (expected)");
    wsprintfA(arc, "%s\\mac.zip", work);
    n = list(arc, names, wn);
    printf("mac.zip (host Unix): %s\n", has(wn, n, L"\xD83C\xDF81\x30D7\x30EC\x30BC\x30F3\x30C8.txt") ? "names OK" : "names garbled (needs the ungarbled 7-zip32.dll)");

    /* 10. -v text: WinFD reads the file list from it, so it must look like the
       original DLL's.  LMZIP32o.DLL / UNZIP32o.DLL are unredirected copies. */
    {
        static const char *dlls[][3] = { { "LMZIP32.DLL", "LMZIP32o.DLL", "Unzip" }, { "UNZIP32.DLL", "UNZIP32o.DLL", "UnZip" } };
        static const char *zips[] = { "var.zip", "sjis.zip" };
        static char a[65536], b[65536];
        for (int d = 0; d < 2; d++) {
            HMODULE mr = LoadLibraryA(dlls[d][0]), mo = LoadLibraryA(dlls[d][1]);
            if (!mr || !mo) { printf("(%s or %s missing: -v text not compared)\n", dlls[d][0], dlls[d][1]); continue; }
            CMD cr = (CMD)GetProcAddress(mr, dlls[d][2]), co = (CMD)GetProcAddress(mo, dlls[d][2]);
            for (int z = 0; z < 2; z++) {
                wsprintfA(arc, "%s\\%s", work, zips[z]);
                wsprintfA(line, "-v \"%s\"", arc);
                memset(a, 0, sizeof a); memset(b, 0, sizeof b);   /* LMZIP32 does not always end its text with NUL */
                int ra = cr(NULL, line, a, sizeof a), rb = co(NULL, line, b, sizeof b);
                CHECKT(ra == 0 && rb == 0, "%s -v %s ret %d / %d", dlls[d][0], zips[z], ra, rb);
                CHECKT(!lstrcmpA(a, b), "%s -v %s text differs:\n--- redirected\n%s--- original\n%s", dlls[d][0], zips[z], a, b);
            }
            /* UTF-8 names come out in the escape encoding, one line per entry */
            wsprintfA(arc, "%s\\flag.zip", work);
            wsprintfA(line, "-v \"%s\"", arc);
            a[0] = 0;
            cr(NULL, line, a, sizeof a);
            WCHAR wa[8192];
            MultiByteToWideChar(CP_ACP, 0, a, -1, wa, 8192);
            CHECKT(wcsstr(wa, L"  \xD83C\xDF81\x30D7\x30EC\x30BC\x30F3\x30C8.txt\n") != NULL, "%s -v flag.zip: emoji name line", dlls[d][0]);
            CHECKT(wcsstr(wa, L"  caf\x00E9.txt\n") != NULL, "%s -v flag.zip: café line", dlls[d][0]);
            CHECKT(wcsstr(wa, L"\x30D5\x30A9\x30EB\x30C0/\x4E2D\x8EAB") != NULL, "%s -v flag.zip: '/' separator", dlls[d][0]);
            /* a buffer too small for the list gets whole lines only */
            static char sm[200];
            wsprintfA(arc, "%s\\var.zip", work);
            wsprintfA(line, "-v \"%s\"", arc);
            CHECKT(cr(NULL, line, sm, sizeof sm) == 0 && lstrlenA(sm) < (int)sizeof sm && sm[lstrlenA(sm) - 1] == '\n', "%s -v small buffer", dlls[d][0]);
        }
    }

    /* 11. folder layout after extraction must match the original DLL's
       (-j keeps folders in LMZIP32 and junks them in UNZIP32) */
    {
        static const char *dlls[][3] = { { "LMZIP32.DLL", "LMZIP32o.DLL", "Unzip" }, { "UNZIP32.DLL", "UNZIP32o.DLL", "UnZip" } };
        static const char *opts[] = { "-x -j -o", "-x -o", "-u -j -o", "-u -o" };
        char tl[MAX_PATH]; wsprintfA(tl, "%s\\tree.lst", work);
        HANDLE lf = CreateFileA(tl, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        DWORD wr; const char *lt = "\"sub/a.txt\"\r\n\"sub/deep/c.txt\"\r\n\"b.txt\"\r\n";
        WriteFile(lf, lt, lstrlenA(lt), &wr, NULL); CloseHandle(lf);
        wsprintfA(arc, "%s\\tree.zip", work);
        mkd("t");
        for (int d = 0; d < 2; d++) {
            HMODULE mr = LoadLibraryA(dlls[d][0]), mo = LoadLibraryA(dlls[d][1]);
            if (!mr || !mo) continue;
            CMD cf[2] = { (CMD)GetProcAddress(mr, dlls[d][2]), (CMD)GetProcAddress(mo, dlls[d][2]) };
            for (int k = 0; k < 4; k++) {
                char got[2][512];
                for (int v = 0; v < 2; v++) {
                    char sub[64]; wsprintfA(sub, "t\\%d%d%d", d, k, v); mkd(sub);
                    if (k < 2) wsprintfA(line, "%s \"%s\" \"%s\\%s\\\" \"sub/a.txt\" \"sub/deep/c.txt\" \"b.txt\"", opts[k], arc, work, sub);
                    else wsprintfA(line, "%s \"%s\" \"%s\\%s\\\" @%s", opts[k], arc, work, sub, tl);
                    cf[v](NULL, line, msg, sizeof msg);
                    /* which of the expected places got the files */
                    static const char *where[] = { "sub\\a.txt", "sub\\deep\\c.txt", "a.txt", "c.txt", "b.txt" };
                    got[v][0] = 0;
                    for (int q = 0; q < 5; q++) {
                        char pth[MAX_PATH]; wsprintfA(pth, "%s\\%s\\%s", work, sub, where[q]);
                        if (GetFileAttributesA(pth) != INVALID_FILE_ATTRIBUTES) { lstrcatA(got[v], where[q]); lstrcatA(got[v], " "); }
                    }
                }
                CHECKT(!lstrcmpA(got[0], got[1]) && got[0][0], "%s %s: layout [%s] (original DLL: [%s])", dlls[d][0], opts[k], got[0], got[1]);
            }
        }
    }

    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
