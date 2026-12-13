/* Clipboard test: put files on the clipboard the way WinFD.exe does (ANSI DROPFILES, CF_TEXT)
   and read them back the way Explorer / other programs do (Unicode).
   test_clip <work dir (ASCII)>   (exe folder: version.dll). The clipboard is cleared at the end. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>

static int pass, fail;
static HWND g_wnd;
/* the clipboard needs an owner window for SetClipboardData; retry while another program holds it */
static void open_cb(void) { for (int i = 0; i < 50 && !OpenClipboard(g_wnd); i++) Sleep(20); }
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* WinFD.exe 0x46DA50: GlobalAlloc(GHND|GMEM_SHARE, len + 0x14), DROPFILES{0x14,0,0,0,fWide=0} + "a\0b\0\0" */
static void put_files(const char *multi, int len)
{
    HGLOBAL g = GlobalAlloc(0x2042, (SIZE_T)len + 0x14);
    BYTE *p = (BYTE *)GlobalLock(g);
    ((DROPFILES *)p)->pFiles = 0x14;
    CopyMemory(p + 0x14, multi, (SIZE_T)len);
    GlobalUnlock(g);
    open_cb(); EmptyClipboard();
    CHECK(SetClipboardData(CF_HDROP, g) != NULL, "SetClipboardData(CF_HDROP)");
    CloseClipboard();
}

static void put_text(const char *s)
{
    HGLOBAL g = GlobalAlloc(0x2042, (SIZE_T)lstrlenA(s) + 1);
    lstrcpyA((char *)GlobalLock(g), s);
    GlobalUnlock(g);
    open_cb(); EmptyClipboard();
    CHECK(SetClipboardData(CF_TEXT, g) != NULL, "SetClipboardData(CF_TEXT)");
    CloseClipboard();
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    g_wnd = CreateWindowExA(0, "STATIC", "test_clip", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    WCHAR wdir[MAX_PATH], wfile1[MAX_PATH], wfile2[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, wdir, MAX_PATH);
    CreateDirectoryW(wdir, NULL);
    wsprintfW(wfile1, L"%s\\\xD83D\xDE00smile.txt", wdir);          /* 😀smile.txt */
    wsprintfW(wfile2, L"%s\\caf\x00E9 plain.txt", wdir);             /* café plain.txt */
    const WCHAR *files[2] = { wfile1, wfile2 };
    for (int i = 0; i < 2; i++) { HANDLE f = CreateFileW(files[i], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); CloseHandle(f); }
    HANDLE f = CreateFileA("plain.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); CloseHandle(f);

    /* A names as WinFD has them */
    char a1[MAX_PATH], a2[MAX_PATH], pat[MAX_PATH];
    WIN32_FIND_DATAA fd; HANDLE h;
    wsprintfA(pat, "%s\\*smile.txt", argv[1]); h = FindFirstFileA(pat, &fd); FindClose(h); wsprintfA(a1, "%s\\%s", argv[1], fd.cFileName);
    wsprintfA(pat, "%s\\caf*", argv[1]); h = FindFirstFileA(pat, &fd); FindClose(h); wsprintfA(a2, "%s\\%s", argv[1], fd.cFileName);

    /* 1. two escaped files -> Unicode HDROP */
    char multi[2 * MAX_PATH + 4]; int l1 = lstrlenA(a1) + 1, l2 = lstrlenA(a2) + 1;
    CopyMemory(multi, a1, l1); CopyMemory(multi + l1, a2, l2); multi[l1 + l2] = 0;
    put_files(multi, l1 + l2 + 1);
    open_cb();
    HDROP d = (HDROP)GetClipboardData(CF_HDROP);
    WCHAR got[MAX_PATH] = L"";
    UINT n = d ? DragQueryFileW(d, 0xFFFFFFFF, NULL, 0) : 0;
    CHECK(n == 2, "HDROP holds 2 files (%u)", n);
    if (d) DragQueryFileW(d, 0, got, MAX_PATH);
    CHECK(!lstrcmpW(got, wfile1), "file 1 is the real emoji path (%ls)", got);
    if (d) DragQueryFileW(d, 1, got, MAX_PATH);
    CHECK(!lstrcmpW(got, wfile2), "file 2 is the real café path");
    DROPFILES *df = d ? (DROPFILES *)GlobalLock(d) : NULL;
    CHECK(df && df->fWide, "DROPFILES is Unicode");
    if (df) GlobalUnlock(d);
    CloseClipboard();

    /* 2. plain CP932 name -> left as it is (ANSI) */
    char pl[MAX_PATH]; GetFullPathNameA("plain.txt", MAX_PATH, pl, NULL);
    int lp = lstrlenA(pl) + 1; char m2[MAX_PATH + 2]; CopyMemory(m2, pl, lp); m2[lp] = 0;
    put_files(m2, lp + 1);
    open_cb();
    d = (HDROP)GetClipboardData(CF_HDROP);
    df = d ? (DROPFILES *)GlobalLock(d) : NULL;
    CHECK(df && !df->fWide, "plain name: DROPFILES left as ANSI");
    if (df) GlobalUnlock(d);
    char ga[MAX_PATH] = ""; if (d) DragQueryFileA(d, 0, ga, MAX_PATH);
    CHECK(!lstrcmpiA(ga, pl), "plain name read back");
    CloseClipboard();

    /* 3. file names as text */
    char txt[2 * MAX_PATH + 4]; wsprintfA(txt, "%s\r\n%s", a1, a2);
    put_text(txt);
    open_cb();
    HANDLE u = GetClipboardData(CF_UNICODETEXT);
    WCHAR want[2 * MAX_PATH + 4]; wsprintfW(want, L"%s\r\n%s", wfile1, wfile2);
    const WCHAR *ut = u ? (const WCHAR *)GlobalLock(u) : NULL;
    CHECK(ut && !lstrcmpW(ut, want), "CF_UNICODETEXT has the real names");
    if (ut) GlobalUnlock(u);
    HANDLE t = GetClipboardData(CF_TEXT);
    const char *at = t ? (const char *)GlobalLock(t) : NULL;
    CHECK(at && !lstrcmpA(at, txt), "CF_TEXT unchanged for WinFD itself");
    if (at) GlobalUnlock(t);
    EmptyClipboard();
    CloseClipboard();

    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
