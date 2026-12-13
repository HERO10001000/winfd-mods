/* render sample names with several methods into a BMP to compare glyph fallback */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <usp10.h>
#include <stdio.h>

static const WCHAR *samples[] = {
    L"\xD83D\xDE00smile.txt  caf\x00E9  \x301Cwave  \xD55C\xAD6D\xC5B4  \x666E\x901A  \xD83C\xDF89\xD83D\xDCC1|",
};

static void save_bmp(HDC dc, HBITMAP bmp, int w, int h, const char *path)
{
    BITMAPINFOHEADER bi = { sizeof bi, w, -h, 1, 24, BI_RGB };
    int stride = ((w * 3 + 3) & ~3);
    BYTE *px = (BYTE *)malloc((size_t)stride * h);
    GetDIBits(dc, bmp, 0, h, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(sizeof fh + sizeof bi + stride * h), 0, 0, sizeof fh + sizeof bi };
    FILE *f = fopen(path, "wb");
    fwrite(&fh, sizeof fh, 1, f); bi.biHeight = -h; fwrite(&bi, sizeof bi, 1, f); fwrite(px, (size_t)stride * h, 1, f);
    fclose(f); free(px);
}

int main(int argc, char **argv)
{
    int W = 900, H = 260;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 24, BI_RGB } };
    void *bits;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bmp);
    RECT all = { 0, 0, W, H };
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    LOGFONTW lf = { 0 };
    lf.lfHeight = -20; lf.lfCharSet = SHIFTJIS_CHARSET; lf.lfPitchAndFamily = FIXED_PITCH;
    lstrcpyW(lf.lfFaceName, L"\xFF2D\xFF33 \x30B4\x30B7\x30C3\x30AF");   /* ＭＳ ゴシック */
    HFONT f = CreateFontIndirectW(&lf);
    SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    const WCHAR *s = samples[0];
    int n = lstrlenW(s), y = 5;

    /* 1: what WinFD shows today: escaped CP932 bytes via ExtTextOutA */
    char a[256];
    int na = WideCharToMultiByte(932, 0, L"(gaiji) ", -1, a, 256, NULL, NULL) - 1;
    TextOutA(dc, 5, y, "A/escape:", 9);
    { const unsigned char esc[] = { 0xF0, 0xE6, 0xF8, 0x8C }; char b[64]; memcpy(b, esc, 4); memcpy(b + 4, "smile.txt", 9); ExtTextOutA(dc, 140, y, 0, NULL, b, 13, NULL); }
    (void)na; y += 40;

    /* 2: plain ExtTextOutW (GDI font linking only) */
    TextOutA(dc, 5, y, "ExtTextOutW:", 12);
    ExtTextOutW(dc, 140, y, 0, NULL, s, (UINT)n, NULL); y += 40;

    /* 3: Uniscribe with fallback */
    TextOutA(dc, 5, y, "Uniscribe:", 10);
    SCRIPT_STRING_ANALYSIS ssa;
    HRESULT hr = ScriptStringAnalyse(dc, s, n, n * 3 / 2 + 16, -1, SSA_GLYPHS | SSA_FALLBACK | SSA_LINK, 0, NULL, NULL, NULL, NULL, NULL, &ssa);
    if (SUCCEEDED(hr)) { ScriptStringOut(ssa, 140, y, 0, NULL, 0, 0, FALSE); ScriptStringFree(&ssa); }
    y += 40;

    /* 4: manual fallback: missing glyphs drawn with Segoe UI Emoji / Malgun Gothic etc. */
    TextOutA(dc, 5, y, "manual fb:", 10);
    {
        LOGFONTW fl = lf; fl.lfCharSet = DEFAULT_CHARSET; fl.lfPitchAndFamily = 0;
        lstrcpyW(fl.lfFaceName, L"Segoe UI Emoji");
        HFONT fe = CreateFontIndirectW(&fl);
        lstrcpyW(fl.lfFaceName, L"Segoe UI Symbol");
        HFONT fs = CreateFontIndirectW(&fl);
        lstrcpyW(fl.lfFaceName, L"Malgun Gothic");
        HFONT fk = CreateFontIndirectW(&fl);
        int x = 140;
        for (int i = 0; i < n;) {
            int len = (s[i] >= 0xD800 && s[i] <= 0xDBFF) ? 2 : 1;
            WORD gi[2] = { 0, 0 };
            SelectObject(dc, f);
            DWORD r = GetGlyphIndicesW(dc, s + i, len, gi, GGI_MARK_NONEXISTING_GLYPHS);
            HFONT use = f;
            if (r == GDI_ERROR || gi[0] == 0xFFFF || len == 2) {
                HFONT cands[3] = { fe, fs, fk };
                for (int c = 0; c < 3; c++) {
                    SelectObject(dc, cands[c]);
                    WORD g2[2] = { 0, 0 };
                    if (len == 2) { /* GetGlyphIndices can't do surrogates: use Uniscribe test via SCRIPT_CACHE skipped; assume emoji font */ use = fe; break; }
                    if (GetGlyphIndicesW(dc, s + i, 1, g2, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && g2[0] != 0xFFFF) { use = cands[c]; break; }
                }
            }
            SelectObject(dc, use);
            SIZE sz; GetTextExtentPoint32W(dc, s + i, len, &sz);
            ExtTextOutW(dc, x, y, 0, NULL, s + i, (UINT)len, NULL);
            x += sz.cx;
            i += len;
        }
        SelectObject(dc, f);
    }
    y += 40;

    /* 5: cell layout check: the 4 escape bytes = 2 full-width cells; draw grid of cells */
    TextOutA(dc, 5, y, "cells:", 6);
    {
        SIZE one; GetTextExtentPoint32A(dc, "M", 1, &one);
        for (int c = 0; c <= 30; c++) { MoveToEx(dc, 140 + c * one.cx, y, NULL); LineTo(dc, 140 + c * one.cx, y + 4); }
        const unsigned char esc[] = { 0xF0, 0xE6, 0xF8, 0x8C, 'X' };
        SIZE e; GetTextExtentPoint32A(dc, (const char *)esc, 4, &e);
        char msg[128]; sprintf(msg, "cell=%ld px, escape(4 bytes)=%ld px", one.cx, e.cx);
        TextOutA(dc, 140, y + 8, msg, lstrlenA(msg));
    }
    save_bmp(dc, bmp, W, H, argc > 1 ? argv[1] : "render.bmp");
    printf("saved\n");
    return 0;
}
