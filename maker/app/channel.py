# SPDX-License-Identifier: GPL-3.0-only
# The Wii Menu channel, put together on the player's own computer: its picture comes from the player's own ROMs (grab, src/grab), so none is given away
# with this program. Formats: wiibrew.org. The rest of the banner and the empty ticket and title data were made with the Homebrew Channel's tools (GPL)
import hashlib, os, struct
TITLE = b'\0\1\0\1DLWM'
def pad(d, n=64): return d + bytes(-len(d) % n)
def lz(s): # LZ77, never a byte more than it says
    n = len(s); o = bytearray(b'LZ77\x10' + n.to_bytes(3, 'little')); T = {}; i = 0
    while i < n:
        at = len(o); o.append(0)
        for k in range(8):
            if i >= n: break
            L = D = 0; m = min(18, n - i)
            if m >= 3:
                for p in reversed(T.get(s[i:i + 3], ())[-6:]):
                    if i - p > 4096: break
                    if i - p < 2: continue
                    l = 3
                    while l < m and s[p + l] == s[i + l]: l += 1
                    if l > L:
                        L, D = l, i - p
                        if l == m: break
            if L: o[at] |= 0x80 >> k; v = (L - 3) << 12 | (D - 1); o += bytes((v >> 8, v & 255))
            else: o.append(s[i]); L = 1
            for p in range(i, min(i + L, n - 2)): T.setdefault(s[p:p + 3], []).append(p)
            i += L
    return bytes(pad(o, 4))
def imd5(d): return b'IMD5' + struct.pack('>I', len(d)) + bytes(8) + hashlib.md5(d).digest() + d
def u8(files): # one folder, `meta`
    names = b'\0meta\0'; nodes = [(1 << 24 | 1, 0, len(files) + 2)]; at = []
    for n, _ in files: at.append(len(names)); names += n.encode() + b'\0'
    head = 12 * (len(files) + 2) + len(names); data = 32 + head + 63 & ~63; body = b''
    for (n, d), a in zip(files, at): nodes.append((a, data + len(body), len(d))); body += pad(d, 64)
    t = struct.pack('>3I', 1 << 24, 0, len(files) + 2) + b''.join(struct.pack('>3I', *q) for q in nodes) + names
    return pad(struct.pack('>4I', 0x55aa382d, 32, head, data) + bytes(16) + t, 64) + body
def picture(arc, name, pixels): # an archive with its picture put in
    a = bytearray(arc); n, = struct.unpack('>I', a[40:44]); st = 32 + 12 * n
    for i in range(1, n):
        x, off, size = struct.unpack('>3I', a[32 + 12 * i:44 + 12 * i]); e = st + (x & 0xffffff)
        if a[e:a.index(0, e)] == name.encode():
            assert size == len(pixels) + 64 and a[off:off + 4] == b'\0\x20\xaf\x30'; a[off + 64:off + size] = pixels; return bytes(a)
    raise AssertionError('no place for the picture')
def sign(d, at): # (no real signature: its place is empty, and two bytes that nobody reads are tried till the sum begins with a nought)
    d = bytearray(d); d[4:260] = bytes(256)
    for i in range(65536):
        d[at:at + 2] = struct.pack('>H', i)
        if hashlib.sha1(d[320:]).digest()[0] == 0: return bytes(d)
    raise AssertionError('could not be signed')
def make(parts, work, out, aes):
    """parts: ready/channel; work: where grab left banner.bin and icon.bin; aes(key, iv, from, to)"""
    part = lambda n: open(os.path.join(parts, n), 'rb').read(); pix = lambda n: open(os.path.join(work, n), 'rb').read(); key = part('key').decode().strip()
    banner, icon, sound = picture(part('banner.arc'), 'banner_art.tpl', pix('banner.bin')), picture(part('icon.arc'), 'icon_art.tpl', pix('icon.bin')), part('sound.bns')
    top = bytearray(part('imet')); assert len(top) == 0x640 and top[0x80:0x84] == b'IMET'; struct.pack_into('>3I', top, 0x8c, len(icon), len(banner), len(sound)); top[0x630:0x640] = bytes(16); top[0x630:0x640] = hashlib.md5(top[0x40:0x640]).digest()
    contents = [bytes(top) + u8([('banner.bin', imd5(lz(banner))), ('icon.bin', imd5(lz(icon))), ('sound.bin', imd5(sound))]), part('boot.dol')]
    tmd = bytearray(part('tmd.template')); tmd[0x18c:0x194] = TITLE; tmd[0x198:0x19a] = b'01'; tmd[0x1dc:0x1de] = b'\1\0'; assert tmd[0x184:0x18c] == b'\0\0\0\1\0\0\0\x3a' and tmd[0x1de:0x1e2] == b'\0\2\0\1'
    for i, c in enumerate(contents): tmd[0x1e4 + 36 * i:0x208 + 36 * i] = struct.pack('>IHHQ', i, i, 1, len(c)) + hashlib.sha1(c).digest()
    tik = bytearray(part('cetk.template')); tik[0x1dc:0x1e4] = TITLE; tmd, tik, certs = sign(tmd, 0x1e2), sign(tik, 0x1f2), part('certs'); data = b''; a, b = os.path.join(work, 'plain'), os.path.join(work, 'locked')
    for i, c in enumerate(contents):
        open(a, 'wb').write(pad(c, 16)); aes(key, '%04x' % i + '0' * 28, a, b); data += pad(open(b, 'rb').read())
    with open(out, 'wb') as f: f.write(pad(struct.pack('>IHHIIIIII', 0x20, 0x4973, 0, len(certs), 0, len(tik), len(tmd), len(data), 0)) + pad(certs) + pad(tik) + pad(tmd) + data)
def png(rgb, w, h):
    import zlib
    k = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d)); return b'\x89PNG\r\n\x1a\n' + k(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + k(b'IDAT', zlib.compress(b''.join(b'\0' + rgb[3 * w * y:3 * w * (y + 1)] for y in range(h)), 9)) + k(b'IEND', b'')
