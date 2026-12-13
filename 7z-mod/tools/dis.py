import sys
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

path = sys.argv[1]
start = int(sys.argv[2], 16)   # file offset (== RVA for this exe)
length = int(sys.argv[3], 16)
base = 0x400000
data = open(path, 'rb').read()
md = Cs(CS_ARCH_X86, CS_MODE_32)
md.skipdata = True
code = data[start:start + length]
for ins in md.disasm(code, base + start):
    extra = ''
    # annotate pushes / movs of addresses that point at strings in .data/.rdata
    for tok in ins.op_str.replace(',', ' ').replace('[', ' ').replace(']', ' ').split():
        if tok.startswith('0x'):
            v = int(tok, 16)
            if 0x483000 <= v < 0x492000:
                off = v - base
                s = data[off:off + 48].split(b'\0')[0]
                try:
                    t = s.decode('cp932')
                except Exception:
                    t = repr(s)
                if t and all(c.isprintable() for c in t):
                    extra = '   ; "%s"' % t
    print('%08x: %-28s %s %s%s' % (ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str, extra))
