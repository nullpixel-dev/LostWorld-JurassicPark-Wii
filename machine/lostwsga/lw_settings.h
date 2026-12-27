// The board's settings, in its settings chip, as its own test menu would leave them.  SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ppc.h"
static inline u16 SettingsSum(const u8 *p, int n) { // (the game's own check of them)
    static u16 t[256]; if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 c = i << 8; for (int k = 0; k < 8; k++) c = c << 1 ^ (c & 0x8000 ? 0x1021 : 0); t[i] = (u16)c; }
    u32 r = 0xdebdeb00; while (n--) r = ((r ^ (u32)t[r >> 24] << 8) | *p++) << 8; r ^= (u32)t[r >> 24] << 8; return (u16)(r >> 8);
}
static inline void FirstSettings(u16 *ee, int country) { // free play; the game's text in English
    static const u8 k[72] = {'M', '3', 'S', 'E', 'G', 'A', 0, 0, 0xa3, 0x19, 1, 0x11, 0, 2, /* 0x121c */ 5, 1, 1, 1, 1, 1, 1, 1, 0, 0x1a, 0, 3, 1, 0, 2, 5, 4, 0x70, 1, 0, 1, 0, 0, 0,
        /* the guns, as they come from the works */ 0x90, 1, 0x10, 1, 0x90, 1, 0x10, 1, 118, 110, 213, 24, 207, 12, 123, 108, 222, 29, 199, 5};
    u8 b[128] = {}; memcpy(b, k, 58); b[24] = (u8)country; const u16 s = SettingsSum(b + 12, 58); b[6] = s >> 8; b[7] = (u8)s; for (int i = 0; i < 64; i++) ee[i] = (u16)(b[2 * i] << 8 | b[2 * i + 1]); ee[35] = 2;
}
