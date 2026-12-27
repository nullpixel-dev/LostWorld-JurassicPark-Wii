// The Model 3's sound board: a 68000 and two of Yamaha's SCSP.  SPDX-License-Identifier: GPL-3.0-only
// Facts and tables: MAME's scsp.cpp and scspdsp.cpp (BSD-3-Clause; ElSemi, R. Belmont), mr-finster's vf2-recomp (MIT), Supermodel's SoundBoard.cpp
// (GPL-3.0) and snicolast's description of this board in LostWorldNative (MIT).
#pragma once
#include "ppc.h"
#include "m68k.h"
struct Sound;
struct Chip { // one SCSP: 32 voices, and an effects processor
    enum { kMost = 1024 };
    Sound *b; bool master; u32 dspStarts = 0, voices = 0, fm = 0, odd = 0; u16 mpro[512] = {}; int last = 0; bool dspOn = false; u8 known = 0;
    u8 *ram = nullptr;                                         // 512 KB, as the 68000 has it
    struct Slot { u16 r[16]; bool on, back, hold; u8 state; int vol, ar, d1, d2, rr, dl; u32 at, next, step; u32 pp, ps, ap, as; const s16 *pt, *at_, *psc, *asc; } m_s[32] = {};
    u16 m_c[24] = {}; u16 m_ring[64] = {}, m_coef[64] = {}, m_madrs[32] = {}, m_madrsHi[32] = {}; u8 m_midi[32] = {}; u8 m_mw = 0, m_mr = 0;
    u64 m_timer[3]; bool m_run[3] = {}; u16 m_cnt[3] = {0xffff, 0xffff, 0xffff}; u8 m_iA = 0, m_iB = 0, m_iM = 0, m_iC = 0; u32 m_mslc = 0, m_mcieb = 0, m_mcipd = 0;
    int m_temp[128] = {}, m_mems[32] = {}; s16 m_ef[16] = {}; u32 m_dec = 0; int *m_mix, *m_out; int *m_l, *m_r; u16 m_mixUsed = 0; u32 m_rand = 0x9d14abd7;
    bool Init(Sound *board, bool first); u16 RegR(u32 a); void RegW(u32 a, u16 v); void Pending();
    void SlotW(int s, int r); void Start(Slot &s); void Lfo(Slot &s); void Voice(Slot &s, int n); void Dsp(int n); int Env(Slot &s);
};
struct Sound final : spelunk::M68KBus {
    enum { kRate = 44100, kCycles = 256, kMainLoop = 0x601c4a }; // (the 68000 does 256 cycles to a sample)
    bool idle = true; int gain = 6;                            // (quarters: how loud the two are together)
    Chip c[2];
    bool Init(const u8 *program, const u8 *samples);           // 512 KB; 8 MB
    bool Waiting(); void (*miss)(u32 pc) = nullptr; u32 slow = 0;
    void Byte(u8 b) { if (((m_qw + 1) & 1023) != (m_qr & 1023)) m_q[m_qw++ & 1023] = b; } // from the game, over a wire of 31250 bits a second
    void Run(int n, s16 *out);                                 // the next n samples, two sides
    spelunk::M68K cpu{*this}; u64 idled = 0;
    u8 Read8(u32 a) override; u16 Read16(u32 a) override; void Write8(u32 a, u8 v) override; void Write16(u32 a, u16 v) override; u16 Fetch16(u32 a) override;
    void Line(Chip *h, u8 lvl, bool on) { if (!h->master) return; if (lvl) { if (on) m_lines |= 1u << lvl; else m_lines &= ~(1u << lvl); } Lines(); } // (only the first can interrupt)
private:
    const u8 *m_prog = nullptr, *m_smp = nullptr; u8 m_q[1024]; u32 m_qw = 0, m_qr = 0; u64 m_qAt = 0, m_now = 0; u32 m_lines = 0;
    void Lines(); void Until(u64 end);
public: u64 m_to = 0;
};
