"""Create the test zips in test\\z\\ (and copies for manual tests in C:\\app\\WinFD627\\utf8zipテスト).

flag.zip    UTF-8 names with the language-encoding flag (bit 11)
noflag.zip  UTF-8 names, flag cleared, made-by host MS-DOS
mac.zip     UTF-8 names, flag cleared, made-by host Unix (like macOS / Linux zips)
sjis.zip    traditional CP932 names
"""
import io, os, shutil, struct, zipfile, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'z')
MANUAL = r'C:\app\WinFD627\utf8zipテスト'
NAMES = ['日本語テスト.txt', '🎁プレゼント.txt', 'café.txt', 'フォルダ/中身ファイル.txt', 'ascii.txt']


def utf8_zip():
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        for n in NAMES:
            z.writestr(n, ('内容 ' + n + '\n').encode('utf-8'))
    return bytearray(buf.getvalue())


def patch(d, clear_flag, host):
    for sig, flag_off, host_off in ((b'PK\x03\x04', 6, None), (b'PK\x01\x02', 8, 5)):
        i = 0
        while (i := d.find(sig, i)) >= 0:
            if clear_flag:
                f = int.from_bytes(d[i + flag_off:i + flag_off + 2], 'little') & ~0x800
                d[i + flag_off:i + flag_off + 2] = f.to_bytes(2, 'little')
            if host is not None and host_off is not None:
                d[i + host_off] = host
            i += 4
    return d


def raw_zip(entries, flag=0):
    out = bytearray(); cd = bytearray()
    for name, data in entries:
        crc = zlib.crc32(data); off = len(out)
        out += struct.pack('<IHHHHHIIIHH', 0x04034b50, 20, flag, 0, 0, 0x21, crc, len(data), len(data), len(name), 0) + name + data
        cd += struct.pack('<IHHHHHHIIIHHHHHII', 0x02014b50, 20, 20, flag, 0, 0, 0x21, crc, len(data), len(data), len(name), 0, 0, 0, 0, 0, off) + name
    o = len(out); out += cd
    out += struct.pack('<IHHHHIIH', 0x06054b50, 0, 0, len(entries), len(entries), len(cd), o, 0)
    return out


def var_zip():
    """ASCII names with a folder entry, stored / deflated entries, DOS attributes,
    an empty file and a ratio of 100% (for comparing the -v listing text)"""
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as z:
        z.writestr(zipfile.ZipInfo('dir1/', (2025, 1, 2, 3, 4, 6)), b'')
        zi = zipfile.ZipInfo('dir1/big file.bin', (2025, 1, 2, 3, 4, 6)); zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, b'\0' * 2000000)
        zi = zipfile.ZipInfo('stored.txt', (1999, 12, 31, 23, 59, 58)); zi.external_attr = 0x21
        z.writestr(zi, b'hello world\r\n')
        zi = zipfile.ZipInfo('hid.txt', (2010, 6, 7, 8, 9, 10)); zi.compress_type = zipfile.ZIP_DEFLATED; zi.external_attr = 0x06
        z.writestr(zi, b'abc' * 100)
        z.writestr(zipfile.ZipInfo('empty.txt', (2010, 6, 7, 8, 9, 10)), b'')
    return buf.getvalue()


os.makedirs(OUT, exist_ok=True)
files = {
    'var.zip': var_zip(),
    'tree.zip': raw_zip([(b'sub/a.txt', b'a'), (b'sub/deep/c.txt', b'c'), (b'b.txt', b'b')]),
    'flag.zip': utf8_zip(),
    'noflag.zip': patch(utf8_zip(), True, None),
    'mac.zip': patch(utf8_zip(), True, 3),
    'sjis.zip': raw_zip([(n.encode('cp932'), ('内容 ' + n).encode('cp932')) for n in ['日本語テスト.txt', '表示.txt', 'フォルダ/中身.txt']]),
}
for k, v in files.items():
    open(os.path.join(OUT, k), 'wb').write(v)
if os.path.isdir(MANUAL):
    for src, dst in (('flag.zip', 'UTF8フラグあり.zip'), ('noflag.zip', 'UTF8フラグなし.zip'), ('mac.zip', 'Mac形式.zip'), ('sjis.zip', 'SJIS従来.zip')):
        shutil.copyfile(os.path.join(OUT, src), os.path.join(MANUAL, dst))
print('written:', ', '.join(files))
