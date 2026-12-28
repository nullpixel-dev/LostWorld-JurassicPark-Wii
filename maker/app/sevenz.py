# SPDX-License-Identifier: GPL-3.0-only
# As much of the .7z format as ROM sets use (stored, LZMA, LZMA2, the x86 filter, Deflate), so that nothing has to be installed.
# (the format: 7zFormat.txt, Igor Pavlov, public domain)
import io, lzma, struct, zlib
class Bad(Exception): pass
class R:
    def __init__(s, b): s.b, s.p = b, 0
    def take(s, n):
        v = s.b[s.p:s.p + n]; s.p += n
        if len(v) != n: raise Bad('the .7z file is cut short')
        return v
    def byte(s): return s.take(1)[0]
    def num(s):
        f = s.byte(); m, v = 0x80, 0
        for i in range(8):
            if not f & m: return v | (f & (m - 1)) << 8 * i
            v |= s.byte() << 8 * i; m >>= 1
        return v
    def bits(s, n):
        o, b, m = [], 0, 0
        for _ in range(n):
            if not m: b, m = s.byte(), 0x80
            o.append(bool(b & m)); m >>= 1
        return o
    def some(s, n): return [True] * n if s.byte() else s.bits(n)
def digests(r, n):
    have = r.some(n); return [struct.unpack('<I', r.take(4))[0] if h else None for h in have]
class Folder: pass
def streams(r):
    pos, sizes, folders, subs = 0, [], [], None
    while True:
        t = r.num()
        if t == 0: break
        if t == 6:
            pos = r.num(); n = r.num()
            while True:
                u = r.num()
                if u == 0: break
                if u == 9: sizes = [r.num() for _ in range(n)]
                elif u == 10: digests(r, n)
                else: raise Bad('a kind of .7z that is not known')
        elif t == 7:
            if r.num() != 11: raise Bad('a kind of .7z that is not known')
            n = r.num()
            if r.byte(): raise Bad('a kind of .7z that is not known')
            for _ in range(n):
                f = Folder(); f.coders = []; ins = outs = 0
                for _ in range(r.num()):
                    b = r.byte(); cid = r.take(b & 15); i = o = 1
                    if b & 16: i, o = r.num(), r.num()
                    p = r.take(r.num()) if b & 32 else b''; f.coders.append((cid, i, o, p)); ins += i; outs += o
                f.pairs = [(r.num(), r.num()) for _ in range(outs - 1)]; k = ins - len(f.pairs); f.packed = [r.num() for _ in range(k)] if k > 1 else [i for i in range(ins) if i not in [q[0] for q in f.pairs]]
                f.outs = outs; f.crc = None; folders.append(f)
            if r.num() != 12: raise Bad('a kind of .7z that is not known')
            for f in folders: f.sizes = [r.num() for _ in range(f.outs)]
            while True:
                u = r.num()
                if u == 0: break
                if u != 10: raise Bad('a kind of .7z that is not known')
                for f, c in zip(folders, digests(r, len(folders))): f.crc = c
        elif t == 8:
            count = [1] * len(folders); subs = []; u = r.num()
            if u == 13: count = [r.num() for _ in folders]; u = r.num()
            for f, c in zip(folders, count):
                if not c: subs.append([]); continue
                a = [r.num() for _ in range(c - 1)] if u == 9 else []; subs.append([[x, None] for x in a + [f.sizes[main(f)] - sum(a)]])
            if u == 9: u = r.num()
            while u:
                if u != 10: raise Bad('a kind of .7z that is not known')
                need = [q for f, l in zip(folders, subs) for q in l if not (len(l) == 1 and f.crc is not None)]
                for q, c in zip(need, digests(r, len(need))): q[1] = c
                u = r.num()
            for f, l in zip(folders, subs):
                if len(l) == 1 and f.crc is not None: l[0][1] = f.crc
        else: raise Bad('a kind of .7z that is not known')
    if subs is None: subs = [[[f.sizes[main(f)], f.crc]] for f in folders]
    return pos, sizes, folders, subs
def main(f):
    used = [q[1] for q in f.pairs]; return next(i for i in range(f.outs) if i not in used)
def unpack(f, data):
    if len(f.packed) != 1 or any(i != 1 or o != 1 for _, i, o, _ in f.coders): raise Bad('This .7z uses a way of packing this program cannot read. Unpack it yourself and choose the folder.')
    order = [f.packed[0]]; nxt = {b: a for a, b in f.pairs} # (an output goes into the input that is bound to it)
    while order[-1] in nxt: order.append(nxt[order[-1]])
    for k in order:
        cid, _, _, p = f.coders[k]; size = f.sizes[k]
        if cid == b'\0': pass
        elif cid == b'\x21': data = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[lzma._decode_filter_properties(lzma.FILTER_LZMA2, p)]).decompress(data, size)
        elif cid == b'\3\1\1': data = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[lzma._decode_filter_properties(lzma.FILTER_LZMA1, p)]).decompress(data, size)
        elif cid == b'\4\1\x08': data = zlib.decompressobj(-15).decompress(data, size)
        elif cid in (b'\3\3\1\3', b'\4'): # (x86 branches; undone by way of a filter chain that stores the rest)
            q = [{'id': lzma.FILTER_X86}, {'id': lzma.FILTER_LZMA2, 'preset': 0}]; stored = b''.join(struct.pack('>BH', 1 if not i else 2, len(data[i:i + 65536]) - 1) + data[i:i + 65536] for i in range(0, len(data), 65536)) + b'\0'
            data = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=q).decompress(stored, size)
        elif cid == b'\6\xf1\7\1': raise Bad('This .7z has a password.')
        else: raise Bad('This .7z uses a way of packing this program cannot read. Unpack it yourself and choose the folder.')
        if len(data) < size: raise Bad('the .7z file is damaged')
        data = data[:size]
    return data
def files(path, wanted=lambda crc: True):
    """(name, bytes) of each file in it"""
    with open(path, 'rb') as z:
        h = z.read(32)
        if h[:6] != b'7z\xbc\xaf\x27\x1c': raise Bad('This is not a .7z file.')
        off, n, crc = struct.unpack('<QQI', h[12:32]); z.seek(32 + off); r = R(z.read(n))
        if zlib.crc32(r.b) != crc: raise Bad('the .7z file is damaged or not all there')
        t = r.num()
        def Raw(pos, sizes, folders, i):
            k = sum(len(f.packed) for f in folders[:i]); z.seek(32 + pos + sum(sizes[:k])); d = z.read(sizes[k]); return unpack(folders[i], d)
        while t == 23:
            q = streams(r); r = R(Raw(*q[:3], 0)); t = r.num()
        if t != 1: raise Bad('a kind of .7z that is not known')
        t = r.num(); q = (0, [], [], [])
        if t == 2:
            while r.num(): r.take(r.num())
            t = r.num()
        if t == 4: q = streams(r); t = r.num()
        names, empty = [], []
        if t == 5:
            n = r.num(); empty = [False] * n; names = [''] * n
            while True:
                u = r.num()
                if u == 0: break
                s = r.num(); d = R(r.take(s))
                if u == 14: empty = d.bits(n)
                elif u == 17:
                    if d.byte(): raise Bad('a kind of .7z that is not known')
                    names = d.b[1:].decode('utf-16-le').split('\0')[:n]
        full = [m for m, e in zip(names, empty) if not e]; k = 0
        for i, l in enumerate(q[3]):
            if any(c is None or wanted(c) for _, c in l):
                d = Raw(*q[:3], i); p = 0
                for size, c in l:
                    b = d[p:p + size]; p += size
                    if c is not None and zlib.crc32(b) != c: raise Bad('the .7z file is damaged: ' + full[k])
                    yield full[k], b; k += 1
            else: k += len(l)
