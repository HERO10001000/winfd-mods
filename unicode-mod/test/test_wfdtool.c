/* Call WfdTool.dll like WinFD does with an emoji file name and check what reaches the shell.
   test_wfdtool <work dir (ASCII)>   (exe folder: version.dll, WfdTool.dll, WfdTlex.dll)
   - CreateShortCut(target, lnk, desc, dir) -> the .lnk must point to the real file
   - ClipBoardCopy(hwnd, "path\0\0", cut) is only reported: outside WinFD it puts nothing on the
     clipboard even for ASCII names, so it can only be checked inside WinFD. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>

typedef BOOL(WINAPI *CLIPCOPY)(HWND, LPCSTR, BOOL);
typedef BOOL(WINAPI *MKLINK)(LPCSTR, LPCSTR, LPCSTR, LPCSTR);

static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    OleInitialize(NULL);
    WCHAR wdir[MAX_PATH], wfile[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, wdir, MAX_PATH);
    CreateDirectoryW(wdir, NULL);
    wsprintfW(wfile, L"%s\\\xD83D\xDE00smile.txt", wdir);                 /* 😀smile.txt */
    HANDLE f = CreateFileW(wfile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w; WriteFile(f, "hi", 2, &w, NULL); CloseHandle(f);

    /* the A name WinFD would have (escape encoded by version.dll) */
    char pat[MAX_PATH], afile[MAX_PATH];
    wsprintfA(pat, "%s\\*smile.txt", argv[1]);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    CHECK(h != INVALID_HANDLE_VALUE, "find emoji file via A API");
    if (h == INVALID_HANDLE_VALUE) return 1;
    FindClose(h);
    wsprintfA(afile, "%s\\%s", argv[1], fd.cFileName);

    HMODULE t = LoadLibraryA("WfdTool.dll");
    CHECK(t != NULL, "load WfdTool.dll (err %lu)", GetLastError());
    if (!t) return 1;
    CLIPCOPY cc = (CLIPCOPY)GetProcAddress(t, "ClipBoardCopy");
    MKLINK ml = (MKLINK)GetProcAddress(t, "CreateShortCut");

    /* 1. clipboard copy */
    char list[MAX_PATH + 2]; memset(list, 0, sizeof list); lstrcpyA(list, afile);
    BOOL r = cc(NULL, list, FALSE);
    printf("ClipBoardCopy -> %d\n", r);
    IDataObject *dobj = NULL;
    int clipOk = 0;
    if (SUCCEEDED(OleGetClipboard(&dobj))) {
        FORMATETC fe = { CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM sm;
        if (SUCCEEDED(IDataObject_GetData(dobj, &fe, &sm))) {
            WCHAR got[MAX_PATH] = L"";
            DragQueryFileW((HDROP)sm.hGlobal, 0, got, MAX_PATH);
            clipOk = !lstrcmpiW(got, wfile);
            if (!clipOk) printf("  clipboard has: %ls\n", got);
            ReleaseStgMedium(&sm);
        }
        IDataObject_Release(dobj);
    }
    printf("clipboard (info only): %s\n", clipOk ? "real emoji path" : "no usable CF_HDROP (expected outside WinFD)");
    OleSetClipboard(NULL);
    OleFlushClipboard();
    if (OpenClipboard(NULL)) { EmptyClipboard(); CloseClipboard(); }

    /* 2. shortcut */
    char lnk[MAX_PATH]; wsprintfA(lnk, "%s\\%s.lnk", argv[1], fd.cFileName);
    r = ml(afile, lnk, fd.cFileName, argv[1]);
    printf("CreateShortCut -> %d\n", r);
    WCHAR wlnk[MAX_PATH]; wsprintfW(wlnk, L"%s\\\xD83D\xDE00smile.txt.lnk", wdir);
    CHECK(GetFileAttributesW(wlnk) != INVALID_FILE_ATTRIBUTES, ".lnk file created with the real name");
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL;
    WCHAR target[MAX_PATH] = L"", desc[MAX_PATH] = L"", wd[MAX_PATH] = L"";
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) {
        if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
            if (SUCCEEDED(IPersistFile_Load(pf, wlnk, STGM_READ))) {
                IShellLinkW_GetPath(sl, target, MAX_PATH, NULL, SLGP_RAWPATH);
                IShellLinkW_GetDescription(sl, desc, MAX_PATH);
                IShellLinkW_GetWorkingDirectory(sl, wd, MAX_PATH);
            }
            IPersistFile_Release(pf);
        }
        IShellLinkW_Release(sl);
    }
    CHECK(!lstrcmpiW(target, wfile), "shortcut target is the real emoji path (got %ls)", target);
    CHECK(!lstrcmpW(desc, L"\xD83D\xDE00smile.txt"), "shortcut description is the real name");
    CHECK(!lstrcmpiW(wd, wdir), "shortcut working dir");
    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
