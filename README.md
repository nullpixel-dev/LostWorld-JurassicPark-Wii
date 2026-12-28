# The Lost World: Jurassic Park on the Wii

Sega's 1997 arcade light gun game (Model 3 Step 1.5) running as a native Wii program. The game's PowerPC program, its sound program and its sound effects code are translated into C++ ahead of time from your own ROMs, then compiled for the Wii. Point the Wii Remote at the TV and shoot. Two can play.

On a real Wii, over 26,400 frames of play and menus, a frame took 8.5 ms on average, when it may last 16.7 ms. 80 of them were late, mostly at scene changes. No frame is ever skipped on purpose.

**There is no game data here.** You need your own ROM set (MAME's `lostwsga`). Nothing made from the ROMs is here either: no translated code, no pictures, no sounds.

## The easy way

**Lost World Maker** is an app for Windows, Mac and Linux that does all of the building for you. Give it your ROM and your SD card or USB stick. Get it from [Releases](../../releases). Its source is in [`maker/`](maker).

## Build it yourself

You need:

* devkitPPC with libogc and libfat (devkitPro's `wii-dev` group)
* Python 3
* a C++ compiler for your computer

```sh
sh setup.sh /path/to/lostwsga.zip
make
```

`setup.sh` takes a `.zip`, a `.7z` or a folder. It checks every ROM, packs them into `work/lostwsga.pak` (82 MB), and writes the translated programs into `work/gen`. `make` gives you `build/boot.dol`.

## Run

1. Copy `work/lostwsga.pak` to your SD card or USB stick as `cps2/lostwsga/lostwsga.pak`. The folder is called `cps2` because this port shares it with our other games.
2. Copy `build/boot.dol` to the same card or stick as `apps/lostworld/boot.dol`.
3. Start it from the Homebrew Channel.

Rankings and settings are kept in `cps2/lostwsga.nv`. It writes `cps2/lostwsga.log`, with timing every 300 frames.

The picture is 480i unless a file called `cps2/lostwsga.video` holds a single digit: `0` for 480i, `1` for 240p, `2` for 480p (component cable only).

### Controls

| | Wii Remote | GameCube | Classic Controller |
|---|---|---|---|
| Aim | point at the TV | stick | stick |
| Fire | B or A | A or R | A or R |
| Reload | fire off the screen, or MINUS (C on the Nunchuk) | B or L | B or L |
| Start | PLUS | START | PLUS |
| Unlimited ammo on or off | RIGHT on the D-pad | | |
| Show or hide the aiming mark | 1 | | |
| Picture size | hold 2 for a second | hold Z for a second | hold MINUS for a second |
| Leave | hold HOME for 3 seconds | hold L + R + START for 3 seconds | hold HOME for 3 seconds |

The second Wii Remote is player 2. The game is set to free play.

## How it works

| File | What it does |
|---|---|
| `tools/recomp_ppc_lostwsga.py` | Turns the PowerPC 603e program into C++ |
| `tools/recomp_dsp_lostwsga.py` | Turns the sound chips' effects programs into C++, with their constants built in |
| `tools/m68k/` | Turns the sound board's 68000 program into C++ |
| `tools/mkpak_lostwsga.py`, `tools/pack_lostwsga.cpp` | Check the ROMs and pack them |
| `data/` | What the translators are told: where code begins, idle loops, and which routines take the most time |
| `machine/lostwsga/m3.cpp`, `ppc.h` | The Model 3 board: memory, interrupts, devices |
| `machine/lostwsga/r3d.cpp` | Walks the Real3D's scene each frame into a list of models, and unpacks its textures |
| `machine/lostwsga/draw.cpp` | Makes models into display lists and textures into the Wii's own formats, once each |
| `machine/lostwsga/tiles.cpp` | The flat layers: score, text, menus |
| `machine/lostwsga/lw_ahead.cpp`, `lw_ahead_list.cpp` | Makes models and textures before the stage shows them, in the time each frame leaves over |
| `machine/lostwsga/lw_store.cpp` | Reads the packed ROMs from the card as the game goes |
| `machine/lostwsga/lw_sound.cpp`, `lw_68k.cpp` | The sound board |
| `wii/gx_lostwsga.cpp` | Draws it all with the Wii's graphics chip: lights, fog, depth, textures |
| `wii/main_lostwsga.cpp` | Start-up, controls, timing, log |

The files in `machine/` have no Wii code in them, so they are the ones to read for other ports.

## Things that cost us time

* **The Real3D's textures come in two parts.** The game uploads the full size first and the smaller copies later, on their own. Anything made from a texture between the two has black smaller copies, which looks just like broken lighting.
* **GX needs a colour channel or a texture coordinate.** With neither switched on, what it draws is undefined. It looked right most of the time, and then models collapsed into spikes.
* **A cut to a new place can want thirty new models in one frame.** Making them ahead of time, in a recorded order, took the worst stall from about 0.4 seconds to under 0.1.
* **The effects programs are the sound's biggest cost.** Building their constants into the code saved a third of the instructions.

## Known limits

* Only this one ROM set works.
* The first frame or two of some scenes can still be late while models are read from the card.

## Credits

* **[Supermodel](https://github.com/trzy/Supermodel)** (GPL-3.0): Bart Trzynadlowski, Nik Henson, Ian Curtis, Harry Tuttle, Spindizzi and others. What the Model 3's memory, its Real3D graphics chip, its sound board and its gun board do.
* **MAME** (BSD-3-Clause): `model3.cpp` and `model3_v.cpp` by R. Belmont and Ville Linde, `scsp.cpp` and `scspdsp.cpp` by ElSemi and R. Belmont, and `eepromser.cpp`.
* **snicolast**, LostWorldNative (MIT): descriptions of this game's memory, the Real3D and the sound board.
* **sp00nznet**, model3recomp (MIT): how the board starts, and what it waits for.
* **mr-finster**, vf2-recomp (MIT), and **RetroValou**, **Ben Templeman** and contributors, sega-model2-recomp-psvita (BSD-3-Clause): the sound chip.
* **Tommy McLeroy**, spelunkomp and [cps2recomp](https://github.com/tmcleroy/cps2recomp) (GPL-3.0-only): the 68000 and its translator.
* **Yann Collet**, LZ4: the block format the ROMs are packed in. The packer and unpacker are our own.
* **devkitPro**: devkitPPC, libogc and libfat.
* **fail0verflow**, [The Homebrew Channel](https://github.com/fail0verflow/hbc) (GPL-2.0-or-later): the tools the Wii Menu channel's layout was made with, its empty ticket and title data, and its start-up code.
* Inside the app: **[Zig](https://ziglang.org)** (MIT), with parts of LLVM and musl, as the compiler; **[Python](https://www.python.org)** and Tcl/Tk, as built by [python-build-standalone](https://github.com/astral-sh/python-build-standalone); **[tkinterdnd2](https://github.com/Eliav2/tkinterdnd2)** (MIT) for dropping files on the window. Each comes with its own licence.

The code is GPL-3.0-only, see `LICENSE`. The notices of the other projects are in `LICENSES/`. Put together with AI help.

The Lost World: Jurassic Park belongs to its owners. This project is not connected with or endorsed by SEGA, Universal or Amblin.
