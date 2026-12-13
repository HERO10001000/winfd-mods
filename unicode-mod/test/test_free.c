/* reproduces WinFD's unload loop (0x44E31D in 627 p5):
     do { if (!FreeLibrary(h)) break; h = GetModuleHandleA(path); } while (h);
   while another module (MSVFW32.dll) keeps WINMM.dll loaded. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }   /* use version.dll */
    HMODULE dep = LoadLibraryA("msvfw32.dll");                  /* imports WINMM */
    HMODULE h = LoadLibraryA("winmm.dll");
    char path[MAX_PATH];
    GetModuleFileNameA(h, path, MAX_PATH);
    printf("msvfw32=%p winmm=%p (%s)\n", (void *)dep, (void *)h, path);
    int n = 0, lastResult = 1;
    while (h && n < 10000) {
        n++;
        if (!FreeLibrary(h)) { lastResult = 0; break; }
        h = GetModuleHandleA(path);
    }
    int stillLoaded = GetModuleHandleA("winmm.dll") != NULL;
    printf("loop iterations=%d  stopped_by_FALSE=%d  winmm_still_loaded=%d\n", n, !lastResult, stillLoaded);
    /* the dependent DLL must still work: call into it */
    typedef DWORD(WINAPI * VFW)(void);
    VFW v = (VFW)GetProcAddress(dep, "VideoForWindowsVersion");
    printf("msvfw32 VideoForWindowsVersion=0x%lX\n", v ? v() : 0);
    int ok = (n < 10000) && stillLoaded;
    printf("RESULT: %s\n", ok ? "PASS (loop terminated)" : "FAIL (infinite loop: hit 10000 cap)");
    return ok ? 0 : 1;
}
