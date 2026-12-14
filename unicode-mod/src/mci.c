/*
 * mci.c - media playback with escaped names (included from wfdu.c)
 *
 * WinFD plays mp3/wav/mid on Enter: it gets mciSendCommandA from WINMM.DLL
 * with GetProcAddress and sends MCI_OPEN with the file as the element name.
 * A path with a non-CP932 char (e.g. U+2014) reached MCI still escaped, the
 * open failed and WinFD fell back to showing the file in the viewer.
 *
 * WinFD.exe now gets M_mciSendCommandA. It turns an MCI_OPEN whose element
 * (or alias) has escapes into mciSendCommandW with the real names; every
 * other call goes to the real function unchanged.
 */

#ifndef MCI_OPEN
#define MCI_OPEN            0x0803
#define MCI_NOTIFY          0x00000001L
#define MCI_WAIT            0x00000002L
#define MCI_OPEN_SHAREABLE  0x00000100L
#define MCI_OPEN_ELEMENT    0x00000200L
#define MCI_OPEN_ALIAS      0x00000400L
#define MCI_OPEN_ELEMENT_ID 0x00000800L
#define MCI_OPEN_TYPE_ID    0x00001000L
#define MCI_OPEN_TYPE       0x00002000L
#endif

typedef DWORD (WINAPI *MCISENDCMD)(UINT, UINT, DWORD_PTR, DWORD_PTR);
static MCISENDCMD g_mciA, g_mciW;

typedef struct { DWORD_PTR cb; UINT dev; LPCSTR type, elem, alias; } MOPEN_A;
typedef struct { DWORD_PTR cb; UINT dev; LPCWSTR type, elem, alias; } MOPEN_W;

static WCHAR *mci_w(LPCSTR s)
{
    int n = a2w(s, -1, NULL, 0);
    if (n <= 0) return NULL;
    WCHAR *w = (WCHAR *)xalloc((SIZE_T)n * sizeof(WCHAR));
    a2w(s, -1, w, n);
    return w;
}

static DWORD WINAPI M_mciSendCommandA(UINT dev, UINT msg, DWORD_PTR fl, DWORD_PTR prm)
{
    const DWORD known = MCI_NOTIFY | MCI_WAIT | MCI_OPEN_SHAREABLE | MCI_OPEN_ELEMENT |
                        MCI_OPEN_ALIAS | MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID;
    MOPEN_A *a = (MOPEN_A *)prm;
    if (msg != MCI_OPEN || !a || !g_mciW || (fl & ~known) || !(fl & MCI_OPEN_ELEMENT) || !a->elem ||
        !(has_esc_bytes(a->elem, -1) || ((fl & MCI_OPEN_ALIAS) && a->alias && has_esc_bytes(a->alias, -1))))
        return g_mciA(dev, msg, fl, prm);
    MOPEN_W w = { a->cb, 0, NULL, NULL, NULL };
    WCHAR *type = NULL, *elem = mci_w(a->elem), *alias = NULL;
    if (fl & MCI_OPEN_TYPE) {
        if (fl & MCI_OPEN_TYPE_ID) w.type = (LPCWSTR)a->type;      /* numeric id, not a string */
        else w.type = type = mci_w(a->type);
    }
    if ((fl & MCI_OPEN_ALIAS) && a->alias) w.alias = alias = mci_w(a->alias);
    w.elem = elem;
    DWORD r = (elem && (!(fl & MCI_OPEN_TYPE) || w.type)) ? g_mciW(dev, msg, fl, (DWORD_PTR)&w)
                                                          : g_mciA(dev, msg, fl, prm);
    if (elem && (!(fl & MCI_OPEN_TYPE) || w.type)) a->dev = w.dev;
    logf("mci: MCI_OPEN via W -> %lu (dev %u)", r, a->dev);
    xfree(type); xfree(elem); xfree(alias);
    return r;
}

static FARPROC mci_redirect(HMODULE h, LPCSTR name, FARPROC r)
{
    if (lstrcmpA(name, "mciSendCommandA")) return r;
    if (!g_mciW) g_mciW = (MCISENDCMD)GetProcAddress(h, "mciSendCommandW");
    if (!g_mciW) return r;
    g_mciA = (MCISENDCMD)r;
    return (FARPROC)M_mciSendCommandA;
}
