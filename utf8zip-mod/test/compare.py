"""List every test zip with each archiver DLL and decode the names as WinFD would see them.

Run run_tests.ps1 first: it builds test\\run\\ (new version.dll, list_zip.exe and DLL copies).
Usage: python -I compare.py [dll=prefix ...]   (DLL paths are relative to test\\run\\)
"""
import subprocess, sys, os
sys.stdout.reconfigure(encoding='utf-8')
here = os.path.dirname(os.path.abspath(__file__))
run = os.path.join(here, 'run')


def dec(b):
    o = ''; i = 0
    while i < len(b):
        c = b[i]
        if 0xF0 <= c <= 0xF9 and i + 3 < len(b) and 0x80 <= b[i+1] <= 0xFC and 0xF0 <= b[i+2] <= 0xF9:
            i1 = (c-0xF0)*125 + b[i+1]-0x80; i2 = (b[i+2]-0xF0)*125 + b[i+3]-0x80
            o += chr(i1*1250 + i2); i += 4; continue
        n = 2 if (0x81 <= c <= 0x9f or 0xe0 <= c <= 0xfc) else 1
        o += b[i:i+n].decode('cp932', 'replace'); i += n
    return o


default = [('LMZIP32.DLL', 'Unzip'), (os.path.join(here, 'UNZIP32_542.DLL'), 'UnZip'), ('UNGCA32.DLL', 'UnGCA'), ('7-zip32.dll', 'SevenZip')]
dlls = [a.split('=') for a in sys.argv[1:]] or default
for z in ('flag', 'noflag', 'mac', 'sjis'):
    for dll, pre in dlls:
        print(f'== {z}.zip / {os.path.basename(dll)}')
        r = subprocess.run([os.path.join(run, 'list_zip.exe'), dll, pre, os.path.join(here, 'z', z + '.zip')], cwd=run, capture_output=True)
        for l in r.stdout.split(b'\n'):
            p = l.split()
            if not p: continue
            try: print('   ', dec(bytes.fromhex(p[0].decode())))
            except ValueError: print('   ', l.decode('cp932', 'replace'))
