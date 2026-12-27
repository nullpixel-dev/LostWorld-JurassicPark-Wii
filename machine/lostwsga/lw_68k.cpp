// The sound board's 68000 run from its translated program (tools/m68k/recomp.py's).  SPDX-License-Identifier: GPL-3.0-only
// In the place of runtime/recomp68k.cpp, whose tables are by address from 0: this program is at 0x600000, and small.
#include "lw_sound.h"
#include "native68k.h"
#include <cstdlib>
namespace spelunk {
static NativeFn *g_fn; enum { kFrom = 0x600000, kLong = 0x10000 };
bool HasNativeCode() { return kNativeCode.entryCount != 0; }
void M68K::Record(u32) {}
#ifndef SPELUNK_CHECK68K
namespace native {
void NotHere(M68K &c, u32) { c.Interpret(c.pc); }              // (never: the table is made with the code)
u32 BusRead8(M68K &c, u32 a) { return ((Sound &)c.bus).Sound::Read8(a); }
u32 BusRead16(M68K &c, u32 a) { return ((Sound &)c.bus).Sound::Read16(a); }
void BusWrite8(M68K &c, u32 a, u32 v) { ((Sound &)c.bus).Sound::Write8(a, (u8)v); }
void BusWrite16(M68K &c, u32 a, u32 v) { ((Sound &)c.bus).Sound::Write16(a, (u16)v); }
}
#endif
bool RunHook(M68K &c, u32 a) {
    if (a != Sound::kMainLoop || !((Sound &)c.bus).Waiting()) return false;
    c.pc = a; if (c.cycles < c.budget) { ((Sound &)c.bus).idled += c.budget - c.cycles; c.cycles = c.budget; }
    return true;
}
}
using namespace spelunk;
void Sound::Until(u64 end) { // the 68000 until then, or until a timer it sets on the way
    if (!g_fn) {
        g_fn = (NativeFn *)calloc(kLong / 2, sizeof(NativeFn));
        for (size_t i = 0; g_fn && i < kNativeCode.entryCount; i++) { const u32 a = kNativeCode.entries[i].address - kFrom; if (a < kLong) g_fn[a / 2] = kNativeCode.entries[i].fn; }
    }
    m_to = end; static bool fresh = true; static u32 back = 0; // (come to by translated code or an interrupt: what has no block here is worth one)
    while (cpu.cycles < m_to) {
        cpu.budget = 0; const u32 at = cpu.pc - kFrom; const NativeFn fn = g_fn && at < kLong ? g_fn[at / 2] : nullptr;
        if (cpu.InterruptLevel() > cpu.interruptMask || !fn) {
            if (!fn && cpu.InterruptLevel() <= cpu.interruptMask) { slow++; if (miss && fresh && cpu.pc != back) miss(cpu.pc); back = 0; fresh = false; }
            else fresh = true, back = fn ? 0 : cpu.pc;
            cpu.cycles += cpu.Step(); continue;
        }
        cpu.budget = m_to; cpu.depth = 0; fn(cpu); fresh = true;
    }
}
// Its main loop goes round its 2 x 32 voices until one has something for it to do, or an interrupt gives it something. True when a whole
// round would do nothing: no voice that is at the half of its buffer that has to be filled
bool Sound::Waiting() {
    if (!idle || (cpu.a[6] & 0xffffff) != 0x1000 || c[0].ram[0xecc]) return false;
    for (Chip &h : c) {
        int slot = (int)h.m_mslc; const u8 *v = h.ram + 0x1000;
        for (int i = 0; i < 32; i++, v += 0x20) {
            if (v[0] & 0x80) { const bool half = h.m_s[slot].at >> 24 & 1; if (v[1] == 0 ? half : v[1] == 0x80 ? !half || v[0] & 4 : true) return false; }
            slot = v[3] >> 3 & 31; // (which one the chip is asked about next)
        }
    }
    return true;
}
