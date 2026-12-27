// (tiles.h)  SPDX-License-Identifier: GPL-3.0-only
#include "tiles.h"
static inline u32 T(u32 a) { return __builtin_bswap32(B32(g_m.tile + a)); }
void Tiles::Written(u32 a) {
    if (a >= 0xf6000 && a < 0xf8000) m_lines = true;
    if (a >= 0x100000) { const u32 i = (a - 0x100000) >> 2, w = T(a & ~3u), c = w & 0x8000 ? 0 : 0x8000 | (w & 31) << 10 | (w & 0x3e0) | (w >> 10 & 31); if (m_col[i] != c) m_col[i] = c, m_pal[i >> 4] = m_now, m_any = true; }
    else if (a >= 0xf8000) m_rows[(a - 0xf8000) >> 13] |= 1ull << ((a - 0xf8000) >> 7 & 63);
    else if (a < 0xf6000) m_pat[a >> 5] = m_now, m_any = true;
}
void Tiles::Cell(int L, int k, u32 e, bool four) {
    u16 *d = map[L] + ((k >> 6) * 2 * 128 + (k & 63) * 2) * 16; painted++; // (its upper two blocks; the lower two a row of 128 further)
    if (e == kGap || e == kSlat) { // the shutter between two scenes: its slats are a chequer of single dots, half to be seen through, which no longer looks so on a TV that is not as wide as it. Here it is a solid one
        const u16 k = m_col[0x201], c = e == kGap ? 0x8000 : (u16)(0x8000 | (k >> 11 & 15) << 10 | (k >> 6 & 15) << 5 | (k >> 1 & 15)); for (int b = 0; b < 2; b++) for (int i = 0; i < 32; i++) P16(d + b * 128 * 16 + i, c); return;
    }
    for (int y = 0; y < 8; y++) {
        u16 *q = d + (y >> 2) * 128 * 16 + (y & 3) * 4, c[8];
        if (four) { const u32 w = T(((e & 0x3fff) << 1 | e >> 15) * 32 + y * 4); const u16 *p = m_col + (e & 0x7ff0); for (int x = 0; x < 8; x++) c[x] = p[w >> (7 - x) * 4 & 15]; }
        else { const u16 *p = m_col + (e & 0x7f00); const u32 at = (e & 0x3fff) * 64 + y * 8, w = T(at), v = T(at + 4); for (int x = 0; x < 4; x++) c[x] = p[w >> (3 - x) * 8 & 255], c[x + 4] = p[v >> (3 - x) * 8 & 255]; }
        for (int x = 0; x < 4; x++) P16(q + x, c[x]), P16(q + 16 + x, c[x + 4]);
    }
}
void Tiles::Build() {
    const u32 r20 = g_m.tileReg[8], now[7] = {r20, g_m.tileReg[0x10], g_m.tileReg[0x11], g_m.tileReg[0x18], g_m.tileReg[0x19], g_m.tileReg[0x1a], g_m.tileReg[0x1b]};
    const bool lines = m_lines || memcmp(now, m_was, sizeof now); memcpy(m_was, now, sizeof now); m_lines = false; if (lines) n[0] = n[1] = 0; // (which part of which layer each line shows: only looked at anew when it was written to)
    static const u8 order[4] = {2, 3, 0, 1};
    for (int o = 0; o < 4; o++) {
        const int L = order[o]; const u32 r = g_m.tileReg[0x18 + L]; if (!(r >> 31)) { m_shown[L] = false; continue; } const bool four = r20 >> (12 + L) & 1; const int top = r20 >> (8 + L) & 1; const u32 co = g_m.tileReg[L < 2 ? 0x10 : 0x11]; for (int i = 0; i < 3; i++) add[L][i] = 2 * (s8)(co >> 8 * i);
        bool ch = false; if (m_four[L] != four) memset(m_when[L], 0, sizeof m_when[L]), m_four[L] = four, m_shown[L] = false; const u64 rows = m_any || !m_shown[L] ? ~0ull : L == 1 ? m_rows[L] | m_rows[L] << 1 : m_rows[L]; const bool mesh = L == 1 && four && T(0x8060) == 0x10101010 && T(0x8064) == 0x01010101; m_shown[L] = true; m_rows[L] = 0;
        for (int k = 0; k < 4096; k += 2) {
            if (!(rows >> (k >> 6) & 1)) { k += 62; continue; }
            const u32 w = T(0xf8000 + 0x2000 * L + (k >> 1) * 4);
            for (int h = 0; h < 2; h++) {
                u32 e = h ? w & 0xffff : w >> 16; if (mesh) { if (e == 0x8201) e = kSlat; else if (!e && k & 64) { const u32 up = T(0xf8000 + 0x2000 * L + ((k - 64) >> 1) * 4); if ((h ? up & 0xffff : up >> 16) == 0x8201) e = kGap; } }
                const u32 when = m_when[L][k + h]; bool old = m_cell[L][k + h] != e;
                if (!old) { if (e >= kGap) old = m_pal[0x20] >= when; else if (four) { const u32 p = (e & 0x3fff) << 1 | e >> 15; old = m_pat[p] >= when || m_pal[(e & 0x7ff0) >> 4] >= when; } else { const u32 p = (e & 0x3fff) << 1; old = m_pat[p & 32767] >= when || m_pat[(p + 1) & 32767] >= when; for (int i = 0; i < 16 && !old; i++) old = m_pal[((e & 0x7f00) >> 4) + i] >= when; } }
                if (old) { m_cell[L][k + h] = e; m_when[L][k + h] = m_now + 1; Cell(L, k + h, e, four); ch = true; }
            }
        }
        if (ch && flush) flush(map[L], 512 * 512 * 2);
        if (!lines) continue;
        // where it shows: lines alike go together
        const int ys = r >> 16 & 511; int y = 0;
        auto Mask = [&](int y) { return T(0xf7000 + 4 * y) >> (L < 2 ? 16 : 0) & 0xffff; }; auto Xs = [&](int y) { if (!(r & 0x8000)) return r & 511; const u32 w = T(0xf6000 + 0x400 * L + (y >> 1) * 4); return (y & 1 ? w : w >> 16) & 511; };
        while (y < 384) {
            const u32 m = Mask(y), x0 = Xs(y); int e = y + 1; while (e < 384 && Mask(e) == m && Xs(e) == x0) e++;
            for (int c = 0; c < 16;) { const bool on = (int)(m >> (15 - c) & 1) == !(L & 1); int d = c + 1; while (d < 16 && ((int)(m >> (15 - d) & 1) == !(L & 1)) == on) d++;
                if (on && n[top] < 3000) { const int x = c * 32, w = (d * 32 > 496 ? 496 : d * 32) - x; if (w > 0) strips[top][n[top]++] = {(s16)x, (s16)y, (s16)w, (s16)(e - y), (u16)((x + x0) & 511), (u16)((y + ys) & 511), (u8)L}; } c = d; }
            y = e;
        }
    }
    m_now += 2; m_any = false;
}
