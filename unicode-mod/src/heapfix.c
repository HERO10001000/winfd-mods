/*
 * heapfix.c - enlarge two heap buffers that WinFD makes too small (included from wfdu.c)
 *
 * WinFD 1.05b Build 627 (unpatched and p5) has two heap overflows.  Both
 * overwrite the heap's own bookkeeping, and the heap code can later spin
 * forever; in practice WinFD hung when searching in the viewer.
 *
 *  1. ExtCommand titles: LocalAlloc(LPTR, 0x1A00) at p5 0x447F1D.
 *     WinFD keeps 104 titles (comtitle000-103) of 0x65 bytes each = 0x2908
 *     bytes, so entries 66-103 land past the end.  WinFD writes them while
 *     reading the ExtCommand settings at startup (an empty string for each
 *     unset entry, so a zero byte every 0x65 bytes).
 *  2. Viewer search: LocalAlloc(LPTR, 0x320) at p5 0x46C9F0.
 *     The search keeps one 4-byte pointer per character of a viewer line
 *     (plus the search text), but 0x320 bytes hold only 200.  A viewer line is
 *     window width / character width, so a wide viewer window (about 200
 *     characters or more) overflows it.  The other table in the same function
 *     is sized from the line width.
 *
 * Each size occurs only once with LPTR in WinFD.exe (b627 and p5), so the
 * calls are matched by size, from WinFD.exe only.  Larger blocks change
 * nothing else.  Not fixed: the same search copies the line into a 384-byte
 * stack buffer, so a viewer line of about 380 characters or more would still
 * overflow the stack.
 */
static int caller_is_main(void *ra);

static HLOCAL WINAPI H_LocalAlloc(UINT fl, SIZE_T n)
{
    if (fl == LPTR && (n == 0x1A00 || n == 0x320) && caller_is_main(__builtin_return_address(0))) {
        SIZE_T m = n == 0x1A00 ? 0x2A00 : 0x1000;
        static LONG logged[2];
        if (!InterlockedExchange(&logged[n == 0x320], 1)) logf("heapfix: LocalAlloc %lx -> %lx", (DWORD)n, (DWORD)m);
        n = m;
    }
    return LocalAlloc(fl, n);
}
