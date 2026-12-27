// The four flat layers: each kept painted as one 512 x 512 texture of the Wii's, of which only the cells that changed are painted again.
// SPDX-License-Identifier: GPL-3.0-only      (what its memory means: Supermodel's TileGen.cpp, GPL-3.0, and MAME's model3_v.cpp, BSD-3-Clause)
#pragma once
#include "ppc.h"
struct Strip { s16 x, y, w, h; u16 u, v; u8 layer; };
enum { kGap = 0x10000, kSlat = 0x10001 }; // (names of our own: tiles.cpp)
struct Tiles {
    u16 *map[4] = {};                                       // 512 x 512, RGB5A3, in the chip's 4 x 4 blocks
    Strip strips[2][3000]; int n[2] = {};                   // behind the 3D, and before it
    s16 add[4][3] = {};                                     // what is added to each layer's red, green and blue
    u32 painted = 0; void (*flush)(const void *p, u32 n) = nullptr;
    void Written(u32 at);                                   // (told of each write to its memory)
    void Build();
private:
    u32 m_now = 1, m_pat[32768] = {}, m_pal[2048] = {}, m_when[4][4096] = {}, m_seen = 0; u32 m_cell[4][4096] = {}; u16 m_col[32768] = {}; bool m_four[4] = {}, m_shown[4] = {}; bool m_any = true, m_lines = true; u32 m_was[7] = {}; u64 m_rows[4] = {}; // (any: a pattern or a colour was written; else only these rows' names)
    void Cell(int L, int k, u32 e, bool four);
};
