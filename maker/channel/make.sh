#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# How pack/channel and pack/parts were made. You need this only to change the channel's layout or sound:
#   git clone https://github.com/fail0verflow/hbc && HBC=$PWD/hbc PYTHON2=python2.7 sh channel/make.sh
# Needs Python 2.7 for the Homebrew Channel's tools, Python 3 with numpy, libpng, a C compiler and devkitPPC
set -e
cd "$(dirname "$0")"
: "${HBC:?where is the Homebrew Channel}"
export HBC
P="${PYTHON2:-python2.7}"
A="$HBC/channel/banner/tools"
rm -rf b
mkdir -p b
cc -O2 -o b/mkbns "$A/mkbns.c" -lm
cc -O2 -o b/png2tpl "$A/png2tpl.c" -lpng -lm
python3 - <<'PNG' # (black pictures: the real ones come from the player's ROMs, app/channel.py)
import struct, zlib
def png(n, w, h):
    k = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(n, 'wb').write(b'\x89PNG\r\n\x1a\n' + k(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + k(b'IDAT', zlib.compress((b'\0' + b'\0\0\0\xff' * w) * h)) + k(b'IEND', b''))
png('b/black.png', 8, 8); png('b/banner_art.png', 608, 456); png('b/icon_art.png', 128, 96)
PNG
for w in banner icon; do
  mkdir -p b/$w/arc/anim b/$w/arc/blyt b/$w/arc/timg
  b/png2tpl b/black.png b/$w/arc/timg/black.tpl 1
  b/png2tpl b/${w}_art.png b/$w/arc/timg/${w}_art.tpl 0
  if [ $w = banner ]; then "$P" mk.py banner b/$w/arc/blyt/banner.brlyt b/$w/arc/anim/banner_Start.brlan b/$w/arc/anim/banner_Loop.brlan
  else "$P" mk.py icon b/$w/arc/blyt/icon.brlyt b/$w/arc/anim/icon.brlan; fi
  "$P" arcpack.py ../pack/channel/$w.arc b/$w
done
(cd b && python3 ../snd.py && ./mkbns intro.raw ../../pack/channel/sound.bns 1 loop.raw)
"$DEVKITPPC/bin/powerpc-eabi-gcc" -mcpu=750 -mregnames -c start.S -o b/start.o
"$DEVKITPPC/bin/powerpc-eabi-ld" --defsym=_start=0x80004000 -Ttext=0x80001000 --section-start=.realmode=0x3400 -e _realmode_vector b/start.o -o b/start.elf
"$DEVKITPPC/bin/powerpc-eabi-objcopy" -O binary -j .realmode b/start.elf ../pack/parts/boot3400.bin
rm -rf b
