// SPDX-License-Identifier: GPL-3.0-only
// Where the Wii program and the game's own code (made on the player's computer, from the player's ROMs) meet. The program is built once, with room
// left in it (room.cpp); the game's code is put there later and starts with this
#pragma once
#include <cstdint>
struct Cpu; namespace spelunk { struct NativeCode; }
enum { kRoom = 0x940000 }; // (9.6 MB; the game needs 9.2)
struct GameHead {
    char magic[8];                                  // "LWGAME01"
    uint32_t (*const *fns)(Cpu &, uint32_t); const uint16_t *fnPage; const uint16_t (*fnOf)[64]; const uint16_t *fnRom;
    const uint32_t *ramCode, *romCode, *romCodeEnd; const spelunk::NativeCode *native;
    void (*dsp[2])(int, int *, int *, const int *const *, const uint16_t *, const uint16_t *, uint8_t *, uint32_t, uint32_t, uint32_t, int *const *);
    const uint16_t *dspSteps[2], *dspProg[2], *dspOuts[2];
    void (*const *start)(), (*const *startEnd)();   // (what has to run before the rest, if anything)
    uint32_t bytes;                                 // of the room, with what begins as nought
};
