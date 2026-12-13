/*
 * propsheet.c - replacement for WfdTool.dll's OpenPropSheet (included from wfdu.c)
 *
 * WinFD opens the Windows properties window through WfdTool.dll's
 * OpenPropSheet(HWND, LPCSTR list).  WfdTool builds a shell context menu with
 * QueryContextMenu(hmenu = NULL, ...) and invokes "properties"; current Windows
 * rejects the NULL menu, so nothing opened - also for plain names and without
 * this DLL (a bug of the original WinFD on current Windows).
 *
 * When WinFD.exe asks WfdTool.dll for OpenPropSheet, it gets P_OpenPropSheet:
 *   one item   -> SHObjectProperties(SHOP_FILEPATH)
 *   several    -> SHCreateDataObject + SHMultiFileProperties (same folder),
 *                 otherwise one window per item
 * The list is "path\0path\0\0" in the A encoding, so escaped names work too.
 */

static const GUID g_iidDataObject = { 0x0000010E, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

static BOOL prop_one(HWND hw, const WCHAR *path)
{
    BOOL r = SHObjectProperties(hw, SHOP_FILEPATH, path, NULL);
    logf("properties: SHObjectProperties -> %d", r);
    return r;
}

static BOOL prop_many(HWND hw, WCHAR **paths, int n)
{
    PIDLIST_ABSOLUTE *abs = (PIDLIST_ABSOLUTE *)xalloc(n * sizeof(PIDLIST_ABSOLUTE));
    PCUITEMID_CHILD *kids = (PCUITEMID_CHILD *)xalloc(n * sizeof(PCUITEMID_CHILD));
    PIDLIST_ABSOLUTE parent = NULL;
    BOOL ok = TRUE, r = FALSE;
    for (int i = 0; i < n; i++) {
        abs[i] = NULL;
        if (FAILED(SHParseDisplayName(paths[i], NULL, &abs[i], 0, NULL)) || !abs[i]) { ok = FALSE; continue; }
        kids[i] = ILFindLastID(abs[i]);
        if (i == 0) {
            parent = ILClone(abs[0]);
            if (!parent || !ILRemoveLastID(parent)) ok = FALSE;
        } else if (ok && !ILIsParent(parent, abs[i], TRUE)) ok = FALSE;     /* not in the same folder */
    }
    if (ok && parent) {
        IDataObject *dobj = NULL;
        if (SUCCEEDED(SHCreateDataObject(parent, (UINT)n, kids, NULL, &g_iidDataObject, (void **)&dobj)) && dobj) {
            r = SUCCEEDED(SHMultiFileProperties(dobj, 0));
            dobj->lpVtbl->Release(dobj);
        }
        logf("properties: SHMultiFileProperties (%d items) -> %d", n, r);
    }
    if (!r) {                                     /* different folders or failure: one window each */
        r = TRUE;
        for (int i = 0; i < n; i++) if (!prop_one(hw, paths[i])) r = FALSE;
    }
    for (int i = 0; i < n; i++) if (abs[i]) ILFree(abs[i]);
    if (parent) ILFree(parent);
    xfree(abs); xfree(kids);
    return r;
}

static BOOL WINAPI P_OpenPropSheet(HWND hw, LPCSTR list)
{
    if (!list || !*list) return FALSE;
    WCHAR *w = dupw_multi(list);
    int n = 0;
    for (WCHAR *p = w; *p; p += lstrlenW(p) + 1) n++;
    WCHAR **paths = (WCHAR **)xalloc(n * sizeof(WCHAR *));
    int k = 0;
    for (WCHAR *p = w; *p; p += lstrlenW(p) + 1) {
        WCHAR full[MAX_PATH * 2];
        DWORD fl = GetFullPathNameW(p, MAX_PATH * 2, full, NULL);   /* WinFD passes full paths; be safe */
        paths[k] = (WCHAR *)xalloc((SIZE_T)((fl && fl < MAX_PATH * 2) ? fl + 1 : lstrlenW(p) + 1) * sizeof(WCHAR));
        lstrcpyW(paths[k], (fl && fl < MAX_PATH * 2) ? full : p);
        k++;
    }
    BOOL r = n == 1 ? prop_one(hw, paths[0]) : prop_many(hw, paths, n);
    for (int i = 0; i < n; i++) xfree(paths[i]);
    xfree(paths);
    xfree(w);
    return r;
}

/* called from H_GetProcAddress for lookups made by WinFD.exe */
static FARPROC prop_redirect(HMODULE h, LPCSTR name, FARPROC r)
{
    if (lstrcmpA(name, "OpenPropSheet")) return r;
    WCHAR p[MAX_PATH];
    DWORD n = GetModuleFileNameW(h, p, MAX_PATH);
    if (n < 11 || n >= MAX_PATH || lstrcmpiW(p + n - 11, L"WfdTool.dll") || (n > 11 && p[n - 12] != L'\\')) return r;
    logf("properties: OpenPropSheet replaced");
    return (FARPROC)P_OpenPropSheet;
}
