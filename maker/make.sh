#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Lost World Maker, put together:   sh maker/make.sh           for this computer
#                                   sh maker/make.sh windows   the download for Windows (or linux)
#                                   sh maker/make.sh all       the downloads for Windows, Mac and Linux
# Needs devkitPro, Python 3 and the internet (maker/README.md)
set -e
cd "$(dirname "$0")"
D="${LWSRC:-..}"
[ -n "$DEVKITPPC" ] || { echo "DEVKITPPC is not set"; exit 1; }
[ -f "$D/wii/main_lostwsga.cpp" ] || { echo "Not found: $D"; exit 1; }
# what the app needs of the sources
rm -rf app/src
mkdir -p app/src/machine/lostwsga app/src/runtime app/src/base
cp "$D/machine/lostwsga/ppc.h" "$D/machine/lostwsga/lw_dsp.h" app/src/machine/lostwsga/
cp "$D/machine/m68k.h" app/src/machine/
cp "$D"/runtime/*.h app/src/runtime/
cp base/split.h base/uses.h app/src/base/
cp -R "$D/tools" "$D/data" app/src/
rm -rf app/src/tools/__pycache__ app/src/tools/m68k/__pycache__
cp "$D/LICENSE" app/LICENSE.txt
rm -rf app/LICENSES
cp -R "$D/LICENSES" app/LICENSES
if [ ! -f pack/grab-lin ]; then
  echo "The app's small programs, once (a few minutes)"
  python3 pack/native.py "$D"
fi
rm -rf tmp/base
mkdir -p tmp/base/o
python3 base/split.py "$D" tmp/base
X="$DEVKITPPC/bin/powerpc-eabi-g++"
M="-std=gnu++20 -w -fsigned-char -fno-strict-aliasing -DGEKKO -mrvl -mcpu=750 -meabi -mhard-float"
T="-fno-math-errno -fno-trapping-math -fno-stack-protector -DNDEBUG -ffunction-sections -fdata-sections -ffp-contract=off"
L="-flto=auto -fuse-linker-plugin"
B=tmp/base
I="-I$B/machine/lostwsga -I$B/machine -I$B/runtime -I$B/wii -Ibase -I$DEVKITPRO/libogc/include -I$DEVKITPRO/portlibs/ppc/include"
echo "The Wii part (a minute or two)"
for f in $B/machine/lostwsga/*.cpp $B/machine/m68k.cpp $B/wii/main_lostwsga.cpp $B/wii/gx_lostwsga.cpp $B/wii/mem2.cpp; do
  "$X" -O3 $M $T $L $I -c "$f" -o "$B/o/$(basename "$f" .cpp).o" &
done
wait
for f in $B/machine/lostwsga/*.cpp $B/machine/m68k.cpp $B/wii/*.cpp; do
  [ -f "$B/o/$(basename "$f" .cpp).o" ] || { echo "did not compile: $f"; exit 1; }
done
"$X" -O2 $M $T -fno-lto $I -c base/room.cpp -o $B/o/room.o
"$X" -O3 $M $T $L -Wl,--gc-sections -Wl,-u,g_uses -Wl,-u,g_room -L"$DEVKITPRO/libogc/lib/wii" -L"$DEVKITPRO/portlibs/ppc/lib" $B/o/*.o -lfat -lwiiuse -lbte -logc -lm -o $B/base.elf
"$DEVKITPRO/tools/bin/elf2dol" $B/base.elf app/ready/base.dol
python3 - <<'CHECK'
import sys; sys.path.insert(0, 'app'); sys.dont_write_bytecode = True
import link
d = open('app/ready/base.dol', 'rb').read(); room, size, at = link.uses(d, link.names_of('app/src/base/uses.h'), None)
assert all(at.values()), 'something is missing'; link.into_dol(d, room, b'LWGAME01' + bytes(size - 8)); print('The Wii part is whole')
CHECK
"$X" -O2 $M $I base/starter.cpp $B/wii/mem2.cpp -L"$DEVKITPRO/libogc/lib/wii" -lfat -lwiiuse -lbte -logc -lm -o $B/starter.elf
"$DEVKITPRO/tools/bin/elf2dol" $B/starter.elf $B/starter.dol
rm -f app/ready/channel.wad
python3 pack/mkstart.py $B/starter.dol app/ready/channel
python3 pack/assemble.py "${1:-here}"
