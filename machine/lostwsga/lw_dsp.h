// What the translated effects program is written in.  SPDX-License-Identifier: GPL-3.0-only   (facts: MAME's scspdsp.cpp, BSD-3-Clause, ElSemi)
#pragma once
#include "ppc.h"
extern const u16 kDspSteps, kDspProg[], kDspOuts, kDspSteps2, kDspProg2[], kDspOuts2; // (its two programs)
void DspRun(int n, int *temp, int *mems, const int *const *mix, const u16 *coef, const u16 *madrs, u8 *ram, u32 rbp, u32 mask, u32 dec, int *const *out);
void DspRun2(int n, int *temp, int *mems, const int *const *mix, const u16 *coef, const u16 *madrs, u8 *ram, u32 rbp, u32 mask, u32 dec, int *const *out);
static inline int S24(int v) { return (int)((u32)v << 8) >> 8; }
static inline int Clamp24(int v) { if (__builtin_expect(((u32)v + 0x800000u) >> 24, 0)) v = v < 0 ? -0x800000 : 0x7fffff; return v; }
static inline int Add(int a, int b) { return (int)((u32)a + (u32)b); }
static inline int Neg(int a) { return (int)(0u - (u32)a); }
static inline int Coef(u16 c) { return (int)((u32)((s16)c >> 3) << 19) >> 7; }                // 13 bits, 12 up
static inline int Mul(int x, int y) { return (int)(((s64)(int)((u32)x << 8) * y) >> 32); }     // (one multiply: x is 24 bits)
// (a float of its own: sign, how far it is moved up (12: as far as 11, and small), 11 bits)
static inline u16 Pack(int v) { const u32 e = __builtin_clz(((u32)(v ^ (v << 1)) & 0xffffff) | 0x800) - 8, up = e - ((e + 4) >> 4); return (u16)(((u32)v << up >> 11 & 0x7ff) | ((u32)v >> 8 & 0x8000) | e << 11); }
struct Unpacked { struct { int base, shift; } e[32]; constexpr Unpacked() : e() { for (int i = 0; i < 32; i++) { const int sg = i >> 4, x = i & 15; e[i].base = x > 11 ? (sg ? -0x400000 : 0) : sg ? -0x800000 : 0x400000; e[i].shift = x > 11 ? 11 : x; } } };
inline constexpr Unpacked kUnpack;
static inline int Unpack(u32 v) { const auto &e = kUnpack.e[v >> 11]; return (e.base + (int)((v & 0x7ff) << 11)) >> e.shift; }
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static inline u16 Rd(u16 v) { return v; }
static inline void Wr(u16 &p, u16 v) { p = v; }
#else
static inline u16 Rd(u16 v) { return __builtin_bswap16(v); }
static inline void Wr(u16 &p, u16 v) { p = __builtin_bswap16(v); }
#endif
