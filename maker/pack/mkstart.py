# SPDX-License-Identifier: GPL-3.0-only
# mkstart.py STARTER.dol OUTDIR: what app/channel.py puts a channel together from; the starter is given the code a channel begins with
import os, shutil, struct, sys
H = os.path.dirname(os.path.abspath(__file__)); P = os.path.join(H, 'parts'); part = lambda n: open(os.path.join(P, n), 'rb').read()
def pad(d, n=64): return d + bytes(-len(d) % n)
def inject(d):
    h = list(struct.unpack('>57I', d[:228])); off, addr, size, entry = h[0:18], h[18:36], h[36:54], h[56]
    stub = part('boot3400.bin'); a = bytes.fromhex('3c608000') + bytes.fromhex('60634000'); assert stub.count(a) == 1
    stub = stub.replace(a, struct.pack('>HHHH', 0x3c60, entry >> 16, 0x6063, entry & 0xffff))
    used = [i for i in range(7) if size[i]]; assert len(used) < 7, 'no room for one more part'
    for i in range(18): assert not size[i] or addr[i] >= 0x80003400 + len(stub), 'something is in the way'
    assert 0x80003f00 <= entry < 0x81800000 and len(stub) <= 0xb00
    t = [(off[i], addr[i], size[i]) for i in used]; d = pad(d, 32); at = len(d); d += pad(stub, 32)
    t = [(at, 0x80003400, len(pad(stub, 32)))] + t; t += [(0, 0, 0)] * (7 - len(t))
    for i in range(7): off[i], addr[i], size[i] = t[i]
    return struct.pack('>57I', *(off + addr + size + h[54:56] + [0x80003400])) + d[228:]
O = sys.argv[2]; os.makedirs(O, exist_ok=True); w = lambda n, d: open(os.path.join(O, n), 'wb').write(d)
w('boot.dol', inject(open(sys.argv[1], 'rb').read()))
for n in ('imet', 'tmd.template', 'cetk.template', 'certs', 'key'): shutil.copyfile(os.path.join(P, n), os.path.join(O, n))
for n in ('banner.arc', 'icon.arc', 'sound.bns'): shutil.copyfile(os.path.join(H, 'channel', n), os.path.join(O, n))
