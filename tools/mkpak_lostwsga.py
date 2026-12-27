#!/usr/bin/env python3
"""The Lost World's ROMs (your own: MAME's lostwsga set, as .zip or a folder) put together for pack_lostwsga, which makes the one file the
Wii reads of them.
usage: mkpak_lostwsga.py lostwsga.zip out.raw [folder for the program and the sound board's: what the translators read]
SPDX: GPL-3.0-only   (which ROM goes where: MAME's model3.cpp, BSD-3-Clause)"""
import sys, os, zipfile, zlib
src = {}
if os.path.isdir(sys.argv[1]):
    for n in os.listdir(sys.argv[1]):
        p = os.path.join(sys.argv[1], n)
        if os.path.isfile(p): d = open(p, 'rb').read(); src[zlib.crc32(d)] = d
else:
    z = zipfile.ZipFile(sys.argv[1])
    for i in z.infolist():
        if not i.is_dir(): src[i.CRC] = z.read(i)
PROGRAM = [0x2F1CA664, 0x9DBF5712, 0x38AFE27A, 0x8788B939]
SOUND = [0xB06FFE5F]
SAMPLES = [0xC7D8E194, 0x91C1B618]
MODELS = [0x178BD471, 0xFE575871, 0x57971D7D, 0x6FA122EE, 0xA5B16DD9, 0x84A425CD, 0x7702AA7C, 0x8FCA65F9, 0x1EF585E2, 0xCA26A48D, 0xFFE000E0, 0xC003049E, 0x3C21A953, 0xFD0F2A2B, 0x10B0C52E, 0x3035833B]
DATA = [0x95B690E9, 0xFF119949, 0x8DF33574, 0x9AF3227F, 0x4DFD7FC6, 0xED515CB2, 0x4EE3DDC5, 0xCFA4BB49, 0x05A232E0, 0x0C96EF11, 0x9AFD5D4A, 0x16491F63, 0xB598C2F2, 0x448A5007, 0x04389385, 0x8E2ACD3B]
def R(crc, what):
    if crc not in src: sys.exit(f"This is not the whole set (The Lost World, Japan, Model 3: lostwsga): the ROM with the sum {crc:08x} ({what}) is not there.")
    return src[crc]
c = bytearray(0x200000)
for k, crc in enumerate(PROGRAM): d = R(crc, 'program'); c[2 * k::8] = d[1::2]; c[2 * k + 1::8] = d[0::2]
def Swap(d): b = bytearray(len(d)); b[0::2] = d[1::2]; b[1::2] = d[0::2]; return bytes(b)
sound = Swap(R(SOUND[0], 'sound')); samples = b''.join(Swap(R(x, 'samples')) for x in SAMPLES)
B = 0x10000
with open(sys.argv[2], 'wb') as o:
    def Out(b, stay):
        for i in range(0, len(b), B): o.write(bytes([stay])); o.write(b[i:i + B])
    Out(c, 1); Out(sound, 1); Out(samples, 1)
    v = bytearray(0x2000000)
    for k, crc in enumerate(MODELS): d = R(crc, 'models'); v[2 * k::32] = d[0::2]; v[2 * k + 1::32] = d[1::2]
    Out(v, 0); del v
    for g in range(4):
        q = bytearray(0x1000000)
        for k in range(4): d = R(DATA[4 * g + k], 'data'); q[6 - 2 * k::8] = d[1::2]; q[7 - 2 * k::8] = d[0::2]
        Out(q, 0)
if len(sys.argv) > 3:
    os.makedirs(sys.argv[3], exist_ok=True); w = lambda n, d: open(os.path.join(sys.argv[3], n), 'wb').write(d)
    w('crom.bin', c); w('sound.bin', sound); w('prog68.bin', sound[:256] + bytes(0x5fff00) + sound)
