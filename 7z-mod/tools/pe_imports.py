import sys, struct

data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
opt = pe + 24
imp_rva = struct.unpack_from('<I', data, opt + 104)[0]
secs = []
for i in range(nsec):
    o = opt + optsz + 40 * i
    vs, va, rs, raw = struct.unpack_from('<IIII', data, o + 8)
    secs.append((va, max(vs, rs), raw))

def r2o(r):
    for va, sz, raw in secs:
        if va <= r < va + sz:
            return r - va + raw
    raise ValueError(hex(r))

def cstr(o):
    return data[o:data.index(b'\0', o)].decode('latin1')

o = r2o(imp_rva)
while True:
    oft, ts, fc, name, ft = struct.unpack_from('<IIIII', data, o)
    if name == 0:
        break
    dll = cstr(r2o(name))
    thunk = r2o(oft or ft)
    iat = ft
    funcs = []
    while True:
        v = struct.unpack_from('<I', data, thunk)[0]
        if v == 0:
            break
        funcs.append(('#%d' % (v & 0xFFFF)) if v & 0x80000000 else cstr(r2o(v) + 2))
        thunk += 4
    print('%s (%d): %s' % (dll, len(funcs), ', '.join(funcs)))
    o += 20
