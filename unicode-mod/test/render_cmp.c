/* draws escaped CP932 strings with ANSI GDI calls (like WinFD) and saves a BMP.
   Run once without and once with the proxy version.dll, then compare. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int esc(unsigned cp, char *o)
{
    unsigned hi = cp / 1250, lo = cp % 1250;
    o[0] = (char)(0xF0 + hi / 125); o[1] = (char)(0x80 + hi % 125);
    o[2] = (char)(0xF0 + lo / 125); o[3] = (char)(0x80 + lo % 125);
    return 4;
}

/* build: parts are ASCII/CP932 literal pieces and code points to escape */
static int build(char *o, const char *pre, unsigned cp1, const char *mid, unsigned cp2, const char *post)
{
    int n = 0;
    n += sprintf(o + n, "%s", pre);
    if (cp1) n += esc(cp1, o + n);
    n += sprintf(o + n, "%s", mid);
    if (cp2) n += esc(cp2, o + n);
    n += sprintf(o + n, "%s", post);
    return n;
}

int main(int argc, char **argv)
{
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }
    int W = 760, H = 380;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 24, BI_RGB } };
    void *bits;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bmp);
    RECT all = { 0, 0, W, H };
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    LOGFONTA lf = { 0 };
    lf.lfHeight = -16; lf.lfCharSet = SHIFTJIS_CHARSET; lf.lfPitchAndFamily = FIXED_PITCH;
    lstrcpyA(lf.lfFaceName, "\x82\x6c\x82\x72 \x83\x53\x83\x56\x83\x62\x83\x4e");   /* ＭＳ ゴシック in CP932 */
    SelectObject(dc, CreateFontIndirectA(&lf));
    SetBkColor(dc, RGB(255, 255, 220));
    char s[256];
    int n, y = 4;

    /* 1 TextOutA: emoji + ascii */
    n = build(s, "TextOut  ", 0x1F600, "smile.txt", 0, "      1,234 |");
    TextOutA(dc, 4, y, s, n); y += 24;

    /* 2 ExtTextOutA no dx, opaque+clipped, with Japanese around */
    n = build(s, "ExtNoDx  \x95\x5C\x8E\xA6", 0xE9, "caf", 0xD55C, "\x8A\xBF\x8E\x9A.txt |");
    RECT rc = { 4, y, 700, y + 20 };
    ExtTextOutA(dc, 4, y, ETO_OPAQUE | ETO_CLIPPED, &rc, s, (UINT)n, NULL); y += 24;

    /* 3 ExtTextOutA with per-byte dx (8 px per byte = fixed cells) */
    n = build(s, "ExtDx    ", 0x301C, "wave", 0x1F389, "party.txt |");
    INT dx[256];
    for (int i = 0; i < n; i++) dx[i] = 8;
    ExtTextOutA(dc, 4, y, 0, NULL, s, (UINT)n, dx); y += 24;

    /* 4 clipped short rect cutting through an emoji */
    n = build(s, "Clip     ", 0x1F4C1, "folder", 0x1F600, "zzzz |");
    RECT rc2 = { 4, y, 4 + 8 * 17, y + 20 };
    ExtTextOutA(dc, 4, y, ETO_CLIPPED, &rc2, s, (UINT)n, NULL); y += 24;

    /* 5 DrawTextA single line, left */
    n = build(s, "DrawText ", 0x1F600, "smile ", 0xE9, " end |");
    RECT r3 = { 4, y, 700, y + 20 };
    DrawTextA(dc, s, n, &r3, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX); y += 24;

    /* 6 DrawTextA end ellipsis in a narrow rect */
    n = build(s, "Ellipsis ", 0x1F600, "averyveryverylongname", 0x1F389, ".txt");
    RECT r4 = { 4, y, 4 + 8 * 24, y + 20 };
    DrawTextA(dc, s, n, &r4, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); y += 24;

    /* 7 plain text (no escape) must be identical in both runs */
    TextOutA(dc, 4, y, "Plain    \x95\x81\x92\xCA\x82\xCC\x96\xBC\x91\x4F.txt 12,345 |", 32); y += 24;

    /* 8 NFD dakuten (U+3099) with column padding, dx: the gap moves into the padding */
    n = build(s, "NFD      \x82\xC4", 0x3099, "\x82\xB7\x82\xA9", 0x3099, ".txt                444 |");
    for (int i = 0; i < n; i++) dx[i] = 8;
    ExtTextOutA(dc, 4, y, ETO_OPAQUE, NULL, s, (UINT)n, dx); y += 24;

    /* 9 NFD Latin acute (U+0301), no dx, padding */
    n = build(s, "NFDlatin cafe", 0x301, "", 0, ".txt              444 |");
    ExtTextOutA(dc, 4, y, 0, NULL, s, (UINT)n, NULL); y += 24;

    /* 11 simplified Chinese (U+7B80) and emoji with padding: natural width, gap moves into the padding */
    n = build(s, "Hanzi    ", 0x7B80, "\x91\xCC", 0x1F600, ".txt          444 |");
    for (int i = 0; i < n; i++) dx[i] = 8;
    ExtTextOutA(dc, 4, y, ETO_OPAQUE, NULL, s, (UINT)n, dx); y += 24;

    /* 10 NFD dakuten with no padding run: the gap moves to the end of the string (v15) */
    n = build(s, "NoPad    \x82\xC4", 0x3099, "x.txt 444 |", 0, "");
    for (int i = 0; i < n; i++) dx[i] = 8;
    ExtTextOutA(dc, 4, y, 0, NULL, s, (UINT)n, dx); y += 24;

    /* 12 a name drawn alone (like WinFD's archive dialog), e-acute and emoji:
       packed, the blank goes to the end; the '|' drawn after it stays in its column */
    n = build(s, "Alone    caf", 0xE9, ".txt ", 0x1F381, "x.txt");
    for (int i = 0; i < n; i++) dx[i] = 8;
    RECT r5 = { 4, y, 4 + 8 * n, y + 20 };
    ExtTextOutA(dc, 4, y, ETO_OPAQUE | ETO_CLIPPED, &r5, s, (UINT)n, dx);
    TextOutA(dc, 4 + 8 * n, y, "|", 1); y += 24;

    /* grid: 8px cells */
    for (int c = 0; c <= 90; c++) { MoveToEx(dc, 4 + c * 8, y, NULL); LineTo(dc, 4 + c * 8, y + (c % 10 ? 4 : 8)); }

    /* save */
    int stride = ((W * 3 + 3) & ~3);
    BITMAPINFOHEADER bh = { sizeof bh, W, -H, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof bh + stride * H), 0, 0, sizeof fh + sizeof bh };
    FILE *f = fopen(argc > 1 ? argv[1] : "cmp.bmp", "wb");
    fwrite(&fh, sizeof fh, 1, f); fwrite(&bh, sizeof bh, 1, f);
    for (int row = 0; row < H; row++) fwrite((BYTE *)bits + (size_t)row * stride, stride, 1, f);
    fclose(f);
    printf("saved\n");
    return 0;
}
