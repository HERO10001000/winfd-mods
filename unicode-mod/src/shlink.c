/*
 * shlink.c - IShellLinkA that understands the escape encoding (included from wfdu.c)
 *
 * WfdTool.dll (CreateShortCut) and WinFD create shortcuts through
 * CoCreateInstance(CLSID_ShellLink, IID_IShellLinkA).  The shell converts the
 * A strings itself, so escaped names (emoji etc.) ended up as gaiji in the
 * link target, description and working folder.
 *
 * CoCreateInstance is hooked in the patched modules.  For CLSID_ShellLink with
 * IID_IShellLinkA it creates the real object as IShellLinkW and returns this
 * wrapper, which converts every string with the escape-aware a2w / w2a.
 * Other interfaces (IPersistFile ...) are handed out by the real object.
 */

static const GUID g_clsidShellLink = { 0x00021401, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iidShellLinkA  = { 0x000214EE, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iidShellLinkW  = { 0x000214F9, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iidUnknown     = { 0x00000000, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

typedef struct { IShellLinkA iface; LONG ref; IShellLinkW *w; } SLWRAP;
#define SLW(p) ((SLWRAP *)(p))
#define WSL(p) (SLW(p)->w)

static int guid_eq(REFGUID a, REFGUID b) { return !memcmp(a, b, sizeof(GUID)); }

/* run a W setter with an escape-decoded copy of s */
#define SET_W(call)                                         \
    do {                                                    \
        WCHAR *w_ = dupw(s);                                \
        HRESULT hr_ = call;                                 \
        xfree(w_);                                          \
        return hr_;                                         \
    } while (0)

/* run a W getter into a temporary buffer and convert it into the A buffer */
static HRESULT get_a(HRESULT hr, const WCHAR *w, LPSTR out, int cch)
{
    if (SUCCEEDED(hr) && out && cch > 0) put_a(w, out, cch);
    return hr;
}

static HRESULT STDMETHODCALLTYPE SL_QueryInterface(IShellLinkA *p, REFIID riid, void **out)
{
    if (!out) return E_POINTER;
    if (guid_eq(riid, &g_iidShellLinkA) || guid_eq(riid, &g_iidUnknown)) {
        *out = p;
        InterlockedIncrement(&SLW(p)->ref);
        return S_OK;
    }
    return WSL(p)->lpVtbl->QueryInterface(WSL(p), riid, out);
}
static ULONG STDMETHODCALLTYPE SL_AddRef(IShellLinkA *p) { return (ULONG)InterlockedIncrement(&SLW(p)->ref); }
static ULONG STDMETHODCALLTYPE SL_Release(IShellLinkA *p)
{
    LONG r = InterlockedDecrement(&SLW(p)->ref);
    if (!r) { WSL(p)->lpVtbl->Release(WSL(p)); xfree(p); }
    return (ULONG)r;
}
static HRESULT STDMETHODCALLTYPE SL_GetPath(IShellLinkA *p, LPSTR out, int cch, WIN32_FIND_DATAA *fd, DWORD fl)
{
    WCHAR w[MAX_PATH * 2] = L"";
    WIN32_FIND_DATAW fw;
    HRESULT hr = WSL(p)->lpVtbl->GetPath(WSL(p), w, MAX_PATH * 2, fd ? &fw : NULL, fl);
    if (SUCCEEDED(hr) && fd) fd_w2a(&fw, fd);
    return get_a(hr, w, out, cch);
}
static HRESULT STDMETHODCALLTYPE SL_GetIDList(IShellLinkA *p, PIDLIST_ABSOLUTE *pidl) { return WSL(p)->lpVtbl->GetIDList(WSL(p), pidl); }
static HRESULT STDMETHODCALLTYPE SL_SetIDList(IShellLinkA *p, PCIDLIST_ABSOLUTE pidl) { return WSL(p)->lpVtbl->SetIDList(WSL(p), pidl); }
static HRESULT STDMETHODCALLTYPE SL_GetDescription(IShellLinkA *p, LPSTR out, int cch)
{
    WCHAR w[INFOTIPSIZE] = L"";
    return get_a(WSL(p)->lpVtbl->GetDescription(WSL(p), w, INFOTIPSIZE), w, out, cch);
}
static HRESULT STDMETHODCALLTYPE SL_SetDescription(IShellLinkA *p, LPCSTR s) { SET_W(WSL(p)->lpVtbl->SetDescription(WSL(p), w_)); }
static HRESULT STDMETHODCALLTYPE SL_GetWorkingDirectory(IShellLinkA *p, LPSTR out, int cch)
{
    WCHAR w[MAX_PATH * 2] = L"";
    return get_a(WSL(p)->lpVtbl->GetWorkingDirectory(WSL(p), w, MAX_PATH * 2), w, out, cch);
}
static HRESULT STDMETHODCALLTYPE SL_SetWorkingDirectory(IShellLinkA *p, LPCSTR s) { SET_W(WSL(p)->lpVtbl->SetWorkingDirectory(WSL(p), w_)); }
static HRESULT STDMETHODCALLTYPE SL_GetArguments(IShellLinkA *p, LPSTR out, int cch)
{
    WCHAR w[INFOTIPSIZE] = L"";
    return get_a(WSL(p)->lpVtbl->GetArguments(WSL(p), w, INFOTIPSIZE), w, out, cch);
}
static HRESULT STDMETHODCALLTYPE SL_SetArguments(IShellLinkA *p, LPCSTR s) { SET_W(WSL(p)->lpVtbl->SetArguments(WSL(p), w_)); }
static HRESULT STDMETHODCALLTYPE SL_GetHotkey(IShellLinkA *p, WORD *k) { return WSL(p)->lpVtbl->GetHotkey(WSL(p), k); }
static HRESULT STDMETHODCALLTYPE SL_SetHotkey(IShellLinkA *p, WORD k) { return WSL(p)->lpVtbl->SetHotkey(WSL(p), k); }
static HRESULT STDMETHODCALLTYPE SL_GetShowCmd(IShellLinkA *p, int *c) { return WSL(p)->lpVtbl->GetShowCmd(WSL(p), c); }
static HRESULT STDMETHODCALLTYPE SL_SetShowCmd(IShellLinkA *p, int c) { return WSL(p)->lpVtbl->SetShowCmd(WSL(p), c); }
static HRESULT STDMETHODCALLTYPE SL_GetIconLocation(IShellLinkA *p, LPSTR out, int cch, int *idx)
{
    WCHAR w[MAX_PATH * 2] = L"";
    return get_a(WSL(p)->lpVtbl->GetIconLocation(WSL(p), w, MAX_PATH * 2, idx), w, out, cch);
}
static HRESULT STDMETHODCALLTYPE SL_SetIconLocation(IShellLinkA *p, LPCSTR s, int idx) { SET_W(WSL(p)->lpVtbl->SetIconLocation(WSL(p), w_, idx)); }
static HRESULT STDMETHODCALLTYPE SL_SetRelativePath(IShellLinkA *p, LPCSTR s, DWORD r) { SET_W(WSL(p)->lpVtbl->SetRelativePath(WSL(p), w_, r)); }
static HRESULT STDMETHODCALLTYPE SL_Resolve(IShellLinkA *p, HWND hw, DWORD fl) { return WSL(p)->lpVtbl->Resolve(WSL(p), hw, fl); }
static HRESULT STDMETHODCALLTYPE SL_SetPath(IShellLinkA *p, LPCSTR s) { SET_W(WSL(p)->lpVtbl->SetPath(WSL(p), w_)); }

static IShellLinkAVtbl g_slVtbl = {
    SL_QueryInterface, SL_AddRef, SL_Release, SL_GetPath, SL_GetIDList, SL_SetIDList,
    SL_GetDescription, SL_SetDescription, SL_GetWorkingDirectory, SL_SetWorkingDirectory,
    SL_GetArguments, SL_SetArguments, SL_GetHotkey, SL_SetHotkey, SL_GetShowCmd, SL_SetShowCmd,
    SL_GetIconLocation, SL_SetIconLocation, SL_SetRelativePath, SL_Resolve, SL_SetPath,
};

typedef HRESULT(WINAPI *PFN_CCI)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
static PFN_CCI g_realCCI;

static HRESULT WINAPI H_CoCreateInstance(REFCLSID clsid, LPUNKNOWN outer, DWORD ctx, REFIID riid, LPVOID *out)
{
    if (!g_realCCI) {
        HMODULE o = GetModuleHandleW(L"ole32.dll");
        g_realCCI = o ? (PFN_CCI)GetProcAddress(o, "CoCreateInstance") : NULL;
        if (!g_realCCI) return E_FAIL;
    }
    if (out && !outer && guid_eq(clsid, &g_clsidShellLink) && guid_eq(riid, &g_iidShellLinkA)) {
        IShellLinkW *w = NULL;
        HRESULT hr = g_realCCI(clsid, NULL, ctx, &g_iidShellLinkW, (void **)&w);
        if (SUCCEEDED(hr) && w) {
            SLWRAP *s = (SLWRAP *)xalloc(sizeof *s);
            s->iface.lpVtbl = &g_slVtbl;
            s->ref = 1;
            s->w = w;
            *out = &s->iface;
            logf("IShellLinkA wrapped");
            return S_OK;
        }
    }
    return g_realCCI(clsid, outer, ctx, riid, out);
}
