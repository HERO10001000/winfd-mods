/* test_codefix <WinFD.exe> [nofix] - calls WinFD's own viewer code directly.
   WinFD.exe is mapped as an image (it is not started) and only the imports these
   two functions use are filled in.  Addresses are those of b627 / p5.
   With "nofix" the fix is not applied and the test must crash.
   Link with an image base other than 0x400000. */
#include <windows.h>
#include <stdio.h>
#include "../src/codefix.c"

#define V(a) (*(DWORD *)(a))
static int cx, cy;
static BOOL WINAPI f_cursor(POINT *p) { p->x = cx; p->y = cy; return TRUE; }
static BOOL WINAPI f_s2c(HWND h, POINT *p) { (void)h; (void)p; return TRUE; }
static BOOL WINAPI f_inv(HWND h, const RECT *r, BOOL e) { (void)h; (void)r; (void)e; return TRUE; }
static BOOL WINAPI f_upd(HWND h) { (void)h; return TRUE; }
static BOOL WINAPI f_beep(UINT u) { (void)u; return TRUE; }
static BOOL WINAPI f_lead(BYTE c) { return (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC); }
static HLOCAL WINAPI f_alloc(UINT f, SIZE_T n) { return LocalAlloc(f, n == 0x320 ? 0x2000 : n); }  /* as heapfix.c does */

static int ok, ng;
static void chk(const char *n, int c) { printf("%s %s\n", c ? "PASS" : "FAIL", n); if (c) ok++; else ng++; }

static BYTE *lay(int w, int rows)
{
    HGLOBAL h = GlobalAlloc(GHND, (w + 7) * (rows + 1));
    BYTE *b = GlobalLock(h);
    V(0x4a2fd0) = (DWORD)h; V(0x4a83c4) = (w + 7) * (rows + 1);
    V(0x4a4138) = (DWORD)b; V(0x4a839c) = w; V(0x4a414c) = rows; V(0x4a8280) = 1;
    V(0x4a8444) = 0; V(0x4a41c0) = 0; V(0x4a41c8) = 0;
    return b;
}
static void search(const char *s)   /* checks that the callee-saved registers survive too */
{
    V(0x4a81d8) = lstrlenA(s);
    int a = 0x11111111, d = 0x22222222;
    __asm__ volatile("pushl $0x2a29\n pushl %2\n call *%3\n addl $8, %%esp\n"
        : "+S"(a), "+D"(d) : "b"(s), "a"(0x46c9e0) : "ecx", "edx", "memory", "cc");
    chk("registers kept", a == 0x11111111 && d == 0x22222222);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    HMODULE m = LoadLibraryExA(argv[1], NULL, DONT_RESOLVE_DLL_REFERENCES);
    if (m != (HMODULE)0x400000 && argc < 4) {      /* address taken by chance (ASLR): start again */
        for (int i = 0; i < 20; i++) {
            char c[1200]; DWORD x = 1; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
            wsprintfA(c, "\"%s\" \"%s\" %s again", argv[0], argv[1], argc > 2 ? argv[2] : "fix");
            if (!CreateProcessA(NULL, c, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) break;
            WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &x);
            if (x != 99) return x;
        }
    }
    if (m != (HMODULE)0x400000) { if (argc > 3) return 99; printf("FAIL cannot map WinFD.exe at 0x400000 (%p, %lu)\n", m, GetLastError()); return 1; }
    DWORD o; VirtualProtect((void *)0x483000, 0x4000, PAGE_READWRITE, &o);
    V(0x483354) = (DWORD)f_alloc; V(0x483358) = (DWORD)LocalFree; V(0x4832d8) = (DWORD)f_lead;
    V(0x4835cc) = (DWORD)f_beep; V(0x4835c4) = (DWORD)f_inv; V(0x4835c8) = (DWORD)f_upd;
    V(0x483540) = (DWORD)f_cursor; V(0x48347c) = (DWORD)f_s2c;
    const char *mode = argc > 2 ? argv[2] : "";
    if (lstrcmpA(mode, "nofix-search") && lstrcmpA(mode, "nofix-select")) {
        chk("codefix finds both places", codefix(m) == 3);
        chk("codefix does nothing the second time", (codefix(m) & 3) == 0);
    }

    if (lstrcmpA(mode, "nofix-select")) {
        static const int ws[] = { 80, 199, 200, 201, 236, 400, 900 };
        for (int i = 0; i < 7; i++) for (int lead = 0; lead < 2; lead++) {
            int w = ws[i]; BYTE *b = lay(w, 10);
            for (int r = 0; r < 10; r++) {          /* full-width text, shifted by one column or not */
                BYTE *l = b + r * (w + 7); int c = 0;
                if (lead) l[c++] = 'x';
                for (; c + 1 < w; c += 2) { l[c] = 0x82; l[c + 1] = 0xA0; }
                if (c < w) l[c] = ' ';
            }
            BYTE *hit = b + 7 * (w + 7) + w - 9; memcpy(hit - ((hit - (b + 7 * (w + 7)) - lead) & 1), "wfdtool ", 8);
            hit -= (hit - (b + 7 * (w + 7)) - lead) & 1;
            printf("-- width %d, shift %d\n", w, lead);
            search("wfdtool");
            chk("found near the end of a line", V(0x4a41c0) == (DWORD)hit && V(0x4a41c8) == (DWORD)hit + 7);
            V(0x4a8444) = 0;
            search("nothere");
            chk("not found", V(0x4a41c0) == 0);
        }
    }
    if (lstrcmpA(mode, "nofix-search")) {
        int (__cdecl *sel)(HWND, int *, int *) = (void *)0x46bfd0;
        int x0 = -1, y0 = -1;
        BYTE *b = lay(100, 5000);
        V(0x4a847c) = 0; V(0x4a4148) = 0; V(0x4a427c) = 8; V(0x4a43ac) = 16; V(0x4a3574) = 40;
        cx = 10 * 8; cy = (2 + 5) * 16;
        chk("selection inside the buffer", sel(NULL, &x0, &y0) == 1 && x0 == 10 && y0 == 5 && V(0x4a41c0) == (DWORD)b + 5 * 107 + 10);
        V(0x4a8444) = 4990; x0 = y0 = -1; V(0x4a41c0) = V(0x4a41c8) = 0;
        chk("last lines", sel(NULL, &x0, &y0) == 1 && V(0x4a41c0) == (DWORD)b + 4995 * 107 + 10);
        V(0x4a839c) = 236;                          /* widened, not laid out again yet */
        x0 = y0 = -1; V(0x4a41c0) = V(0x4a41c8) = 0;
        chk("resized: position past the buffer is ignored", sel(NULL, &x0, &y0) == 0 && V(0x4a41c0) == 0 && x0 == -1 && *(BYTE *)0x4a2a20 == 0);
    }
    printf("RESULT %d passed, %d failed\n", ok, ng);
    return ng != 0;
}
