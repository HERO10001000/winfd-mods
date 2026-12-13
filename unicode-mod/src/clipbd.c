/*
 * clipbd.c - clipboard data with escaped names (included from wfdu.c)
 *
 * WinFD.exe puts files on the clipboard itself: it builds an ANSI DROPFILES
 * (fWide = 0) for CF_HDROP.  Escaped names (emoji etc.) in it are read by
 * Explorer as plain CP932, so pasting did nothing.  File names copied as text
 * (CF_TEXT) had the same problem in other programs.
 *
 * SetClipboardData is hooked:
 *   CF_HDROP, ANSI, with escape bytes -> rebuilt as a Unicode DROPFILES
 *   CF_TEXT with escape bytes        -> CF_UNICODETEXT with the real text is added
 * Data without escape bytes is passed on unchanged.
 */

static int multi_len(const char *s)          /* bytes of "a\0b\0\0" including the final NUL */
{
    const char *p = s;
    while (*p) p += lstrlenA(p) + 1;
    return (int)(p - s) + 1;
}

static HANDLE hdrop_to_wide(HANDLE h)
{
    SIZE_T sz = GlobalSize(h);
    DROPFILES *df = (DROPFILES *)GlobalLock(h);
    if (!df) return NULL;
    HANDLE out = NULL;
    if (!df->fWide && df->pFiles >= sizeof(DROPFILES) && df->pFiles < sz) {
        const char *list = (const char *)df + df->pFiles;
        int len = multi_len(list);
        if (df->pFiles + (SIZE_T)len <= sz && has_escape(list, len)) {
            WCHAR *w = dupw_multi(list);
            int wl = 0;
            while (w[wl]) wl += lstrlenW(w + wl) + 1;
            wl++;                                            /* final NUL */
            out = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DROPFILES) + (SIZE_T)wl * sizeof(WCHAR) + sizeof(WCHAR));
            DROPFILES *nd = out ? (DROPFILES *)GlobalLock(out) : NULL;
            if (nd) {
                *nd = *df;
                nd->pFiles = sizeof(DROPFILES);
                nd->fWide = TRUE;
                CopyMemory((BYTE *)nd + sizeof(DROPFILES), w, (SIZE_T)wl * sizeof(WCHAR));
                GlobalUnlock(out);
            } else if (out) { GlobalFree(out); out = NULL; }
            xfree(w);
        }
    }
    GlobalUnlock(h);
    return out;
}

static HANDLE text_to_unicode(HANDLE h)
{
    SIZE_T sz = GlobalSize(h);
    const char *s = (const char *)GlobalLock(h);
    if (!s) return NULL;
    int len = 0;
    while ((SIZE_T)len < sz && s[len]) len++;
    HANDLE out = NULL;
    if (has_escape(s, len)) {
        int n = a2w(s, len, NULL, 0);
        out = n > 0 ? GlobalAlloc(GMEM_MOVEABLE, ((SIZE_T)n + 1) * sizeof(WCHAR)) : NULL;
        WCHAR *w = out ? (WCHAR *)GlobalLock(out) : NULL;
        if (w) { a2w(s, len, w, n); w[n] = 0; GlobalUnlock(out); }
        else if (out) { GlobalFree(out); out = NULL; }
    }
    GlobalUnlock(h);
    return out;
}

static HANDLE WINAPI H_SetClipboardData(UINT fmt, HANDLE h)
{
    if (h && fmt == CF_HDROP) {
        HANDLE w = hdrop_to_wide(h);
        if (w) {
            HANDLE r = SetClipboardData(CF_HDROP, w);
            if (r) { GlobalFree(h); logf("clipboard: CF_HDROP rebuilt as Unicode"); return r; }
            GlobalFree(w);
        }
    } else if (h && fmt == CF_TEXT) {
        HANDLE w = text_to_unicode(h);
        HANDLE r = SetClipboardData(CF_TEXT, h);
        if (w) {
            if (r && SetClipboardData(CF_UNICODETEXT, w)) logf("clipboard: CF_UNICODETEXT added");
            else GlobalFree(w);
        }
        return r;
    }
    return SetClipboardData(fmt, h);
}
