/* wfdu archiver test: load UNGCA32.DLL (renamed 7-zip32) like WinFD and use an emoji path */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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
typedef int(WINAPI *CMD)(HWND, LPCSTR, LPSTR, DWORD);

static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void hexs(const char *s, char *o)
{
    for (; *s; s++) { unsigned char c = (unsigned char)*s; if (c >= 0x20 && c < 0x7F) *o++ = (char)c; else o += sprintf(o, "<%02X>", c); }
    *o = 0;
}

int main(int argc, char **argv)
{
    /* argv[1] = dll path (ASCII), argv[2] = work dir (ASCII) containing the escaped-name archive */
    if (argc < 3) return 2;
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    HMODULE h = LoadLibraryA(argv[1]);
    CHECK(h != NULL, "LoadLibraryA");
    if (!h) return 1;
    OPEN op = (OPEN)GetProcAddress(h, "UnGCAOpenArchive");
    CLOSE cl = (CLOSE)GetProcAddress(h, "UnGCACloseArchive");
    FIRST ff = (FIRST)GetProcAddress(h, "UnGCAFindFirst");
    NEXT fn = (NEXT)GetProcAddress(h, "UnGCAFindNext");
    CMD cmd = (CMD)GetProcAddress(h, "UnGCA");

    /* find the archive by listing the work dir with the (hooked) A API */
    char pat[MAX_PATH], arc[MAX_PATH] = "";
    wsprintfA(pat, "%s\\*.7z", argv[2]);
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA(pat, &fd);
    CHECK(f != INVALID_HANDLE_VALUE, "find archive");
    if (f == INVALID_HANDLE_VALUE) return 1;
    FindClose(f);
    wsprintfA(arc, "%s\\%s", argv[2], fd.cFileName);
    char hx[2048]; hexs(arc, hx); printf("archive: %s\n", hx);

    HANDLE ha = op(NULL, arc, 0);
    CHECK(ha != NULL, "OpenArchive");
    INDIVIDUALINFO ii;
    char target[600] = "";
    int n = 0;
    if (ha) {
        int r = ff(ha, "*", &ii);
        while (r == 0) {
            hexs(ii.szFileName, hx);
            printf("  entry: %s (%lu bytes)\n", hx, ii.dwOriginalSize);
            n++;
            if ((unsigned char)ii.szFileName[0] >= 0xF0 && (unsigned char)ii.szFileName[0] <= 0xF9 && !target[0]) lstrcpyA(target, ii.szFileName);
            r = fn(ha, &ii);
        }
        cl(ha);
    }
    CHECK(n == 3, "entry count %d", n);
    CHECK(target[0] != 0, "escaped entry name found");

    char out[MAX_PATH]; wsprintfA(out, "%s\\out", argv[2]);
    CreateDirectoryA(out, NULL);
    char line[2048], msg[4096];
    wsprintfA(line, "x -aoa \"%s\" \"%s\\\" \"%s\"", arc, out, target);
    int ret = cmd(NULL, line, msg, sizeof msg);
    CHECK(ret == 0, "extract ret=%d", ret);
    char ext[MAX_PATH]; wsprintfA(ext, "%s\\%s", out, target);
    for (char *p = ext; *p; p++) if (*p == '/') *p = '\\';
    CHECK(GetFileAttributesA(ext) != INVALID_FILE_ATTRIBUTES, "extracted file exists (A path)");
    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
