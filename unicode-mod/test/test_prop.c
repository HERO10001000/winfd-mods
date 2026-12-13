/* Properties test: get OpenPropSheet from WfdTool.dll like WinFD and check that properties windows open.
   test_prop <work dir (ASCII)>   (exe folder: version.dll, WfdTool.dll, WfdTlex.dll)
   Opens real properties windows for a moment and closes them again. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <stdio.h>

typedef BOOL(WINAPI *OPENPROP)(HWND, LPCSTR);
static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static HWND g_owner;
static int g_count;
static WCHAR g_title[256];

static BOOL CALLBACK enum_w(HWND w, LPARAM lp)
{
    DWORD pid; GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && w != g_owner) {
        if (!g_count) GetWindowTextW(w, g_title, 256);
        g_count++;
        PostMessageW(w, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

/* pump messages, then count (and close) the visible windows of this process */
static int wait_windows(void)
{
    g_count = 0; g_title[0] = 0;
    MSG m;
    for (DWORD end = GetTickCount() + 2500; GetTickCount() < end; Sleep(20))
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    EnumWindows(enum_w, 0);
    for (DWORD end = GetTickCount() + 800; GetTickCount() < end; Sleep(20))
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    return g_count;
}

static int starts_with(const WCHAR *s, const WCHAR *p) { return !wcsncmp(s, p, lstrlenW(p)); }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    OleInitialize(NULL);
    g_owner = CreateWindowExA(0, "STATIC", "test_prop owner", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, NULL, NULL, NULL, NULL);
    ShowWindow(g_owner, SW_SHOWMINNOACTIVE);

    WCHAR wdir[MAX_PATH], we[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, wdir, MAX_PATH);
    CreateDirectoryW(wdir, NULL);
    wsprintfW(we, L"%s\\\xD83D\xDE00smile.txt", wdir);
    HANDLE f = CreateFileW(we, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); CloseHandle(f);
    char plain[MAX_PATH]; wsprintfA(plain, "%s\\plain.txt", argv[1]);
    f = CreateFileA(plain, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); CloseHandle(f);
    char pat[MAX_PATH], emoji[MAX_PATH]; WIN32_FIND_DATAA fd;
    wsprintfA(pat, "%s\\*smile.txt", argv[1]);
    HANDLE h = FindFirstFileA(pat, &fd); FindClose(h);
    wsprintfA(emoji, "%s\\%s", argv[1], fd.cFileName);

    HMODULE t = LoadLibraryA("WfdTool.dll");
    OPENPROP op = t ? (OPENPROP)GetProcAddress(t, "OpenPropSheet") : NULL;
    CHECK(op != NULL, "OpenPropSheet from WfdTool.dll");
    if (!op) return 1;
    char list[3 * MAX_PATH];

    /* 1. plain name */
    memset(list, 0, sizeof list); lstrcpyA(list, plain);
    CHECK(op(g_owner, list), "OpenPropSheet(plain) returns TRUE");
    CHECK(wait_windows() == 1, "plain: one properties window (%d)", g_count);
    CHECK(starts_with(g_title, L"plain.txt"), "plain: title starts with the name (%ls)", g_title);

    /* 2. emoji name */
    memset(list, 0, sizeof list); lstrcpyA(list, emoji);
    CHECK(op(g_owner, list), "OpenPropSheet(emoji) returns TRUE");
    CHECK(wait_windows() == 1, "emoji: one properties window (%d)", g_count);
    CHECK(starts_with(g_title, L"\xD83D\xDE00smile.txt"), "emoji: title starts with the real name");

    /* 3. two files of one folder -> one window for both */
    memset(list, 0, sizeof list); lstrcpyA(list, plain); lstrcpyA(list + lstrlenA(plain) + 1, emoji);
    CHECK(op(g_owner, list), "OpenPropSheet(2 files) returns TRUE");
    CHECK(wait_windows() == 1, "2 files: one properties window (%d)", g_count);

    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
