/*
 * codefix.c - fix two viewer crashes in WinFD's own code, in memory only (included from wfdu.c)
 *
 * Both are bugs of WinFD 1.05b Build 627 (unpatched and p5).  The exe file is
 * not changed.  The code is found by byte patterns; if anything differs from
 * what is expected, that fix is skipped and WinFD runs as it is.
 *
 *  1. Viewer search (p5 0x46C9E0).  It keeps a viewer line (plus the search
 *     text) in a 200-byte stack buffer, followed by a 200-byte buffer of
 *     character marks (0 = single byte, 1 = lead byte, 2 = trail byte), and the
 *     return address comes right after that.  With a viewer wider than 200
 *     columns the marks can run over the return address: WinFD crashed when the
 *     search reached such a line.  Fix: a larger stack frame, 0x700 bytes for
 *     each buffer (still under one page, so no stack probe is needed).
 *  2. Selecting text with the mouse (p5 0x46C1CD).  The address of the line is
 *     row * (columns + 7), but after the window is resized the buffer and the
 *     number of rows are still those of the old width until the next repaint,
 *     so the address can be past the end of the buffer (crash at p5 0x46C1ED).
 *     Fix: when the position is outside the buffer, return as WinFD does for a
 *     row past the last line.
 */
#define CF_BUF 0x700                        /* new size of each search buffer (was 200) */
#define CF_DT (CF_BUF - 200)                /* shift of the second buffer */
#define CF_DF (2 * CF_DT)                   /* growth of the frame */

static int *cf_width, *cf_size;             /* viewer columns; size of the line buffer */
static BYTE **cf_base; static HGLOBAL *cf_handle;
static void *cf_fail;

/* pattern: -1 = any byte.  Returns the only match, or NULL. */
static BYTE *cf_find(BYTE *p, SIZE_T n, const short *pat, int len, int many)
{
    BYTE *hit = NULL;
    for (SIZE_T i = 0; i + len <= n; i++) {
        int k = 0;
        while (k < len && (pat[k] < 0 || p[i + k] == pat[k])) k++;
        if (k < len) continue;
        if (many) return p + i;
        if (hit) return NULL;
        hit = p + i;
    }
    return hit;
}

static int __cdecl cf_sel_ok(int row, int col)
{
    LONGLONG end = (LONGLONG)row * (*cf_width + 7) + (col > 0 ? col : 0) + 2;
    return *cf_handle && *cf_base && row >= 0 && end <= *cf_size;
}

/* called in place of "mov edx, [columns]": ecx = row, ebx = column, eax must survive */
__attribute__((naked)) static void cf_sel_stub(void)
{
    __asm__ volatile(
        "pushl %%eax\n pushl %%ecx\n"
        "pushl %%ebx\n pushl %%ecx\n call %P0\n addl $8, %%esp\n"
        "testl %%eax, %%eax\n popl %%ecx\n popl %%eax\n"
        "jz 1f\n movl %1, %%edx\n movl (%%edx), %%edx\n ret\n"
        "1: addl $4, %%esp\n jmp *%2\n"
        :: "i"(cf_sel_ok), "m"(cf_width), "m"(cf_fail));
}

static int cf_search(BYTE *t, SIZE_T n)
{
    static const short pat[] = { 0x81,0xEC,0xA4,0x01,0,0, 0x53,0x55,0x56, 0x8B,0x35,-1,-1,-1,-1, 0x57,
                                 0x68,-1,-1,0,0, 0x6A,0x40, 0xFF,0xD6 };
    static const struct { WORD off; BYTE op[3]; BYTE n; WORD old, add; } s[] = {
        { 0x000, { 0x81, 0xEC }, 2, 0x1A4, CF_DF },          /* sub esp */
        { 0x026, { 0x8B, 0x84, 0x24 }, 3, 0x1B8, CF_DF },    /* arguments */
        { 0x143, { 0x8B, 0x94, 0x24 }, 3, 0x1B8, CF_DF },
        { 0x1E7, { 0x8B, 0x84, 0x24 }, 3, 0x1B8, CF_DF },
        { 0x207, { 0x8B, 0x84, 0x24 }, 3, 0x1BC, CF_DF },
        { 0x29B, { 0x81, 0xBC, 0x24 }, 3, 0x1BC, CF_DF },
        { 0x16E, { 0x8D, 0xB4, 0x24 }, 3, 0x0EC, CF_DT },    /* second buffer */
        { 0x175, { 0x8D, 0xAC, 0x24 }, 3, 0x0ED, CF_DT },
        { 0x1D7, { 0x80, 0xBC, 0x04 }, 3, 0x0EC, CF_DT },
        { 0x2FA, { 0x81, 0xC4 }, 2, 0x1A4, CF_DF },          /* add esp */
        { 0x388, { 0x81, 0xC4 }, 2, 0x1A4, CF_DF },
    };
    BYTE *f = cf_find(t, n, pat, sizeof pat / sizeof *pat, 0);
    DWORD old;
    if (!f || f + 0x390 > t + n || f[0x38E] != 0xC3) return 0;
    for (int i = 0; i < (int)(sizeof s / sizeof *s); i++)
        if (memcmp(f + s[i].off, s[i].op, s[i].n) || *(UNALIGNED DWORD *)(f + s[i].off + s[i].n) != s[i].old) return 0;
    if (!VirtualProtect(f, 0x390, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 0; i < (int)(sizeof s / sizeof *s); i++)
        *(UNALIGNED DWORD *)(f + s[i].off + s[i].n) = (DWORD)s[i].old + s[i].add;
    VirtualProtect(f, 0x390, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 0x390);
    return 1;
}

static int cf_select(BYTE *t, SIZE_T n)
{
    static const short sel[] = { 0x5F,0x5E,0xC6,0x05,-1,-1,-1,-1,0, 0x33,0xC0,0x5B,0x83,0xC4,0x10,0xC3 }; /* the exit, 0x30 before */
    static const short pat[] = { 0x8B,0x15,-1,-1,-1,-1, 0x8B,0x3D,-1,-1,-1,-1, 0x55, 0xBD,0xFE,0xFF,0xFF,0xFF,
                                 0x8D,0x72,0x07, 0x0F,0xAF,0xF1, 0x03,0xF7, 0x33,0xFF, 0x85,0xDB, 0x7E,-1, 0x8A,0x06,0x50 };
    /* where the loader grows the buffer: gives the variables of its size and handle */
    static const short grow[] = { 0xA1,-1,-1,-1,-1, 0x8B,0x0D,-1,-1,-1,-1, 0x05,0,0,0x10,0, 0x6A,0x52, 0x50, 0x51, 0xA3,-1,-1,-1,-1 };
    BYTE *p = cf_find(t, n, pat, sizeof pat / sizeof *pat, 0);
    BYTE *g = cf_find(t, n, grow, sizeof grow / sizeof *grow, 1);
    DWORD old;
    if (!p || !g || p - t < 0x30 || memcmp(g + 1, g + 21, 4)) return 0;
    if (cf_find(p - 0x30, sizeof sel / sizeof *sel, sel, sizeof sel / sizeof *sel, 0) != p - 0x30) return 0;
    cf_width = *(int *UNALIGNED *)(p + 2);
    cf_base = *(BYTE **UNALIGNED *)(p + 8);
    cf_size = *(int *UNALIGNED *)(g + 1);
    cf_handle = *(HGLOBAL *UNALIGNED *)(g + 7);
    cf_fail = p - 0x30;
    if (!VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old)) return 0;
    p[0] = 0xE8; *(UNALIGNED DWORD *)(p + 1) = (DWORD)((BYTE *)cf_sel_stub - (p + 5)); p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 6);
    return 1;
}

/* returns bit 0 = search fixed, bit 1 = selection fixed */
static int codefix(HMODULE exe)
{
    BYTE *b = (BYTE *)exe;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    if (memcmp(s->Name, ".text", 6)) return 0;
    BYTE *t = b + s->VirtualAddress; SIZE_T n = s->Misc.VirtualSize;
    int r = cf_search(t, n);
    return r | cf_select(t, n) << 1;
}
