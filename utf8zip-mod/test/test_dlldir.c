/* does loading/using 7-zip32.dll break LoadLibrary of DLLs that sit next to the exe?
   test_dlldir <work zip>  (exe folder: 7-zip32.dll, probe.dll) */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
typedef int(WINAPI *CMD)(HWND, LPCSTR, LPSTR, DWORD);
static void probe(const char *when)
{
    HMODULE p = LoadLibraryA("probe.dll");
    printf("%-28s probe.dll by bare name: %s (err %lu)\n", when, p ? "OK" : "FAILED", p ? 0 : GetLastError());
    if (p) FreeLibrary(p);
}
int main(int argc, char **argv)
{
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    probe("start");
    HMODULE h = LoadLibraryA("7-zip32.dll");
    printf("7-zip32 load: %p\n", h);
    probe("after LoadLibrary");
    CMD c = (CMD)GetProcAddress(h, "SevenZip");
    char line[600], out[8192];
    wsprintfA(line, "l \"%s\"", argv[1]);
    printf("SevenZip l -> %d\n", c(NULL, line, out, sizeof out));
    probe("after SevenZip()");
    return 0;
}
