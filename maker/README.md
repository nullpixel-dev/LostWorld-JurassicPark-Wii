# Lost World Maker

An app for Windows, Mac and Linux. It makes The Lost World for the Wii from your own arcade ROM and puts it on an SD card or USB stick. Nobody who uses it has to install a compiler.

## What it does

1. Checks the ROM: `lostwsga`, MAME's *The Lost World: Jurassic Park (Revision A)*, as a `.zip`, a `.7z` or a folder.
2. Packs the game's data, as `setup.sh` does.
3. Translates the game's programs into C++, with the same translators.
4. Compiles that for the Wii with a small compiler that comes with the app, and puts it into the ready-made Wii program.
5. Copies everything to the drive, and reads it back to be sure.
6. If you want a Wii Menu channel, plays the ROM up to its title screen, unseen, takes the picture, and builds the channel around it.

The app comes with no game code, no pictures from the game and no finished channel. Those are made on your computer, from your ROM.

## Build the app

You need devkitPro's `wii-dev` group with `DEVKITPPC` and `DEVKITPRO` set, Python 3, `curl`, `zip`, and an internet connection. It works on a Mac or on Linux.

```sh
sh maker/make.sh        # for this computer
sh maker/make.sh all    # the zips for every system
```

The first time, it downloads the compiler and Python for each system and checks their sums. The Mac app needs macOS 13 or newer.

## How it works

| File | What it does |
|---|---|
| `app/maker.py` | The window |
| `app/build.py` | All of the work. On its own: `build.py ROM FOLDER [nochannel]` |
| `app/sevenz.py` | Opens `.7z` files |
| `app/drives.py` | Finds SD cards and USB sticks |
| `app/link.py`, `app/head.cpp` | Put the game's code into the room left for it |
| `app/channel.py` | Builds the channel (a WAD) |
| `base/` | Splits the Wii program in two: a ready-made part, with empty room for the game's code. `split.h` is where the two meet |
| `base/starter.cpp` | What the channel runs. It finds the game on the card or stick and starts it |
| `grab/` | Plays the ROM on your computer with an interpreter and draws the title screen in software |
| `pack/` | Puts the app together for each system |
| `channel/` | How the channel's empty layout, its sound and its start-up code were made |

`ziglib.list` names the 761 files the compiler needs out of the 400 MB it comes with.

## Before you install the channel

A WAD that goes wrong can stop a Wii from starting. Set up Priiloader first, check that holding RESET as the Wii turns on opens it, and make a BootMii backup. The game also runs from the Homebrew Channel without it. The channel is not for the Wii U.
