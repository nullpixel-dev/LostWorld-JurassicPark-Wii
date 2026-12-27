#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Makes the game's data and its translated programs from your own ROMs. Run once:  sh setup.sh /path/to/lostwsga.zip
# (MAME's lostwsga set: a .zip, a .7z or a folder with the ROMs in it)
set -e
[ $# = 1 ] || { echo "usage: sh setup.sh /path/to/lostwsga.zip"; exit 1; }
[ -e "$1" ] || { echo "not there: $1"; exit 1; }
R="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
cd "$(dirname "$0")"
W=work
mkdir -p $W/gen
case "$R" in
  *.7z|*.7Z)
    rm -rf $W/roms
    mkdir -p $W/roms
    if command -v 7z >/dev/null 2>&1; then 7z x -y "-o$W/roms" "$R" >/dev/null
    elif command -v 7zz >/dev/null 2>&1; then 7zz x -y "-o$W/roms" "$R" >/dev/null
    else tar -xf "$R" -C $W/roms || { echo "This system cannot open .7z files: unpack it yourself and give me the folder"; exit 1; }
    fi
    R=$W/roms
    [ -d $R/lostwsga ] && R=$R/lostwsga ;;
esac
echo "Putting the ROMs together"
python3 tools/mkpak_lostwsga.py "$R" $W/lostwsga.raw $W
echo "Packing them (a minute)"
${CXX_HOST:-c++} -O2 -std=c++17 -w tools/pack_lostwsga.cpp -o $W/pack
$W/pack $W/lostwsga.raw $W/lostwsga.pak
rm -f $W/lostwsga.raw
echo "Translating the programs"
python3 tools/recomp_ppc_lostwsga.py $W/crom.bin data/lostwsga.map $W/gen data/hot.txt
WHICH=0 python3 tools/recomp_dsp_lostwsga.py $W/sound.bin $W/gen/lw_dsp0.cpp lw_dsp.h
WHICH=1 python3 tools/recomp_dsp_lostwsga.py $W/sound.bin $W/gen/lw_dsp1.cpp lw_dsp.h
python3 tools/m68k/recomp.py --program $W/prog68.bin --entries data/sound_entries.txt --hooks data/sound_hooks.txt --limit 610000 --out $W/gen
echo "Ready: $W/lostwsga.pak goes on your SD card or USB stick. Now run: make"
