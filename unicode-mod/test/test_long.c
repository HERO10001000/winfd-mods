/* test_long: names whose escaped form is longer than MAX_PATH bytes get an
   alias (head + token + extension) that works with the A APIs. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

static int pass, fail;
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); ok ? pass++ : fail++; }

static void put(const WCHAR *path, const char *data)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w; WriteFile(f, data, lstrlenA(data), &w, NULL); CloseHandle(f);
}

static int read_a(const char *path, char *out, int cb)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD r = 0; ReadFile(f, out, cb - 1, &r, NULL); out[r] = 0; CloseHandle(f);
    return 1;
}

/* find the entry whose A name starts with pre */
static int find_a(const char *dir, const char *pre, char *name)
{
    char pat[1024]; wsprintfA(pat, "%s\\*", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    int ok = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do { if (!ok && !strncmp(fd.cFileName, pre, lstrlenA(pre))) { lstrcpyA(name, fd.cFileName); ok = 1; } } while (FindNextFileA(h, &fd));
    FindClose(h);
    return ok;
}

static int has_q(const char *s) { for (; *s; s++) if (*s == '?') return 1; return 0; }

int main(void)
{
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }   /* load the proxy */
    WCHAR tmp[MAX_PATH], dir[MAX_PATH], a[600], b[600], sub[600], inner[700];
    GetTempPathW(MAX_PATH, tmp);
    wsprintfW(dir, L"%swfdu_long", tmp);
    CreateDirectoryW(dir, NULL);

    /* 70 emoji (280 bytes escaped) and 90 Hanzi not in CP932 + ".txt" */
    WCHAR emo[200] = L"e_", han[200] = L"h_";
    for (int i = 0; i < 70; i++) lstrcatW(emo, L"\xD83D\xDE00");
    for (int i = 0; i < 90; i++) lstrcatW(han, (i & 1) ? L"\x4EEC" : L"\x4E2A");
    WCHAR han2[200]; lstrcpyW(han2, han); han2[lstrlenW(han2) - 1] = 0x8FD9;   /* differs only near the end */
    lstrcatW(emo, L".txt"); lstrcatW(han, L".txt"); lstrcatW(han2, L".txt");
    wsprintfW(a, L"%s\\%s", dir, emo); put(a, "emoji");
    wsprintfW(b, L"%s\\%s", dir, han); put(b, "hanzi");
    wsprintfW(b, L"%s\\%s", dir, han2); put(b, "hanzi2");
    wsprintfW(sub, L"%s\\d_", dir);
    for (int i = 0; i < 70; i++) lstrcatW(sub, L"\x4E2A");
    CreateDirectoryW(sub, NULL);
    wsprintfW(inner, L"%s\\in.txt", sub); put(inner, "inner");

    char dirA[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, dir, -1, dirA, MAX_PATH, NULL, NULL);
    char ne[MAX_PATH], nh[MAX_PATH], nh2[MAX_PATH], nd[MAX_PATH], p[2048], buf[64];
    nh2[0] = 0;

    check(find_a(dirA, "e_", ne) && !has_q(ne) && lstrlenA(ne) < MAX_PATH, "emoji name listed without '?'");
    check(lstrlenA(ne) > 4 && !lstrcmpA(ne + lstrlenA(ne) - 4, ".txt"), "alias keeps the extension");
    wsprintfA(p, "%s\\%s", dirA, ne);
    check(read_a(p, buf, sizeof buf) && !lstrcmpA(buf, "emoji"), "CreateFileA on the alias opens the file");

    /* the two Hanzi names share the head: aliases must differ and each open its own file */
    {
        char pat[1024]; wsprintfA(pat, "%s\\h_*", dirA);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int n = 0;
        if (h != INVALID_HANDLE_VALUE) {
            do { if (n == 0) lstrcpyA(nh, fd.cFileName); else lstrcpyA(nh2, fd.cFileName); n++; } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        check(n == 2 && lstrcmpA(nh, nh2) && !has_q(nh) && !has_q(nh2), "similar long names get different aliases");
        char b1[64] = "", b2[64] = "";
        wsprintfA(p, "%s\\%s", dirA, nh); read_a(p, b1, sizeof b1);
        wsprintfA(p, "%s\\%s", dirA, nh2); read_a(p, b2, sizeof b2);
        check((!lstrcmpA(b1, "hanzi") && !lstrcmpA(b2, "hanzi2")) || (!lstrcmpA(b1, "hanzi2") && !lstrcmpA(b2, "hanzi")), "each alias opens its own file");
    }

    /* same alias on every listing */
    { char again[MAX_PATH]; check(find_a(dirA, "e_", again) && !lstrcmpA(again, ne), "alias is stable between listings"); }

    /* long folder: enter it, current directory round-trips, files inside open */
    check(find_a(dirA, "d_", nd) && !has_q(nd), "long folder name listed without '?'");
    wsprintfA(p, "%s\\%s", dirA, nd);
    check(SetCurrentDirectoryA(p), "SetCurrentDirectoryA into the aliased folder");
    char cur[2048] = "";
    DWORD cl = GetCurrentDirectoryA(sizeof cur, cur);
    check(cl > 0 && !lstrcmpiA(cur, p), "GetCurrentDirectoryA gives the same alias path");
    check(read_a("in.txt", buf, sizeof buf) && !lstrcmpA(buf, "inner"), "relative open inside the aliased folder");
    char full[2048] = "", *part = NULL;
    GetFullPathNameA("in.txt", sizeof full, full, &part);
    wsprintfA(p, "%s\\%s\\in.txt", dirA, nd);
    check(!lstrcmpiA(full, p) && part && !lstrcmpA(part, "in.txt"), "GetFullPathNameA through the aliased folder");
    SetCurrentDirectoryW(tmp);

    /* rename via alias, then back to a long name typed in full (escaped) */
    {
        char from[1024], to[1024];
        wsprintfA(from, "%s\\%s", dirA, ne); wsprintfA(to, "%s\\short.txt", dirA);
        check(MoveFileA(from, to), "MoveFileA from the alias");
        WCHAR w[MAX_PATH]; wsprintfW(w, L"%s\\short.txt", dir);
        check(GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(a) == INVALID_FILE_ATTRIBUTES, "renamed on disk");
        check(MoveFileA(to, from), "MoveFileA back to the alias name");
        check(GetFileAttributesW(a) != INVALID_FILE_ATTRIBUTES, "original long name restored");
    }

    /* folders whose full path is near or over MAX_PATH characters */
    for (int len = 190; len <= 230; len += 40) {
        WCHAR big[1024], bigp[1100], f[1200];
        wsprintfW(big, L"%s\\L%d_", dir, len);
        for (int i = 0; i < len; i++) lstrcatW(big, (i % 3) ? L"\x4E2A" : L"\x3042");
        wsprintfW(bigp, L"\\\\?\\%s", big);
        CreateDirectoryW(bigp, NULL);
        wsprintfW(f, L"%s\\%s", bigp, L"in.txt"); put(f, "deep");
        char nm[MAX_PATH], pre[16], msg[160], dA[2048], pat[2100];
        wsprintfA(pre, "L%d_", len);
        check(find_a(dirA, pre, nm), "very long folder listed");
        wsprintfA(dA, "%s\\%s", dirA, nm);
        wsprintfA(pat, "%s\\*", dA);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int seen = 0;
        if (h != INVALID_HANDLE_VALUE) { do if (!lstrcmpA(fd.cFileName, "in.txt")) seen = 1; while (FindNextFileA(h, &fd)); FindClose(h); }
        wsprintfA(msg, "listing inside a %d-char folder (full path %d chars)", len, lstrlenW(big)); check(seen, msg);
        wsprintfA(pat, "%s\\in.txt", dA);
        check(read_a(pat, buf, sizeof buf) && !lstrcmpA(buf, "deep"), "open a file by absolute path inside it");
        check(SetCurrentDirectoryA(dA), "SetCurrentDirectoryA into it");
        cur[0] = 0; GetCurrentDirectoryA(sizeof cur, cur);
        check(!lstrcmpiA(cur, dA), "GetCurrentDirectoryA returns it");
        h = FindFirstFileA("*", &fd); seen = 0;
        if (h != INVALID_HANDLE_VALUE) { do if (!lstrcmpA(fd.cFileName, "in.txt")) seen = 1; while (FindNextFileA(h, &fd)); FindClose(h); }
        check(seen, "relative listing inside it");
        check(read_a("in.txt", buf, sizeof buf) && !lstrcmpA(buf, "deep"), "relative open inside it");
        check(CopyFileA("in.txt", "copy.txt", FALSE) && DeleteFileA("copy.txt"), "copy and delete inside it");
        check(SetCurrentDirectoryA(".."), "SetCurrentDirectoryA(\"..\") back out");
        cur[0] = 0; GetCurrentDirectoryA(sizeof cur, cur);
        check(!lstrcmpiA(cur, dirA), "back in the parent");
        SetCurrentDirectoryW(tmp);
        DeleteFileW(f); RemoveDirectoryW(bigp);
    }

    /* nested long folders (Unicode and plain ASCII): every A path WinFD sees stays
       within 259 bytes, and listing / current directory / full path agree */
    for (int kind = 0; kind < 2; kind++) {
        WCHAR p1[1200], p2[1400], pp[1500], f[1600];
        wsprintfW(p1, L"%s\\N%d_", dir, kind);
        for (int i = 0; i < 180; i++) lstrcatW(p1, kind ? L"y" : L"\x4E2A");
        lstrcpyW(p2, p1); lstrcatW(p2, L"\\M_");
        for (int i = 0; i < 200; i++) lstrcatW(p2, kind ? L"z" : L"\x4EEC");
        wsprintfW(pp, L"\\\\?\\%s", p1); CreateDirectoryW(pp, NULL);
        wsprintfW(pp, L"\\\\?\\%s", p2); CreateDirectoryW(pp, NULL);
        wsprintfW(f, L"%s\\in.txt", pp); put(f, "nested");
        char n1[MAX_PATH], n2[MAX_PATH], pre[8], a1[2048], a2[2048], msg[128], pat[2100];
        wsprintfA(pre, "N%d_", kind);
        check(find_a(dirA, pre, n1), "outer long folder listed");
        wsprintfA(a1, "%s\\%s", dirA, n1);
        check(find_a(a1, "M_", n2), "inner long folder listed");
        wsprintfA(a2, "%s\\%s", a1, n2);
        wsprintfA(msg, "%s: nested path fits in 259 bytes (%d)", kind ? "ASCII" : "Unicode", lstrlenA(a2) + 7);
        check(lstrlenA(a2) + 7 <= 259, msg);                       /* + "\in.txt" */
        wsprintfA(pat, "%s\\in.txt", a2);
        check(read_a(pat, buf, sizeof buf) && !lstrcmpA(buf, "nested"), "open the file in the nested folder");
        check(SetCurrentDirectoryA(a2), "SetCurrentDirectoryA into the nested folder");
        cur[0] = 0; GetCurrentDirectoryA(sizeof cur, cur);
        check(!lstrcmpiA(cur, a2), "GetCurrentDirectoryA matches the listed names");
        char n3[MAX_PATH]; WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA("*.txt", &fd);
        check(h != INVALID_HANDLE_VALUE && !lstrcmpA(fd.cFileName, "in.txt"), "relative listing in the nested folder");
        if (h != INVALID_HANDLE_VALUE) FindClose(h);
        (void)n3;
        SetCurrentDirectoryW(tmp);
        DeleteFileW(f);
        wsprintfW(pp, L"\\\\?\\%s", p2); RemoveDirectoryW(pp);
        wsprintfW(pp, L"\\\\?\\%s", p1); RemoveDirectoryW(pp);
    }

    /* short names are untouched */
    { WCHAR w[MAX_PATH]; wsprintfW(w, L"%s\\plain.txt", dir); put(w, "x"); char n[MAX_PATH];
      check(find_a(dirA, "plain", n) && !lstrcmpA(n, "plain.txt"), "short names unchanged"); DeleteFileW(w); }

    DeleteFileW(a); DeleteFileW(b); wsprintfW(b, L"%s\\%s", dir, han); DeleteFileW(b);
    DeleteFileW(inner); RemoveDirectoryW(sub); RemoveDirectoryW(dir);
    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail != 0;
}
