/* wfdu test harness: uses ANSI APIs like WinFD does.  Run next to the proxy version.dll. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>

static int pass, fail;
#define CHECK(cond, ...) do { if (cond) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const WCHAR *names[] = {
    L"\xD83D\xDE00smile.txt",   /* emoji (surrogate pair) */
    L"caf\x00E9.txt",           /* best-fit victim */
    L"\x301Cwave.txt",          /* WAVE DASH, round-trip victim */
    L"\xD55C\xAD6D\xC5B4.txt",  /* hangul */
    L"\x666E\x901A\x306E\x540D\x524D.txt", /* plain Japanese */
    L"\xE000gaiji.txt",         /* PUA */
    L"\x8868\x793A.txt",        /* SJIS trail 0x5C */
    L"\xFF76\xFF85.txt",        /* halfwidth kana */
};
#define NN (sizeof names / sizeof names[0])

static void utf8(const WCHAR *w, char *o, int n) { WideCharToMultiByte(CP_UTF8, 0, w, -1, o, n, NULL, NULL); }

static void hexs(const char *s, char *o)
{
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c >= 0x20 && c < 0x7F) *o++ = (char)c;
        else o += sprintf(o, "<%02X>", c);
    }
    *o = 0;
}

static int read_all(const char *path, char *buf, int n)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    DWORD r = 0;
    ReadFile(h, buf, n - 1, &r, NULL);
    buf[r] = 0;
    CloseHandle(h);
    return (int)r;
}

static int existsW(const WCHAR *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: test <empty work dir (ASCII)>\n"); return 2; }
    WCHAR base[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, base, MAX_PATH);
    printf("proxy loaded: %s\n", GetModuleHandleA("version.dll") ? "yes" : "no");
    {   /* force use of version.dll import */
        DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d);
    }
    /* --- create fixtures with W APIs (not hooked) --- */
    WCHAR p[MAX_PATH], q[MAX_PATH];
    for (unsigned i = 0; i < NN; i++) {
        wsprintfW(p, L"%s\\%s", base, names[i]);
        HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        char u[256]; utf8(names[i], u, sizeof u);
        DWORD w; WriteFile(h, u, lstrlenA(u), &w, NULL); CloseHandle(h);
    }
    wsprintfW(p, L"%s\\\xD83D\xDCC1" L"dir", base); CreateDirectoryW(p, NULL);
    wsprintfW(p, L"%s\\\xD83D\xDCC1" L"dir\\\xD83C\xDF89" L"in.txt", base);
    { HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD w; WriteFile(h, "inner", 5, &w, NULL); CloseHandle(h); }

    /* --- 1. enumerate with FindFirstFileA, open each by the returned name --- */
    char baseA[MAX_PATH], pat[MAX_PATH];
    lstrcpyA(baseA, argv[1]);
    wsprintfA(pat, "%s\\*", baseA);
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA(pat, &fd);
    int files = 0, dirs = 0;
    char firstEmoji[MAX_PATH] = "", emojiDir[MAX_PATH] = "";
    printf("[1] listing\n");
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (!lstrcmpA(fd.cFileName, ".") || !lstrcmpA(fd.cFileName, "..")) continue;
            char hx[1024]; hexs(fd.cFileName, hx);
            printf("    %s\n", hx);
            char full[MAX_PATH]; wsprintfA(full, "%s\\%s", baseA, fd.cFileName);
            CHECK(GetFileAttributesA(full) != INVALID_FILE_ATTRIBUTES, "GetFileAttributesA %s", hx);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { dirs++; lstrcpyA(emojiDir, fd.cFileName); continue; }
            files++;
            WCHAR wn[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, fd.cFileName, -1, wn, MAX_PATH);
            char expect[256]; utf8(wn, expect, sizeof expect);
            char got[256];
            int r = read_all(full, got, sizeof got);
            CHECK(r >= 0 && !lstrcmpA(got, expect), "open/read %s (r=%d)", hx, r);
            if (!lstrcmpW(wn, names[0])) lstrcpyA(firstEmoji, fd.cFileName);
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    CHECK(files == (int)NN, "file count %d", files);
    CHECK(dirs == 1, "dir count %d", dirs);

    /* --- 2. copy / move / delete via kernel32 A --- */
    printf("[2] copy/move/delete (%s)\n", firstEmoji[0] ? "emoji file" : "none");
    char src[MAX_PATH], dst[MAX_PATH], dst2[MAX_PATH];
    wsprintfA(src, "%s\\%s", baseA, firstEmoji);
    wsprintfA(dst, "%s.copy", src);
    wsprintfA(dst2, "%s.moved", src);
    CHECK(CopyFileA(src, dst, TRUE), "CopyFileA err=%lu", GetLastError());
    wsprintfW(p, L"%s\\%s.copy", base, names[0]);
    CHECK(existsW(p), "copy exists with real name");
    CHECK(MoveFileA(dst, dst2), "MoveFileA err=%lu", GetLastError());
    wsprintfW(q, L"%s\\%s.moved", base, names[0]);
    CHECK(existsW(q) && !existsW(p), "move result");
    CHECK(DeleteFileA(dst2), "DeleteFileA err=%lu", GetLastError());
    CHECK(!existsW(q), "deleted");

    /* --- 3. SHFileOperationA copy into emoji dir, then delete --- */
    printf("[3] SHFileOperationA\n");
    char from[MAX_PATH + 2] = {0}, to[MAX_PATH + 2] = {0};
    wsprintfA(from, "%s", src);
    wsprintfA(to, "%s\\%s", baseA, emojiDir);
    SHFILEOPSTRUCTA op = {0};
    op.wFunc = FO_COPY; op.pFrom = from; op.pTo = to;
    op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    int r = SHFileOperationA(&op);
    wsprintfW(p, L"%s\\\xD83D\xDCC1" L"dir\\%s", base, names[0]);
    CHECK(r == 0 && existsW(p), "SH copy r=%d", r);
    char del[MAX_PATH + 2] = {0};
    wsprintfA(del, "%s\\%s\\%s", baseA, emojiDir, firstEmoji);
    SHFILEOPSTRUCTA op2 = {0};
    op2.wFunc = FO_DELETE; op2.pFrom = del;
    op2.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    r = SHFileOperationA(&op2);
    CHECK(r == 0 && !existsW(p), "SH delete r=%d", r);

    /* --- 4. current directory / full path --- */
    printf("[4] current directory\n");
    char dirA[MAX_PATH]; wsprintfA(dirA, "%s\\%s", baseA, emojiDir);
    CHECK(SetCurrentDirectoryA(dirA), "SetCurrentDirectoryA err=%lu", GetLastError());
    char cur[MAX_PATH];
    DWORD n = GetCurrentDirectoryA(MAX_PATH, cur);
    CHECK(n && !lstrcmpiA(cur, dirA), "GetCurrentDirectoryA");
    WCHAR wcur[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, wcur);
    wsprintfW(p, L"%s\\\xD83D\xDCC1" L"dir", base);
    CHECK(!lstrcmpiW(wcur, p), "real cwd matches");
    /* relative open of the inner emoji file: get its A name by listing */
    f = FindFirstFileA("*.txt", &fd);
    CHECK(f != INVALID_HANDLE_VALUE, "relative FindFirstFileA");
    if (f != INVALID_HANDLE_VALUE) {
        FindClose(f);
        char got[64];
        CHECK(read_all(fd.cFileName, got, sizeof got) == 5 && !lstrcmpA(got, "inner"), "relative open");
        char full[MAX_PATH]; char *part = NULL;
        n = GetFullPathNameA(fd.cFileName, MAX_PATH, full, &part);
        CHECK(n && part && !lstrcmpA(part, fd.cFileName), "GetFullPathNameA filepart");
    }
    SetCurrentDirectoryW(base);

    /* --- 5. mkdir / rmdir with emoji name (name built from an escaped listing name) --- */
    printf("[5] mkdir/rmdir\n");
    char nd[MAX_PATH]; wsprintfA(nd, "%s\\%s.newdir", baseA, emojiDir);
    CHECK(CreateDirectoryA(nd, NULL), "CreateDirectoryA");
    wsprintfW(p, L"%s\\\xD83D\xDCC1" L"dir.newdir", base);
    CHECK(existsW(p), "new dir real name");
    CHECK(RemoveDirectoryA(nd), "RemoveDirectoryA");

    /* --- 6. SHGetFileInfoA / GetProcAddress hooking --- */
    printf("[6] shell info / GetProcAddress\n");
    SHFILEINFOA sfi = {0};
    DWORD_PTR rr = SHGetFileInfoA(src, 0, &sfi, sizeof sfi, SHGFI_DISPLAYNAME | SHGFI_TYPENAME);
    CHECK(rr != 0 && sfi.szDisplayName[0], "SHGetFileInfoA");
    typedef int(WINAPI * MB)(UINT, DWORD, LPCCH, int, LPWSTR, int);
    MB mb = (MB)GetProcAddress(GetModuleHandleA("kernel32.dll"), "MultiByteToWideChar");
    WCHAR wn[MAX_PATH]; mb(CP_ACP, 0, firstEmoji, -1, wn, MAX_PATH);
    CHECK(!lstrcmpW(wn, names[0]), "GetProcAddress(MultiByteToWideChar) decodes");

    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
