// SPDX-License-Identifier: GPL-3.0-only
// The board's processor, an instruction at a time, straight from the player's own ROMs: for the one picture the channel shows (grab.cpp). It does what
// tools/recomp_ppc_lostwsga.py writes for each instruction; the game on the Wii does not use it.
#include "ppc.h"
#include "interp.h"
Special g_special[256]; int g_specials;
static u8 g_page[0x2000]; // (which 256 bytes of memory have a special one)
void AddSpecial(u32 at, u32 was, u32 now, bool idle) { if (g_specials < 256) g_special[g_specials++] = {at, was, now, idle}; g_page[at >> 8 & 0x1fff] = 1; }
static FI u32 Mask(u32 mb, u32 me) { return mb <= me ? (~0u >> mb) & (~0u << (31 - me)) : (~0u >> mb) | (~0u << (31 - me)); }
static FI u32 Bit(Cpu &c, u32 n) { return c.cr[n >> 2] >> (3 - (n & 3)) & 1; }
static u32 Bad(Cpu &c, u32 pc) { return Missing(c, pc); }
u32 Interp(Cpu &c, u32 pc) {
    u32 *const r = c.r; double *const f = c.f;
    while (c.ic > 0) {
        u32 w; if (pc < kRam) w = B32(g_m.ram + pc); else if (pc >= 0xffe00000) w = B32(g_m.crom + (pc - 0xffe00000)); else return Bad(c, pc);
        bool idle = false; if (pc < kRam && g_page[pc >> 8]) for (int i = 0; i < g_specials; i++) if (g_special[i].at == pc) { if (g_special[i].idle) idle = true; else if (w == g_special[i].was) w = g_special[i].now; }
        c.ic--; const u32 o = w >> 26, D = w >> 21 & 31, A = w >> 16 & 31, B = w >> 11 & 31, C = w >> 6 & 31, x = w >> 1 & 0x3ff, ui = w & 0xffff, im = (u32)(s32)(s16)w, a0 = A ? r[A] : 0; u32 next = pc + 4;
#define REC(v) do { if (w & 1) c.cr[0] = CmpS(v, 0); } while (0)
        switch (o) {
        case 3: if (Trap(D, r[A], im)) return Bad(c, pc); break;
        case 7: r[D] = r[A] * im; break;
        case 8: { const u32 v = r[A]; r[D] = im - v; c.ca = im >= v; } break;
        case 10: c.cr[D >> 2] = CmpU(r[A], ui); break;
        case 11: c.cr[D >> 2] = CmpS(r[A], (s32)im); break;
        case 12: case 13: { const u32 v = r[A]; r[D] = v + im; c.ca = im ? r[D] < v : 0; if (o == 13) c.cr[0] = CmpS(r[D], 0); } break;
        case 14: r[D] = a0 + im; break;
        case 15: r[D] = a0 + (ui << 16); break;
        case 16: {
            bool go = true; if (!(D & 4)) { c.ctr--; go = D & 2 ? c.ctr == 0 : c.ctr != 0; } if (!(D & 16)) go = go && Bit(c, A) == (D >> 3 & 1);
            if (go) { next = (w & 2 ? 0 : pc) + (u32)(s32)(s16)(w & 0xfffc); if (idle && c.ic > 0) c.ic = 0; if (w & 1) c.lr = pc + 4; } } break;
        case 18: next = (w & 2 ? 0 : pc) + (u32)((s32)((w & 0x3fffffc) << 6) >> 6); if (idle && c.ic > 0) c.ic = 0; if (w & 1) c.lr = pc + 4; break;
        case 19: switch (x) {
            case 0: c.cr[D >> 2] = c.cr[A >> 2]; break; case 150: break;
            case 16: case 528: {
                bool go = true; if (!(D & 4)) { c.ctr--; go = D & 2 ? c.ctr == 0 : c.ctr != 0; } if (!(D & 16)) go = go && Bit(c, A) == (D >> 3 & 1);
                if (go) { next = (x == 16 ? c.lr : c.ctr) & ~3u; if (w & 1) c.lr = pc + 4; } } break;
            case 50: c.msr = c.srr1; c.ic -= CheckLater(c); next = c.srr0 & ~3u; break;
            case 257: case 449: case 193: case 33: case 225: case 289: case 129: case 417: {
                const u32 p = Bit(c, A), q = Bit(c, B); const u32 v = x == 257 ? p & q : x == 449 ? p | q : x == 193 ? p ^ q : x == 33 ? !(p | q) : x == 225 ? !(p & q) : x == 289 ? !(p ^ q) : x == 129 ? p & !q : p | !q;
                c.cr[D >> 2] = (c.cr[D >> 2] & (15 ^ 8 >> (D & 3))) | v << (3 - (D & 3)); } break;
            default: return Bad(c, pc); } break;
        case 20: { const u32 m = Mask(C, w >> 1 & 31); r[A] = (Rotl(r[D], B) & m) | (r[A] & ~m); REC(r[A]); } break;
        case 21: r[A] = Rotl(r[D], B) & Mask(C, w >> 1 & 31); REC(r[A]); break;
        case 23: r[A] = Rotl(r[D], r[B] & 31) & Mask(C, w >> 1 & 31); REC(r[A]); break;
        case 24: r[A] = r[D] | ui; break; case 25: r[A] = r[D] | ui << 16; break; case 26: r[A] = r[D] ^ ui; break; case 27: r[A] = r[D] ^ ui << 16; break;
        case 28: r[A] = r[D] & ui; c.cr[0] = CmpS(r[A], 0); break; case 29: r[A] = r[D] & ui << 16; c.cr[0] = CmpS(r[A], 0); break;
        case 32: r[D] = R32(a0 + im); break; case 34: r[D] = R8(a0 + im); break; case 40: r[D] = R16(a0 + im); break; case 42: r[D] = (u32)(s16)R16(a0 + im); break;
        case 36: W32(a0 + im, r[D]); break; case 38: W8(a0 + im, r[D]); break; case 44: W16(a0 + im, r[D]); break;
#define UP(load) { const u32 e = a0 + im; load; r[A] = e; } break
#define UL(load) { const u32 e = a0 + im; r[D] = load; if (A != D) r[A] = e; } break
        case 33: UL(R32(e)); case 35: UL(R8(e)); case 41: UL(R16(e)); case 43: UL((u32)(s16)R16(e));
        case 37: UP(W32(e, r[D])); case 39: UP(W8(e, r[D])); case 45: UP(W16(e, r[D]));
        case 46: Lmw(c, a0 + im, D); break; case 47: Stmw(c, a0 + im, D); break;
        case 48: f[D] = Lfs(a0 + im); break; case 50: f[D] = Lfd(a0 + im); break; case 52: Stfs(a0 + im, f[D]); break; case 54: Stfd(a0 + im, f[D]); break;
        case 49: UP(f[D] = Lfs(e)); case 51: UP(f[D] = Lfd(e)); case 53: UP(Stfs(e, f[D])); case 55: UP(Stfd(e, f[D]));
        case 31: {
            const u32 E = a0 + r[B], p = r[A], q = r[B];
            switch (x) {
            case 0: c.cr[D >> 2] = CmpS(p, (s32)q); break; case 32: c.cr[D >> 2] = CmpU(p, q); break; case 4: if (Trap(D, p, q)) return Bad(c, pc); break;
            case 19: r[D] = GetCr(c); break; case 83: r[D] = c.msr; break; case 144: SetCr(c, r[D], w >> 12 & 255); break; case 512: c.cr[D >> 2] = c.ca << 1; c.ca = 0; break;
            case 54: case 86: case 278: case 246: case 470: case 982: case 598: case 854: case 306: case 566: case 978: case 1010: case 758: case 242: break;
            case 1014: Dcbz(E); break; case 210: c.sr[A & 15] = r[D]; break; case 595: r[D] = c.sr[A & 15]; break; case 659: r[D] = 0; break;
            case 146: c.msr = r[D]; c.ic -= CheckLater(c); break;
            case 339: case 371: r[D] = GetSpr(c, A | (w >> 6 & 0x3e0)); break;
            case 467: { const u32 n = A | (w >> 6 & 0x3e0); if (n == 8) c.lr = r[D]; else if (n == 9) c.ctr = r[D]; else SetSpr(c, n, r[D]); } break;
            case 28: r[A] = r[D] & q; REC(r[A]); break; case 60: r[A] = r[D] & ~q; REC(r[A]); break; case 124: r[A] = ~(r[D] | q); REC(r[A]); break; case 284: r[A] = ~(r[D] ^ q); REC(r[A]); break;
            case 316: r[A] = r[D] ^ q; REC(r[A]); break; case 412: r[A] = r[D] | ~q; REC(r[A]); break; case 444: r[A] = r[D] | q; REC(r[A]); break; case 476: r[A] = ~(r[D] & q); REC(r[A]); break;
            case 26: r[A] = Clz(r[D]); REC(r[A]); break; case 922: r[A] = (u32)(s16)r[D]; REC(r[A]); break; case 954: r[A] = (u32)(s8)r[D]; REC(r[A]); break;
            case 24: r[A] = q & 32 ? 0 : r[D] << (q & 31); REC(r[A]); break; case 536: r[A] = q & 32 ? 0 : r[D] >> (q & 31); REC(r[A]); break;
            case 824: { const s32 v = (s32)r[D]; r[A] = (u32)(v >> B); c.ca = v < 0 && v & ((1u << B) - 1); REC(r[A]); } break;
            case 792: { const s32 v = (s32)r[D]; const u32 n = q & 63; r[A] = (u32)(v >> (n > 31 ? 31 : n)); c.ca = v < 0 && (n > 31 || v & ((1u << n) - 1)); REC(r[A]); } break;
            case 23: case 20: r[D] = R32(E); break; case 87: r[D] = R8(E); break; case 279: r[D] = R16(E); break; case 343: r[D] = (u32)(s16)R16(E); break; case 534: r[D] = RB32(E); break; case 790: r[D] = RB16(E); break;
            case 151: W32(E, r[D]); break; case 215: W8(E, r[D]); break; case 407: W16(E, r[D]); break; case 662: WB32(E, r[D]); break; case 918: WB16(E, r[D]); break; case 150: W32(E, r[D]); c.cr[0] = 2; break;
            case 55: r[D] = R32(E); if (A != D) r[A] = E; break; case 119: r[D] = R8(E); if (A != D) r[A] = E; break; case 311: r[D] = R16(E); if (A != D) r[A] = E; break; case 375: r[D] = (u32)(s16)R16(E); if (A != D) r[A] = E; break;
            case 183: W32(E, r[D]); r[A] = E; break; case 247: W8(E, r[D]); r[A] = E; break; case 439: W16(E, r[D]); r[A] = E; break;
            case 535: f[D] = Lfs(E); break; case 567: f[D] = Lfs(E); r[A] = E; break; case 599: f[D] = Lfd(E); break; case 631: f[D] = Lfd(E); r[A] = E; break;
            case 663: Stfs(E, f[D]); break; case 695: Stfs(E, f[D]); r[A] = E; break; case 727: Stfd(E, f[D]); break; case 759: Stfd(E, f[D]); r[A] = E; break; case 983: Stfiw(E, f[D]); break;
            case 597: Lswi(c, a0, D, B, 0); break; case 725: Lswi(c, a0, D, B, 1); break; case 533: Lswx(c, E, D, 0, 0); break; case 661: Lswx(c, E, D, 0, 1); break;
            default: switch (x & 0x1ff) {
                case 266: r[D] = p + q; break; case 40: r[D] = q - p; break; case 235: r[D] = p * q; break; case 104: r[D] = 0u - p; break;
                case 75: r[D] = (u32)((s64)(s32)p * (s32)q >> 32); break; case 11: r[D] = (u32)((u64)p * q >> 32); break; case 459: r[D] = q ? p / q : 0; break; case 491: r[D] = DivS(p, q); break;
                case 10: r[D] = p + q; c.ca = r[D] < p; break; case 8: r[D] = q - p; c.ca = q >= p; break;
                case 138: { const u64 v = (u64)p + q + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break; case 136: { const u64 v = (u64)(u32)~p + q + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break;
                case 202: { const u64 v = (u64)p + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break; case 234: { const u64 v = (u64)p + 0xffffffffu + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break;
                case 200: { const u64 v = (u64)(u32)~p + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break; case 232: { const u64 v = (u64)(u32)~p + 0xffffffffu + c.ca; r[D] = (u32)v; c.ca = (u32)(v >> 32); } break;
                default: return Bad(c, pc); } REC(r[D]); }
            } break;
        case 59: {
            const double a = f[A], b = f[B], m = f[C]; double v;
            switch (x & 31) { case 18: v = Sgl(a / b); break; case 20: v = Sgl(a - b); break; case 21: v = Sgl(a + b); break; case 24: v = Fres(b); break; case 25: v = Sgl(a * m); break; case 28: v = Msub(a, m, b); break; case 29: v = Madd(a, m, b); break; case 30: v = -Msub(a, m, b); break; case 31: v = -Madd(a, m, b); break; default: return Bad(c, pc); }
            f[D] = v; if (w & 1) CrF(c); } break;
        case 63: {
            const double a = f[A], b = f[B], m = f[C];
            switch (x) {
            case 0: case 32: c.cr[D >> 2] = CmpF(a, b); break;
            case 12: f[D] = (double)(float)b; goto rc; case 14: f[D] = FromInt(ToInt(c, b)); goto rc; case 15: f[D] = FromInt(ToIntZ(b)); goto rc; case 40: f[D] = -b; goto rc; case 72: f[D] = b; goto rc; case 136: f[D] = -std::fabs(b); goto rc; case 264: f[D] = std::fabs(b); goto rc;
            case 583: f[D] = FromInt(c.fpscr); goto rc; case 711: SetFpscr(c, b, w >> 17 & 255); goto rc; case 38: c.fpscr |= 0x80000000u >> D; goto rc; case 70: c.fpscr &= ~(0x80000000u >> D); goto rc;
            case 134: { const int s = 28 - (D >> 2) * 4; c.fpscr = (c.fpscr & ~(15u << s)) | (w >> 12 & 15) << s; } goto rc; case 64: c.cr[D >> 2] = c.fpscr >> (28 - (A >> 2) * 4) & 15; goto rc;
            default: switch (x & 31) { case 18: f[D] = a / b; break; case 20: f[D] = a - b; break; case 21: f[D] = a + b; break; case 25: f[D] = a * m; break; case 23: f[D] = a >= 0 ? m : b; break; case 26: f[D] = Frsqrte(b); break;
                case 28: f[D] = __builtin_fma(a, m, -b); break; case 29: f[D] = __builtin_fma(a, m, b); break; case 30: f[D] = -__builtin_fma(a, m, -b); break; case 31: f[D] = -__builtin_fma(a, m, b); break; default: return Bad(c, pc); }
            rc: if (w & 1) CrF(c); } } break;
        default: return Bad(c, pc);
        }
        pc = next;
    }
    return pc;
}
