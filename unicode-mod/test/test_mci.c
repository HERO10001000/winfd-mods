/* test_mci: MCI_OPEN of a wav whose path has non-CP932 chars, the way WinFD
   does it (mciSendCommandA from GetProcAddress, path from the A file APIs). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

static int pass, fail;
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); ok ? pass++ : fail++; }

static void write_wav(const WCHAR *path)
{
    const DWORD rate = 8000, n = rate / 2;               /* 0.5 s, 8-bit mono silence */
    BYTE hdr[44] = "RIFF....WAVEfmt ";
    *(DWORD *)(hdr + 4) = 36 + n;
    *(DWORD *)(hdr + 16) = 16; *(WORD *)(hdr + 20) = 1; *(WORD *)(hdr + 22) = 1;
    *(DWORD *)(hdr + 24) = rate; *(DWORD *)(hdr + 28) = rate; *(WORD *)(hdr + 32) = 1; *(WORD *)(hdr + 34) = 8;
    memcpy(hdr + 36, "data", 4); *(DWORD *)(hdr + 40) = n;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w; WriteFile(f, hdr, 44, &w, NULL);
    BYTE *s = (BYTE *)HeapAlloc(GetProcessHeap(), 0, n); memset(s, 0x80, n);
    WriteFile(f, s, n, &w, NULL); CloseHandle(f);
}

typedef DWORD (WINAPI *MCICMD)(UINT, UINT, DWORD_PTR, DWORD_PTR);

static DWORD open_len(MCICMD mci, const char *path, DWORD *len)
{
    MCI_OPEN_PARMSA op = { 0 };
    op.lpstrDeviceType = "WaveAudio"; op.lpstrElementName = path;
    DWORD e = mci(0, MCI_OPEN, MCI_OPEN_TYPE | MCI_OPEN_ELEMENT, (DWORD_PTR)&op);
    *len = 0;
    if (!e) {
        MCI_STATUS_PARMS st = { 0 }; st.dwItem = MCI_STATUS_LENGTH;
        mci(op.wDeviceID, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&st);
        *len = (DWORD)st.dwReturn;
        mci(op.wDeviceID, MCI_CLOSE, 0, 0);
    }
    return e;
}

int main(void)
{
    { DWORD d; GetFileVersionInfoSizeA("kernel32.dll", &d); }   /* load the proxy */
    WCHAR tmp[MAX_PATH], dir[MAX_PATH], file[MAX_PATH], plain[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    wsprintfW(dir, L"%swfdu_mci_\x2014\xD83C\xDFB5", tmp);       /* em dash + U+1F3B5 */
    CreateDirectoryW(dir, NULL);
    wsprintfW(file, L"%s\\caf\x00E9 \x827A.wav", dir);
    wsprintfW(plain, L"%swfdu_mci_plain.wav", tmp);
    write_wav(file); write_wav(plain);

    /* the escaped A path, as WinFD sees it */
    char tmpA[MAX_PATH], pat[MAX_PATH], esc[MAX_PATH * 2], plainA[MAX_PATH];
    GetTempPathA(MAX_PATH, tmpA);
    wsprintfA(pat, "%swfdu_mci_*", tmpA);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    char dirA[MAX_PATH * 2] = "";
    if (h != INVALID_HANDLE_VALUE) {
        do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) wsprintfA(dirA, "%s%s", tmpA, fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    wsprintfA(pat, "%s\\*.wav", dirA);
    h = FindFirstFileA(pat, &fd);
    check(h != INVALID_HANDLE_VALUE, "escaped wav found with FindFirstFileA");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    wsprintfA(esc, "%s\\%s", dirA, fd.cFileName);
    wsprintfA(plainA, "%swfdu_mci_plain.wav", tmpA);

    HMODULE wm = LoadLibraryA("WINMM.DLL");
    MCICMD viaGpa = (MCICMD)GetProcAddress(wm, "mciSendCommandA");
    MCICMD real = (MCICMD)GetProcAddress(GetModuleHandleA("WINMM.DLL"), "mciSendCommandW");
    (void)real;
    DWORD len, e;

    e = open_len(viaGpa, esc, &len);
    printf("  escaped path: open %lu, length %lu ms\n", e, len);
    check(e == 0 && len >= 400 && len <= 600, "MCI_OPEN with an escaped path (em dash, emoji, e-acute, Hanzi)");

    e = open_len(viaGpa, plainA, &len);
    check(e == 0 && len >= 400 && len <= 600, "MCI_OPEN with a plain path still works");

    e = open_len(viaGpa, "C:\\no\\such\\file.wav", &len);
    check(e != 0, "MCI_OPEN of a missing file still fails");

    DeleteFileW(file); DeleteFileW(plain); RemoveDirectoryW(dir);
    printf("RESULT: %d passed, %d failed\n", pass, fail);
    return fail != 0;
}
