// SPDX-License-Identifier: GPL-3.0-only
// The Lost World's picture drawn by the Wii's GX (gx_lostwsga.cpp).
#pragma once
#include "../machine/lostwsga/draw.h"
#include "../machine/lostwsga/tiles.h"

#include <new>
// A large piece from the bigger of the Wii's two memories (the game's program fills most of the other); null: there is none
inline void *BigMem(size_t n) {
    void *p = ::operator new(n + 32, std::nothrow);
    return p ? reinterpret_cast<void *>((reinterpret_cast<uintptr_t>(p) + 31) & ~uintptr_t(31)) : nullptr;
}
bool GxLwInit(Tiles &t);                                       // false: no memory
void GxLwFormats();                                            // (once GX itself is started)
// into the frame buffer in the chip; two: half its lines, for 240; in: so many lines left dark above and below
void GxLwDraw(R3d &s, Draw &d, Tiles &t, int width, int height, bool two, int in);
void GxLwMark(float x, float y, int player, int width, int height, int in); // where a gun points (of 496 x 384)
void GxLwNote(int which, int width, int height); // the words about unlimited ammunition: 0 off, 1 on
extern unsigned g_gxBatches, g_gxStates; // (counted)
