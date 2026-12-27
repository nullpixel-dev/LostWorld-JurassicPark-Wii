// The Model 3 board (The Lost World), its PowerPC 603e's program translated ahead of time.  SPDX-License-Identifier: GPL-3.0-only
// Facts about the board: Supermodel (GPL-3.0; Bart Trzynadlowski, Nik Henson and others), MAME's model3.cpp (BSD-3-Clause; R. Belmont, Ville
// Linde), sp00nznet's model3recomp (MIT) and snicolast's LostWorldNative (MIT).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
#define FI inline __attribute__((always_inline))
#define COLD __attribute__((noinline, cold))
// Memory as the board has it: high byte first, which is the Wii's own way
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static FI u32 B32(const void *p) { return *(const u32 *)p; }
static FI u32 B16(const void *p) { return *(const u16 *)p; }
static FI void P32(void *p, u32 v) { *(u32 *)p = v; }
static FI void P16(void *p, u32 v) { *(u16 *)p = (u16)v; }
#else
static FI u32 B32(const void *p) { u32 v; memcpy(&v, p, 4); return __builtin_bswap32(v); }
static FI u32 B16(const void *p) { u16 v; memcpy(&v, p, 2); return __builtin_bswap16(v); }
static FI void P32(void *p, u32 v) { v = __builtin_bswap32(v); memcpy(p, &v, 4); }
static FI void P16(void *p, u32 v) { u16 w = __builtin_bswap16((u16)v); memcpy(p, &w, 2); }
#endif
static FI float F32(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static FI u32 U32(float f) { u32 v; memcpy(&v, &f, 4); return v; }
struct Cpu {
    u32 r[32]; double f[32]; u32 lr, ctr; s32 ic; // (ic: cycles left before the next event)
    u32 ca, msr, fpscr, srr0, srr1, sprg[4], sr[16], spr[1024]; u8 cr[8]; // (cr: 8 less, 4 greater, 2 equal, 1 overflow)
};
enum { kGunX = 400, kGunY = 272 }; // (the works' own calibration of the guns; a step is a dot, but for a fiftieth: 248 + 0.9797 x, 192 + 0.9957 y)
typedef u32 (*Fn)(Cpu &c, u32 pc); // runs from pc; returns where the program went
enum { kRam = 0x200000, kCullLo = 0x140000, kCullHi = 0x40000, kPoly = 0x100000 }; // (as much of the board's memories as the game ever uses: of 8 MB, 4, 1 and 4)
struct Machine {
    Cpu c; u8 *ram;                                       // kRam (and a few words further up: m3.cpp)
    u8 *cullLo, *cullHi, *poly, *tile, *backup;           // kCullLo, kCullHi, kPoly, 1 MB + 128 KB, 128 KB
    const u8 *crom; const u8 *(*piece)(u32 at);           // the program's ROM (2 MB); 64 KB of the 64 MB behind it
    u32 tileReg[64], bank, bankReg;
    u64 now, sliceEnd, frameEnd; u32 frame; s64 decAt; bool decOn; u64 sendAt; u8 sendCtl;
    u8 irqOn, irqs; bool ping, flushed, drawn;
    u8 in0, in1, in2, adc[8], adcAt, ioBank, fifo1, fifo2, gunReg; bool off[2]; u16 gunX[2], gunY[2]; // (the players' buttons; the guns: off the screen; where they point: kGunX, kGunY is the middle, down is more)
    u16 eeprom[64];
    u8 scsi[0x40]; u32 pci;
    void (*onSound)(u8 b); void (*onVblank)(); void (*onTexture)(u32 at, u32 header, const u8 *from); // (texels: null: from ROM or polygon memory, by word)
    void (*polyWrite)(u32 at) = [](u32) {};               // (told of each write to polygon memory)
    void (*tileWrite)(u32 at) = [](u32) {};               // (.. and to the flat layers')
    u32 missing; u64 slow; u32 beyond;                    // (beyond: writes to memory that is not kept)
    u32 fifoN; u8 *fifo; u32 port[4], portN;
    void Reset(); void RunFrame();
};
extern Machine g_m;
extern const Fn g_fns[]; extern const u32 g_ramCode, g_romCode, g_romCodeEnd; extern const u16 g_fnPage[], g_fnOf[][64], g_fnRom[];
static FI u32 FnAt(u32 pc) { return pc < g_ramCode ? g_fnOf[g_fnPage[pc >> 8]][pc >> 2 & 63] : pc - g_romCode < g_romCodeEnd - g_romCode ? g_fnRom[(pc - g_romCode) >> 2] : 0; }
COLD u32 Missing(Cpu &c, u32 pc);
static FI u32 CallTo(Cpu &c, u32 t) { const u32 n = FnAt(t); return n ? g_fns[n](c, t) : t; }
COLD u32 SlowR(u32 a, int n); COLD void SlowW(u32 a, u32 v, int n);
static FI u32 R32(u32 a) { return a < kRam ? B32(g_m.ram + a) : SlowR(a, 4); }
static FI u32 R16(u32 a) { return a < kRam ? B16(g_m.ram + a) : SlowR(a, 2); }
static FI u32 R8(u32 a) { return a < kRam ? g_m.ram[a] : SlowR(a, 1); }
static FI void W32(u32 a, u32 v) { if (a < kRam) P32(g_m.ram + a, v); else SlowW(a, v, 4); }
static FI void W16(u32 a, u32 v) { if (a < kRam) P16(g_m.ram + a, v); else SlowW(a, v & 0xffff, 2); }
static FI void W8(u32 a, u32 v) { if (a < kRam) g_m.ram[a] = (u8)v; else SlowW(a, v & 0xff, 1); }
static FI u32 RB32(u32 a) { return __builtin_bswap32(R32(a)); }
static FI u32 RB16(u32 a) { return __builtin_bswap16((u16)R16(a)); }
static FI void WB32(u32 a, u32 v) { W32(a, __builtin_bswap32(v)); }
static FI void WB16(u32 a, u32 v) { W16(a, __builtin_bswap16((u16)v)); }
static FI double Lfs(u32 a) { return a < kRam && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ ? (double)*(const float *)(g_m.ram + a) : (double)F32(R32(a)); }
static FI void Stfs(u32 a, double v) { W32(a, U32((float)v)); }
static FI double Lfd(u32 a) { u64 q = (u64)R32(a) << 32 | R32(a + 4); double d; memcpy(&d, &q, 8); return d; }
static FI void Stfd(u32 a, double v) { u64 q; memcpy(&q, &v, 8); W32(a, (u32)(q >> 32)); W32(a + 4, (u32)q); }
static FI void Stfiw(u32 a, double v) { u64 q; memcpy(&q, &v, 8); W32(a, (u32)q); }
void Lmw(Cpu &c, u32 a, int d); void Stmw(Cpu &c, u32 a, int d); void Dcbz(u32 a); void Lswi(Cpu &c, u32 a, int d, int n, int st); void Lswx(Cpu &c, u32 a, int d, int n, int st);
static FI u8 CmpS(u32 a, s32 b) { return (s32)a < b ? 8 : (s32)a > b ? 4 : 2; }
static FI u8 CmpU(u32 a, u32 b) { return a < b ? 8 : a > b ? 4 : 2; }
static FI u8 CmpF(double a, double b) { return a < b ? 8 : a > b ? 4 : a == b ? 2 : 1; }
static FI u32 Rotl(u32 v, u32 n) { return n ? v << n | v >> (32 - n) : v; }
static FI u32 Clz(u32 v) { return v ? __builtin_clz(v) : 32; }
static FI u32 DivS(u32 a, u32 b) { return !b || (a == 0x80000000u && b == ~0u) ? ((s32)a < 0 ? ~0u : 0) : (u32)((s32)a / (s32)b); }
static FI double Sgl(double v) { return (double)(float)v; }
#ifdef __powerpc__
static FI double Madd(double a, double c, double b) { double d; __asm__("fmadds %0,%1,%2,%3" : "=d"(d) : "d"(a), "d"(c), "d"(b)); return d; }
static FI double Msub(double a, double c, double b) { double d; __asm__("fmsubs %0,%1,%2,%3" : "=d"(d) : "d"(a), "d"(c), "d"(b)); return d; }
#else
static FI double Madd(double a, double c, double b) { return (double)(float)__builtin_fma(a, c, b); }
static FI double Msub(double a, double c, double b) { return (double)(float)__builtin_fma(a, c, -b); }
#endif
static FI double Fres(double b) { return (double)(1.0f / (float)b); }
static FI double Frsqrte(double b) { return 1.0 / std::sqrt(b); }
static FI double FromInt(u32 v) { u64 q = 0xfff8000000000000ull | v; double d; memcpy(&d, &q, 8); return d; }
static FI u32 ToIntZ(double v) { return v != v ? 0x80000000u : v >= 2147483647.0 ? 0x7fffffffu : v <= -2147483648.0 ? 0x80000000u : (u32)(s32)v; }
u32 ToInt(Cpu &c, double v); void SetFpscr(Cpu &c, double v, u32 m);
static FI void CrF(Cpu &c) { c.cr[1] = c.fpscr >> 28; }
u32 GetCr(Cpu &c); void SetCr(Cpu &c, u32 v, u32 m); u32 GetSpr(Cpu &c, u32 n); void SetSpr(Cpu &c, u32 n, u32 v); bool Trap(u32 to, u32 a, u32 b);
s32 CheckLater(Cpu &c); // (interrupts may be allowed now: to the end of this slice at once, if one waits)
