// The Model 3 Step 1.5 board: memory, devices, time (ppc.h says whose facts these are).  SPDX-License-Identifier: GPL-3.0-only
#include "ppc.h"
Machine g_m;
#define M g_m
enum { kHz = 100000000, kFrame = 1738400, kLine = kFrame / 424, kTick = 6, kByte = 32000 }; // (kByte: a byte on the wire to the sound board) // (57.524 pictures a second; the time base: a quarter of the bus's 66 MHz)
u32 Missing(Cpu &c, u32 pc) { if (M.missing != pc) fprintf(stderr, "no translation at %x (from %x)\n", (unsigned)pc, (unsigned)c.lr); M.missing = pc ? pc : 1; c.ic = 0; return pc; }
void Lmw(Cpu &c, u32 a, int d) { for (; d < 32; d++, a += 4) c.r[d] = R32(a); }
void Stmw(Cpu &c, u32 a, int d) { for (; d < 32; d++, a += 4) W32(a, c.r[d]); }
void Dcbz(u32 a) { a &= ~31u; if (a < kRam) memset(M.ram + a, 0, 32); else for (int i = 0; i < 32; i += 4) W32(a + i, 0); }
void Lswi(Cpu &c, u32 a, int d, int n, int st) {
    if (!n) n = 32;
    for (int i = 0; i < n; i++, a++) { u32 &r = c.r[(d + i / 4) & 31]; const int s = 24 - 8 * (i & 3); if (st) W8(a, r >> s); else { if (!(i & 3)) r = 0; r |= R8(a) << s; } }
}
void Lswx(Cpu &c, u32 a, int d, int, int st) { const int n = c.spr[1] & 127; if (n) Lswi(c, a, d, n, st); }
u32 ToInt(Cpu &c, double v) { switch (c.fpscr & 3) { case 0: v = std::nearbyint(v); break; case 1: break; case 2: v = std::ceil(v); break; default: v = std::floor(v); } return ToIntZ(v); }
void SetFpscr(Cpu &c, double v, u32 m) { u64 q; memcpy(&q, &v, 8); for (int i = 0; i < 8; i++) if (m >> i & 1) c.fpscr = (c.fpscr & ~(15u << 4 * i)) | ((u32)q & 15u << 4 * i); }
u32 GetCr(Cpu &c) { u32 v = 0; for (int i = 0; i < 8; i++) v = v << 4 | c.cr[i]; return v; }
void SetCr(Cpu &c, u32 v, u32 m) { for (int i = 0; i < 8; i++) if (m >> (7 - i) & 1) c.cr[i] = v >> (28 - 4 * i) & 15; }
bool Trap(u32 to, u32 a, u32 b) { return (to & 16 && (s32)a < (s32)b) || (to & 8 && (s32)a > (s32)b) || (to & 4 && a == b) || (to & 2 && a < b) || (to & 1 && a > b); }
static u64 Now() { return M.sliceEnd - M.c.ic; }
static void Until(u64 t) { if (t < M.sliceEnd) { M.c.ic -= (s32)(M.sliceEnd - t); M.sliceEnd = t; } }
static bool Line() { return M.irqs & M.irqOn; }
s32 CheckLater(Cpu &c) { if (!(c.msr & 0x8000) || c.ic <= 0 || !(Line() || (M.decOn && (s64)Now() >= M.decAt))) return 0; const s32 n = c.ic; M.sliceEnd -= n; return n; }
u32 GetSpr(Cpu &c, u32 n) {
    switch (n) {
    case 1: return c.ca << 29 | (c.spr[1] & 0xdfffffff); case 8: return c.lr; case 9: return c.ctr; case 26: return c.srr0; case 27: return c.srr1;
    case 22: return (u32)((M.decAt - (s64)Now()) / kTick) - (M.decAt < (s64)Now());
    case 268: return (u32)(Now() / kTick); case 269: return (u32)(Now() / kTick >> 32);
    case 272: case 273: case 274: case 275: return c.sprg[n - 272]; case 287: return 0x00030302;
    }
    return c.spr[n];
}
void SetSpr(Cpu &c, u32 n, u32 v) {
    c.spr[n] = v;
    switch (n) {
    case 1: c.ca = v >> 29 & 1; break; case 26: c.srr0 = v; break; case 27: c.srr1 = v; break;
    case 22: M.decAt = (s64)Now() + ((s64)v + 1) * kTick; M.decOn = true; Until(M.decAt < 0 ? 0 : (u64)M.decAt); break;
    case 272: case 273: case 274: case 275: c.sprg[n - 272] = v; break;
    }
}
// ---- the settings' chip, a 93C46: 64 words, a bit at a time ----
static struct { u32 state, bits, shift, addr, op; bool open, clk, cs; int busy; } g_ee; // (busy: it says so for a few looks after something was written)
static void EeWrite(bool cs, bool clk, bool di) {
    auto &e = g_ee; if (!cs) e.state = 0; else if (!e.cs) e.state = 1;
    const bool up = cs && clk && !e.clk; e.cs = cs; e.clk = clk; if (!up) return;
    switch (e.state) {
    case 1: if (di) e.state = 2, e.bits = 0, e.shift = 0; break;
    case 2:
        e.shift = e.shift << 1 | di; if (++e.bits < 8) break;
        e.addr = e.shift & 63; e.bits = 0; e.state = 0;
        switch (e.shift >> 6) {
        case 1: e.op = 1; e.shift = 0; e.state = 4; break;
        case 2: e.shift = M.eeprom[e.addr]; e.bits = 17; e.state = 3; break;
        case 3: if (e.open) M.eeprom[e.addr] = 0xffff; e.busy = 5; break;
        case 0: switch (e.addr >> 4) { case 0: e.open = false; break; case 1: e.op = 2; e.shift = 0; e.state = 4; break; case 2: if (e.open) memset(M.eeprom, 0xff, 128); e.busy = 5; break; case 3: e.open = true; } break;
        } break;
    case 3: if (e.bits) e.bits--; if (!e.bits) { e.addr = (e.addr + 1) & 63; e.shift = M.eeprom[e.addr]; e.bits = 16; } break;
    case 4: e.shift = e.shift << 1 | di; if (++e.bits < 16) break;
        if (e.open) for (u32 k = 0; k < 64; k++) if (e.op == 2 || k == e.addr) M.eeprom[k] = (u16)e.shift;
        e.state = 0; e.busy = 5; break;
    }
}
static bool EeRead() { if (g_ee.state != 3 && g_ee.busy) { g_ee.busy--; return false; } return g_ee.state != 3 || (g_ee.bits <= 16 && g_ee.bits && g_ee.shift >> (g_ee.bits - 1) & 1); }
// ---- the devices, a byte at a time ----
static u32 InR(u32 a) {
    switch (a & 0x3f) {
    case 0x00: return M.ioBank;
    case 0x04: return M.ioBank & 1 ? 0xdf | EeRead() << 5 : M.in0;
    case 0x08: return M.in1; case 0x0c: return M.in2;
    case 0x2c: return M.fifo1; case 0x30: return M.fifo2; case 0x34: return 0x0c;
    case 0x3c: return M.adc[M.adcAt++ & 7];
    }
    return 0xff;
}
static void InW(u32 a, u32 v) {
    switch (a & 0x3f) {
    case 0x00: EeWrite(v >> 6 & 1, v >> 7 & 1, v >> 5 & 1); M.ioBank = v; break;
    case 0x24: if (v == 0) M.gunReg = M.fifo2; else if (v == 0x87) { const int p = M.gunReg >> 2 & 1; const u32 q = M.gunReg & 2 ? M.gunX[p] : M.gunY[p]; M.fifo1 = 0, M.fifo2 = M.gunReg < 8 ? (M.gunReg & 1 ? q >> 8 : q) : M.gunReg == 8 ? M.off[1] << 1 | M.off[0] : 0; } break;
    case 0x28: M.fifo2 = v; break;
    case 0x3c: M.adcAt = v & 7; break;
    }
}
static u32 SysR(u32 a) { switch (a & 0x3f) { case 0x08: return M.bankReg; case 0x14: return M.irqOn; case 0x18: return M.irqs; case 0x10: return 0; } return 0xff; }
static void SysW(u32 a, u32 v) {
    switch (a & 0x3f) {
    case 0x08: M.bankReg = v; M.bank = (~v & 7) << 23; break;
    case 0x14: M.irqOn = v; if (Line()) Until(Now()); break;
    case 0x18: M.irqs &= ~v; break;
    }
}
// The bus chip that moves memory (NCR 53C810): its little programs, of which only moves, jumps and the end are used. It counts low byte first
static void Script(u32 at) {
    for (int k = 0; k < 4096; k++) {
        const u32 a = RB32(at), b = RB32(at + 4);
        if (a >> 30 == 3) {
            u32 n = a & 0xffffff, from = b, to = RB32(at + 8); at += 12; if (!n || n > 0x400000) break;
            if (to >> 24 == 0x94 && from < kRam && !(n & 3) && M.fifoN + n <= 0x100000) memcpy(M.fifo + M.fifoN, M.ram + from, n), M.fifoN += n;
            else for (u32 i = 0; i < n; i += 4) W32(to + i, R32(from + i));
        } else if ((a >> 24 & 0xf8) == 0x80) at = b;
        else if ((a >> 24 & 0xf8) == 0x98) break;
        else { static int n; if (n++ < 3) fprintf(stderr, "a script's %x at %x\n", (unsigned)a, (unsigned)at); break; }
    }
    M.scsi[0x14] |= 1; M.scsi[0x0c] |= 4;
}
static u32 ScsiR(u32 a) { const u32 v = M.scsi[a & 0x3f]; if ((a & 0x3f) == 0x0c) M.scsi[0x0c] = 0, M.scsi[0x14] &= ~1; return v; }
static void ScsiW(u32 a, u32 v) {
    a &= 0x3f; M.scsi[a] = v; const u32 at = M.scsi[0x2c] | M.scsi[0x2d] << 8 | M.scsi[0x2e] << 16 | (u32)M.scsi[0x2f] << 24;
    if (a == 0x2f && !(M.scsi[0x38] & 1)) Script(at); else if (a == 0x3b && v & 4) M.scsi[0x3b] &= ~4, Script(at);
}
static u32 PciR() { if (!(M.pci >> 31) || M.pci & 0xfc) return 0; const u32 d = M.pci >> 11 & 31; return d == 13 ? 0x16c311db : d == 14 ? 0x00011000 : 0; }
static u8 *Plain(u32 a) { // the chips' own memories, kept as the processor writes them
    switch (a >> 24) {
    case 0x8c: return a < 0x8c000000 + kCullLo ? M.cullLo + (a & 0x3fffff) : nullptr;
    case 0x8e: return a < 0x8e000000 + kCullHi ? M.cullHi + (a & 0xfffff) : nullptr;
    case 0x98: return a < 0x98000000 + kPoly ? M.poly + (a & 0x3fffff) : nullptr;
    case 0xf1: return a < 0xf1120000 ? M.tile + (a & 0x1fffff) : nullptr;
    case 0xf0: case 0xfe: return (a >> 17 & 0x7f) == 6 ? M.backup + (a & 0x1ffff) : nullptr;
    }
    return nullptr;
}
// The game writes a few words above the 2 MB it lives in, as it looks the board over: those are kept by name
static struct { u32 at, v; } g_far[64]; static u32 g_farN;
static u32 FarR(u32 a, int n) { u32 v = 0; for (u32 i = 0; i < g_farN; i++) if (g_far[i].at == a >> 2) v = g_far[i].v; return n == 4 ? v : n == 2 ? v >> (a & 2 ? 0 : 16) & 0xffff : v >> 8 * (3 - (a & 3)) & 255; }
static void FarW(u32 a, u32 v, int n) {
    if (n != 4) { const int s = n == 2 ? (a & 2 ? 0 : 16) : 8 * (3 - (a & 3)); const u32 m = (n == 2 ? 0xffffu : 0xffu) << s; v = (FarR(a & ~3u, 4) & ~m) | v << s; }
    for (u32 i = 0; i < g_farN; i++) if (g_far[i].at == a >> 2) { g_far[i].v = v; return; }
    if (!v) return; if (g_farN < 64) g_far[g_farN++] = {a >> 2, v}; else M.beyond++;
}
u32 SlowR(u32 a, int n) {
    M.slow++; if (a < 0x800000) return FarR(a, n);
    if (a >> 24 == 0xff) {
        const u8 *p; if (a >= 0xffe00000) p = M.crom + (a - 0xffe00000);
        else { const u32 o = a < 0xff800000 ? (a & 0x7fffff) + M.bank : a - 0xff800000; p = M.piece(o >> 16 & 1023) + (o & 0xffff); }
        return n == 4 ? B32(p) : n == 2 ? B16(p) : *p;
    }
    if (const u8 *p = Plain(a)) return n == 4 ? B32(p) : n == 2 ? B16(p) : *p;
    if (a >> 24 == 0x84 && n == 4) return a & 0x3f ? ~0u : 0xfffffffdu | M.ping << 1;
    if (a >> 24 == 0xf0 || a >> 24 == 0xfe || a >> 24 == 0xc1 || a >> 24 == 0xf9) {
        if (a == 0xf0c00cfc && n == 4) return __builtin_bswap32(PciR());
        u32 v = 0;
        for (int i = 0; i < n; i++) {
            const u32 x = a + i; u32 b = 0xff;
            if (a >> 24 == 0xc1 || a >> 24 == 0xf9) b = ScsiR(x);
            else switch (x >> 16 & 0xff) { case 0x04: b = InR(x); if (n > 1 && !(x & 3)) { v = b << 24 | 0xffffff; return n == 4 ? v : v >> 16; } break; case 0x08: b = (x & 15) == 4 ? 0x83 : 0; break; case 0x10: b = SysR(x); break; case 0x14: b = (x & 3) == 1 ? 3 : 0; break; }
            v = v << 8 | b;
        }
        return v;
    }
    static int k; if (k++ < 20) fprintf(stderr, "read %x (%d) from %x\n", (unsigned)a, n, (unsigned)M.c.lr);
    return n == 4 ? ~0u : (1u << 8 * n) - 1;
}
void SlowW(u32 a, u32 v, int n) {
    M.slow++; if (a < 0x800000) { FarW(a, v, n); return; }
    if (u8 *p = Plain(a)) { // (what is written again as it was is no news to the drawing)
        if (n == 4) { if (B32(p) == v) return; P32(p, v); } else if (n == 2) { if (B16(p) == v) return; P16(p, v); } else { if (*p == v) return; *p = v; }
        if (a >> 24 == 0xf1) M.tileWrite(a & 0x1fffff); else if (a >> 24 == 0x98) M.polyWrite(a & 0x3fffff); return;
    }
    switch (a >> 24) {
    case 0x8c: case 0x8e: case 0x98: if (v) M.beyond++; return;
    case 0x94: if (n == 4 && M.fifoN < 0x100000) P32(M.fifo + M.fifoN, v), M.fifoN += 4; return;
    case 0x88: M.flushed = true;
        for (u32 i = 0; i + 8 < M.fifoN;) { const u32 w = (2 + __builtin_bswap32(B32(M.fifo + i)) / 2) / 4; if (!w) break; if (M.onTexture) M.onTexture(~0u, __builtin_bswap32(B32(M.fifo + i + 4)), M.fifo + i + 8); i += 4 * w; }
        M.fifoN = 0; return;
    case 0x90: M.port[M.portN++] = __builtin_bswap32(v); if (M.portN == 3) { M.portN = 0; if (M.onTexture) M.onTexture(M.port[0] & 0xffffff, M.port[1], nullptr); } return;
    case 0x9c: case 0xf8: case 0xc0: case 0xc2: return;
    case 0xc1: case 0xf9: for (int i = 0; i < n; i++) ScsiW(a + i, v >> 8 * (n - 1 - i) & 255); return;
    case 0xf1: if (a < 0xf1190000) { M.tileReg[a >> 2 & 63] = __builtin_bswap32(v); if ((a & 0xfc) == 0x10) M.irqs &= ~(n == 4 ? v >> 24 : v); if ((a & 0xfc) == 0x0c) M.drawn = true; } return;
    case 0xf0: case 0xfe:
        if ((a & 0xffc00000) == 0xf0800000) { M.pci = __builtin_bswap32(v); return; }
        if ((a & 0xffc00000) == 0xf0c00000) return;
        for (int i = 0; i < n; i++) {
            const u32 x = a + i, b = v >> 8 * (n - 1 - i) & 255;
            switch (x >> 16 & 0xff) { case 0x04: InW(x, b); break; case 0x08: if (!(x & 15)) { if (M.onSound) M.onSound(b); M.irqs &= ~0x40; M.sendAt = Now() + kByte; Until(M.sendAt); } else if ((x & 15) == 4) { M.sendCtl = b; if (!(b & 0x20)) M.irqs &= ~0x40; else if (M.sendAt <= Now()) M.sendAt = Now(), Until(M.sendAt); } break; case 0x10: SysW(x, b); break; }
        }
        return;
    }
    static int k; if (k++ < 20) fprintf(stderr, "write %x = %x (%d) from %x\n", (unsigned)a, (unsigned)v, n, (unsigned)M.c.lr);
}
// ---- running ----
static u32 g_pc;
void Machine::Reset() {
    memset(&c, 0, sizeof c); c.msr = 0x40; g_pc = 0xfff00100; now = sliceEnd = frameEnd = 0; frame = 0; decOn = false; decAt = 0; irqOn = irqs = 0; ping = flushed = drawn = false; missing = beyond = g_farN = 0; bank = 0; bankReg = 0xff;
    in0 = in1 = in2 = 0xff; memset(adc, 0x80, 8); adcAt = ioBank = fifo1 = fifo2 = gunReg = 0; sendCtl = 0; sendAt = 0; off[0] = off[1] = false; gunX[0] = gunX[1] = kGunX, gunY[0] = gunY[1] = kGunY; memset(scsi, 0, 64); pci = fifoN = portN = 0; memset(tileReg, 0, sizeof tileReg);
}
static void To(u64 end) {
    for (;;) {
        Cpu &c = M.c; const u64 at = M.sliceEnd - c.ic; if (at >= end || M.missing) return;
        if (M.sendCtl & 0x20 && M.sendAt <= at) M.irqs |= 0x40;
        M.sliceEnd = M.decOn && M.decAt > (s64)at && (u64)M.decAt < end ? (u64)M.decAt : end; if (M.sendCtl & 0x20 && M.sendAt > at && M.sendAt < M.sliceEnd) M.sliceEnd = M.sendAt; c.ic = (s32)(M.sliceEnd - at);
        if (c.msr & 0x8000) {
            u32 vec = 0; if (Line()) vec = 0x500; else if (M.decOn && M.decAt <= (s64)at) vec = 0x900, M.decOn = false;
            if (vec) { c.srr0 = g_pc; c.srr1 = c.msr; c.msr &= ~0x8000u; g_pc = (c.msr & 0x40 ? 0xfff00000 : 0) + vec; }
        }
        u32 pc = g_pc;
        while (c.ic > 0) { const u32 n = FnAt(pc); if (!n || pc & 3) { Missing(c, pc); break; } pc = g_fns[n](c, pc); }
        g_pc = pc;
    }
}
void Machine::RunFrame() { // from the start of one vertical blank to the start of the next (the picture is what is there at its end)
    const u64 t0 = (u64)frame * kFrame;
    To(t0 + 40 * kLine); irqs |= 0x0d; Until(Now());
    const u32 flip = tileReg[2] < 384 ? tileReg[2] : 383;
    To(t0 + (40 + flip) * kLine); ping = !ping;
    To(t0 + (40 + 383) * kLine); irqs |= 0x02;
    if (onVblank) onVblank();
    frame++; To(t0 + kFrame);
}
