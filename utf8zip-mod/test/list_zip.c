/* list entries of an archive via a WinFD-style archiver DLL: list_zip <dll> <prefix> <archive> */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
typedef struct {
    DWORD dwOriginalSize, dwCompressedSize, dwCRC;
    UINT uFlag, uOSType;
    WORD wRatio, wDate, wTime;
    char szFileName[513], dummy1[3], szAttribute[8], szMode[8];
} INDIVIDUALINFO;
typedef HANDLE(WINAPI *OPEN)(HWND, LPCSTR, DWORD);
typedef int(WINAPI *CLOSE)(HANDLE);
typedef int(WINAPI *FIRST)(HANDLE, LPCSTR, INDIVIDUALINFO *);
typedef int(WINAPI *NEXT)(HANDLE, INDIVIDUALINFO *);
int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    HMODULE h = LoadLibraryA(argv[1]);
    if (!h) { printf("load failed %lu\n", GetLastError()); return 1; }
    char n[64];
    wsprintfA(n, "%sOpenArchive", argv[2]); OPEN op = (OPEN)GetProcAddress(h, n);
    wsprintfA(n, "%sCloseArchive", argv[2]); CLOSE cl = (CLOSE)GetProcAddress(h, n);
    wsprintfA(n, "%sFindFirst", argv[2]); FIRST ff = (FIRST)GetProcAddress(h, n);
    wsprintfA(n, "%sFindNext", argv[2]); NEXT fn = (NEXT)GetProcAddress(h, n);
    if (!op || !ff) { printf("no exports\n"); return 1; }
    int argcw; LPWSTR *aw = CommandLineToArgvW(GetCommandLineW(), &argcw);
    char arc[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, aw[3], -1, arc, MAX_PATH, NULL, NULL);
    HANDLE ha = op(NULL, arc, 0);
    if (!ha) { printf("open failed\n"); return 1; }
    INDIVIDUALINFO ii;
    int r = ff(ha, "*", &ii);
    while (r == 0) {
        printf("  ");
        for (unsigned char *p = (unsigned char *)ii.szFileName; *p; p++) printf("%02X", *p);
        printf("  [%s]\n", ii.szMode);
        r = fn(ha, &ii);
    }
    cl(ha);
    return 0;
}
