// The Model 3's sound board.  SPDX-License-Identifier: GPL-3.0-only   (credits: lw_sound.h)
#include "lw_sound.h"
#include "lw_dsp.h"
#include <algorithm>
#include <malloc.h>
enum { SH = 12, EGS = 16 };
static int g_eg[0x400], g_ar[64], g_dr[64]; static float g_tl[256], g_pan[32][2], g_sdl[8]; static s16 g_ptab[4][256], g_atab[4][256], g_psc[8][256], g_asc[8][256];
static inline u16 RB(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
static inline s16 RS(const u8 *p) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return *(const s16 *)p;
#else
    return (s16)(p[0] << 8 | p[1]);
#endif
}
static const float kAR[64] = {0, 0, 8100, 6900, 6000, 4800, 4000, 3400, 3000, 2400, 2000, 1700, 1500, 1200, 1000, 860, 760, 600, 500, 430, 380, 300, 250, 220, 190, 150, 130, 110, 95, 76, 63, 55, 47, 38, 31, 27, 24, 19, 15, 13, 12, 9.4f, 7.9f, 6.8f, 6, 4.7f, 3.8f, 3.4f, 3, 2.4f, 2, 1.8f, 1.6f, 1.3f, 1.1f, .93f, .85f, .65f, .53f, .44f, .40f, .35f, 0, 0};
static const float kDR[64] = {0, 0, 118200, 101300, 88600, 70900, 59100, 50700, 44300, 35500, 29600, 25300, 22200, 17700, 14800, 12700, 11100, 8900, 7400, 6300, 5500, 4400, 3700, 3200, 2800, 2200, 1800, 1600, 1400, 1100, 920, 790, 690, 550, 460, 390, 340, 270, 230, 200, 170, 140, 110, 98, 85, 68, 57, 49, 43, 34, 28, 25, 22, 18, 14, 12, 11, 8.5f, 7.1f, 6.1f, 5.4f, 4.3f, 3.6f, 3.1f};
static const float kLfo[32] = {.17f, .19f, .23f, .27f, .34f, .39f, .45f, .55f, .68f, .78f, .92f, 1.10f, 1.39f, 1.60f, 1.87f, 2.27f, 2.87f, 3.31f, 3.92f, 4.79f, 6.15f, 7.18f, 8.60f, 10.8f, 14.4f, 17.2f, 21.5f, 28.7f, 43.1f, 57.4f, 86.1f, 172.3f};
static const float kAS[8] = {0, .4f, .8f, 1.5f, 3, 6, 12, 24}, kPS[8] = {0, 7, 13.5f, 27, 55, 112, 230, 494};
bool Chip::Init(Sound *board, bool first) {
    b = board; master = first; ram = (u8 *)memalign(32, 0x80000); if (first) m_mix = (int *)memalign(32, 16 * kMost * 4), m_out = (int *)memalign(32, 16 * kMost * 4), m_l = (int *)memalign(32, kMost * 4), m_r = (int *)memalign(32, kMost * 4);
    else m_mix = b->c[0].m_mix, m_out = b->c[0].m_out, m_l = b->c[0].m_l, m_r = b->c[0].m_r;
    if (!ram || !m_mix || !m_out || !m_l || !m_r) return false;
    memset(ram, 0, 0x80000); memset(m_mix, 0, 16 * kMost * 4); for (Slot &s : m_s) s.state = 3; for (u64 &t : m_timer) t = 0; return true;
}
bool Sound::Init(const u8 *program, const u8 *samples) {
    m_prog = program; m_smp = samples; if (!c[0].Init(this, true) || !c[1].Init(this, false)) return false;
    u8 *const ram = c[0].ram; memcpy(ram, program, 16); u32 m_rand = 0x9d14abd7;
    for (int i = 0; i < 0x400; i++) g_eg[i] = (int)(powf(10, 3.0f * (i - 0x3ff) / 32 / 20) * (1 << SH));
    for (int i = 2; i < 64; i++) { g_ar[i] = kAR[i] ? (int)(1023 * 1000.0 / (44100.0 * kAR[i]) * (1 << EGS)) : 1024 << EGS; g_dr[i] = (int)(1023 * 1000.0 / (44100.0 * kDR[i]) * (1 << EGS)); }
    static const float tl[8] = {.4f, .8f, 1.5f, 3, 6, 12, 24, 48}, pn[4] = {3, 6, 12, 24}, sd[8] = {0, -36, -30, -24, -18, -12, -6, 0};
    for (int i = 0; i < 256; i++) { float d = 0; for (int b = 0; b < 8; b++) if (i >> b & 1) d -= tl[b]; g_tl[i] = powf(10, d / 20); }
    for (int i = 0; i < 32; i++) { float d = 0; for (int b = 0; b < 4; b++) if (i >> b & 1) d -= pn[b]; const float p = (i & 15) == 15 ? 0 : powf(10, d / 20); g_pan[i][0] = i < 16 ? p : 1; g_pan[i][1] = i < 16 ? 1 : p; }
    for (int i = 0; i < 8; i++) g_sdl[i] = i ? powf(10, sd[i] / 20) : 0;
    for (int i = 0; i < 256; i++) {
        g_atab[0][i] = 255 - i; g_ptab[0][i] = i < 128 ? i : i - 256; g_atab[1][i] = i < 128 ? 255 : 0; g_ptab[1][i] = i < 128 ? 127 : -128;
        g_atab[2][i] = i < 128 ? 255 - i * 2 : i * 2 - 256; g_ptab[2][i] = i < 64 ? i * 2 : i < 128 ? 255 - i * 2 : i < 192 ? 256 - i * 2 : i * 2 - 511;
        m_rand = 1664525 * m_rand + 1013904223; g_atab[3][i] = m_rand >> 16 & 255; g_ptab[3][i] = 128 - g_atab[3][i]; if (g_ptab[3][i] > 127) g_ptab[3][i] = 127;
        for (int s = 0; s < 8; s++) { g_psc[s][i] = (s16)(256 * powf(2, kPS[s] * (i - 128) / 128 / 1200)); g_asc[s][i] = (s16)(256 * powf(10, -kAS[s] * i / 256 / 20)); }
    }
    cpu.ram = ram; cpu.ramBase = 0; cpu.ramSize = 0x80000; cpu.irqSync = 0; cpu.watchLow = ~0u; cpu.watchHigh = 0; cpu.Reset(true);
    return true;
}
// ---- the 68000's side ----
u16 Sound::Read16(u32 a) {
    a &= 0xfffffe;
    switch (a >> 20) {
    case 0: return RB(c[0].ram + (a & 0x7fffe)); case 1: return c[0].RegR(a & 0xffe); case 2: return RB(c[1].ram + (a & 0x7fffe)); case 3: return c[1].RegR(a & 0xffe);
    case 6: return RB(m_prog + (a & 0x7fffe)); case 4: case 5: case 7: return 0;
    }
    return RB(m_smp + (a & 0x7ffffe));
}
u16 Sound::Fetch16(u32 a) { a &= 0xfffffe; return a < 0x80000 ? RB(c[0].ram + a) : a >> 20 == 6 ? RB(m_prog + (a & 0x7fffe)) : Read16(a); }
u8 Sound::Read8(u32 a) { a &= 0xffffff; if (a < 0x80000) return c[0].ram[a]; const u16 v = Read16(a); return a & 1 ? v & 255 : v >> 8; }
void Sound::Write16(u32 a, u16 v) { a &= 0xfffffe; const u32 k = a >> 20; if (k > 3) return; Chip &h = c[k >> 1]; if (k & 1) h.RegW(a & 0xffe, v); else { u8 *p = h.ram + (a & 0x7fffe); p[0] = v >> 8; p[1] = (u8)v; } }
void Sound::Write8(u32 a, u8 v) {
    a &= 0xffffff; const u32 k = a >> 20; if (k > 3) return; Chip &h = c[k >> 1]; if (!(k & 1)) { h.ram[a & 0x7ffff] = v; return; }
    const u32 e = a & 0xffe; const u16 o = e == 0x404 ? h.m_c[2] : h.RegR(e); h.RegW(e, a & 1 ? (o & 0xff00) | v : (o & 0xff) | v << 8);
}
void Sound::Lines() { int l = 0; for (int i = 7; i > 0; i--) if (m_lines >> i & 1) { l = i; break; } cpu.SetInterruptLevel((u8)l); if (l > cpu.interruptMask) cpu.budget = 0; }
void Chip::Pending() {
    if (m_mw != m_mr) m_c[16] |= 8;
    const u32 p = m_c[16], e = m_c[15], q = p & e;
    if (q & 0x20) b->Line(this, m_iC, true); else if (q & 0x40) b->Line(this, m_iA, true); else if (q & 0x180) b->Line(this, m_iB, true); else if (q & 8) b->Line(this, m_iM, true);
}
u16 Chip::RegR(u32 a) {
    if (a < 0x400) return m_s[a >> 5].r[a >> 1 & 15];
    if (a < 0x430) {
        const u32 i = (a - 0x400) >> 1;
        if (i == 2) { const u16 v = (m_c[2] & 0xff00) | m_midi[m_mr]; if (m_mr != m_mw) m_mr = (m_mr + 1) & 31; if (m_mr == m_mw) { m_c[16] &= ~8; b->Line(this, m_iM, false); } return m_c[2] = v; }
        if (i == 4) { const Slot &s = m_s[m_mslc]; return m_c[4] = (u16)((s.at >> 24 & 15) << 7 | s.state << 5 | ((0x1f - (s.vol >> 21)) & 31)); }
        if (i == 21) return (u16)m_mcieb;
        if (i == 22) return (u16)m_mcipd;
        return m_c[i];
    }
    if (a < 0x600) return 0;
    if (a < 0x700) return m_ring[(a - 0x600) >> 1 & 63];
    if (a < 0x780) return m_coef[(a - 0x700) >> 1];
    if (a < 0x7c0) return m_madrs[(a - 0x780) >> 1];
    if (a < 0x800) return m_madrsHi[(a - 0x7c0) >> 1];
    if (a < 0xc00) return mpro[(a - 0x800) >> 1];
    if (a < 0xe00) { const int v = m_temp[a >> 2 & 127]; return (u16)(a & 2 ? v : v >> 16); }
    if (a < 0xe80) { const int v = m_mems[a >> 2 & 31]; return (u16)(a & 2 ? v : v >> 16); }
    if (a >= 0xec0 && a < 0xee0) return (u16)m_ef[(a - 0xec0) >> 1];
    return 0;
}
void Chip::RegW(u32 a, u16 v) {
    if (a < 0x400) { m_s[a >> 5].r[a >> 1 & 15] = v; SlotW((int)(a >> 5), (int)(a >> 1 & 15)); return; }
    if (a < 0x430) {
        const u32 i = (a - 0x400) >> 1;
        if (i == 16 || i == 23) m_c[i] |= v & 0x20; else m_c[i] = v;
        switch (i) {
        case 4: m_mslc = v >> 11 & 31; break;
        case 11: if (v & 0x1000) { // the chip's own copying: registers and memory
            const u32 mem = ((u32)(m_c[10] & 0xf000) << 4 | (m_c[9] & 0xfffe)), reg = m_c[10] & 0xffe, n = v & 0xffe; odd++;
            for (u32 k = 0; k < n; k += 2) { const u32 m = (mem + k) & 0x7fffe, r = (reg + k) & 0xffe; if (v & 0x2000) { const u16 q = v & 0x4000 ? 0 : RegR(r); ram[m] = q >> 8; ram[m + 1] = (u8)q; } else RegW(r, v & 0x4000 ? 0 : RB(ram + m)); }
            m_c[11] &= ~0x1000; m_c[16] |= 0x10; } break;
        case 12: case 13: case 14: { const int t = (int)i - 12; m_cnt[t] = (u16)((v & 255) << 8); if ((v & 255) != 255) { m_run[t] = true; m_timer[t] = b->cpu.cycles / Sound::kCycles + ((255u - (v & 255)) << (v >> 8 & 7)) + 1; if (m_timer[t] * Sound::kCycles < b->m_to) { b->m_to = m_timer[t] * Sound::kCycles; if (b->cpu.budget > b->m_to) b->cpu.budget = b->m_to; } } } break;
        case 15: Pending(); break;
        case 16: if (m_c[15] & m_c[16] & 0x20) Pending(); break;
        case 17:
            m_c[16] &= ~v;
            if (v & 0x40) b->Line(this, m_iA, false); if (v & 0x180) b->Line(this, m_iB, false); if (v & 0x20) b->Line(this, m_iC, false); if (v & 8) b->Line(this, m_iM, false);
            Pending();
            for (int t = 0; t < 3; t++) if (m_cnt[t] == 0xffff) m_c[16] |= 0x40 << t;
            break;
        case 18: case 19: case 20: {
            auto D = [&](int b) { return (u8)((m_c[18] >> b & 1) | (m_c[19] >> b & 1) << 1 | (m_c[20] >> b & 1) << 2); };
            m_iA = D(6); m_iB = D(7); m_iM = D(3); m_iC = D(5); } break;
        case 21: m_mcieb = v; break;
        case 22: if (v & 0x20) m_mcipd |= 0x20; break;
        case 23: m_mcipd &= ~v; break;
        }
        return;
    }
    if (a < 0x600) return;
    if (a < 0x700) { m_ring[(a - 0x600) >> 1 & 63] = v; return; }
    if (a < 0x780) { m_coef[(a - 0x700) >> 1] = v; return; }
    if (a < 0x7c0) { m_madrs[(a - 0x780) >> 1] = v; return; }
    if (a < 0x800) { m_madrsHi[(a - 0x7c0) >> 1] = v; return; }
    if (a < 0xc00) { mpro[(a - 0x800) >> 1] = v; if (a == 0xbf0) { dspOn = true; dspStarts++; for (last = 128; last > 0; last--) { const u16 *p = mpro + (last - 1) * 4; if (p[0] | p[1] | p[2] | p[3]) break; } known = last == kDspSteps && !memcmp(mpro, kDspProg, last * 8) ? 1 : last == kDspSteps2 && !memcmp(mpro, kDspProg2, last * 8) ? 2 : 0; } }
}
// ---- the voices ----
#define KYONB(s) (s.r[0] & 0x800)
static inline int Oct(const u16 *r) { return ((r[8] >> 11 & 15) ^ 8) - 8; }
void Chip::Lfo(Slot &s) {
    const u16 q = s.r[9]; const u32 st = (u32)(256 * (kLfo[q >> 10 & 31] * 256 / 44100));
    if (q >> 5 & 7) { s.ps = st; s.pt = g_ptab[q >> 8 & 3]; s.psc = g_psc[q >> 5 & 7]; }
    if (q & 7) { s.as = st; s.at_ = g_atab[q >> 3 & 3]; s.asc = g_asc[q & 7]; }
}
void Chip::Start(Slot &s) {
    voices++; const u16 *r = s.r; s.on = true; s.back = false; s.at = 0; s.next = 1 << SH;
    const int o = Oct(r) + 2; const u32 f = (r[8] & 0x3ff) + 0x400; s.step = o >= 0 ? f << o : f >> -o;
    const int krs = r[5] >> 10 & 15, base = krs != 15 ? Oct(r) + 2 * krs + (r[8] >> 9 & 1) : 0;
    auto T = [&](const int *t, int v) { int i = base + v * 2; return t[i < 0 ? 0 : i > 63 ? 63 : i]; };
    s.ar = T(g_ar, r[4] & 31); s.d1 = T(g_dr, r[4] >> 6 & 31); s.d2 = T(g_dr, r[4] >> 11 & 31); s.rr = T(g_dr, r[5] & 31); s.dl = 31 - (r[5] >> 5 & 31); s.hold = r[4] & 0x20;
    s.state = 0; s.vol = 0x17f << EGS; Lfo(s); if (r[7]) fm++;
}
void Chip::SlotW(int n, int r) {
    Slot &s = m_s[n];
    switch (r) {
    case 0: if (s.r[0] & 0x1000) { for (Slot &q : m_s) { if (KYONB(q) && q.state == 3) Start(q); if (!KYONB(q)) q.state = 3; } s.r[0] &= ~0x1000; } break;
    case 8: { const int o = Oct(s.r) + 2; const u32 f = (s.r[8] & 0x3ff) + 0x400; s.step = o >= 0 ? f << o : f >> -o; } break;
    case 5: { const int i = (s.r[5] & 31) * 2; s.rr = g_dr[i]; s.dl = 31 - (s.r[5] >> 5 & 31); } break;
    case 9: Lfo(s); break;
    }
}
inline int Chip::Env(Slot &s) {
    switch (s.state) {
    case 0: s.vol += s.ar; if (s.vol >= 0x3ff << EGS) { if (!(s.r[5] & 0x4000)) s.state = s.d1 >= 1024 << EGS ? 2 : 1; s.vol = 0x3ff << EGS; } if (s.hold) return 0x3ff; break;
    case 1: s.vol -= s.d1; if (s.vol < 0) s.vol = 0; if (s.vol >> (EGS + 5) <= s.dl) s.state = 2; break;
    case 2: if (s.r[4] >> 11 & 31) { s.vol -= s.d2; if (s.vol < 0) s.vol = 0; } break;
    default: s.vol -= s.rr; if (s.vol <= 0) { s.vol = 0; s.on = false; s.r[0] &= ~0x800; } break;
    }
    return s.vol >> EGS;
}
void Chip::Voice(Slot &whole, int n) {
    Slot s = whole;                                            // (kept out of memory while it plays)
    const u16 *r = s.r; const int kind = r[0] >> 7 & 3; if (kind == 3) return;
    const u8 *base = ram + (((r[0] & 15) << 16 | r[1]) & 0x7ffff); const u32 left = 0x7fffe - ((u32)(base - ram)); const bool b8 = r[0] & 0x10, sdir = r[6] & 0x100; const u32 lsa = r[2], lea = r[3]; const int loop = r[0] >> 5 & 3;
    const float tl = sdir ? 1 : g_tl[r[6] & 255], dir = 4 * tl * g_sdl[r[11] >> 13] * 4096; const int gl = (int)(dir * g_pan[r[11] >> 8 & 31][0]), gr = (int)(dir * g_pan[r[11] >> 8 & 31][1]), gd = (int)(4 * tl * g_sdl[r[10] & 7] * 4096);
    const int sel = r[10] >> 3 & 15; int *mix = m_mix + sel * kMost; if (gd) m_mixUsed |= 1u << sel;
    const bool plfo = r[9] >> 5 & 7, alfo = r[9] & 7; const u32 flip = r[0] >> 9 & 3;
    // (most of a voice's life: no wobble, no turn of its loop and no turn of its envelope for so many samples: those in one go)
    const bool plain = kind == 0 && !plfo && !alfo && !flip && !sdir && loop < 2 && (b8 ? lea : lea * 2) < left;
    for (int i = 0; i < n && s.on; i++) {
        if (plain && s.state && s.next == s.at + 0x1000 && s.next < lea << SH && (loop || lsa <= lea)) {
            int k = n - i; const u32 step = s.step; const u32 room = (lea << SH) - 1 - s.next; if (step && room / step < (u32)k) k = (int)(room / step);
            int rate = 0;
            if (s.state == 1) { rate = s.d1; const int far = s.vol - ((s.dl + 1) << (EGS + 5)); const int q = far < 0 ? 0 : rate ? far / rate : k; if (q < k) k = q; }
            else if (s.state == 3) { rate = s.rr; const int q = rate ? (s.vol - 1) / rate : k; if (q < k) k = q; }
            else if (s.r[4] >> 11 & 31) { rate = s.d2; if (s.vol < rate) { if (s.vol) k = 0; else rate = 0; } else { const int q = rate ? s.vol / rate : k; if (q < k) k = q; } }
            if (k > 0) {
                if (g_eg[s.vol >> EGS] == 0) { s.at += step * k; s.vol -= rate * k; }
                else {
                    u32 at = s.at; int vol = s.vol, *l = m_l + i, *rr = m_r + i, *mx = mix + i;
                    if (b8) for (int j = 0; j < k; j++) { const s8 *q = (const s8 *)base + (at >> SH); const int f = at & 0xfff; int v = ((q[0] << 8) * (0x1000 - f) + (q[1] << 8) * f) >> SH; at += step; vol -= rate; v = (v * g_eg[vol >> EGS]) >> SH; l[j] += (v * gl) >> SH; rr[j] += (v * gr) >> SH; if (gd) mx[j] += (v * gd) >> (SH - 2); }
                    else for (int j = 0; j < k; j++) { const u8 *q = base + (at >> SH) * 2; const int f = at & 0xfff; int v = (RS(q) * (0x1000 - f) + RS(q + 2) * f) >> SH; at += step; vol -= rate; v = (v * g_eg[vol >> EGS]) >> SH; l[j] += (v * gl) >> SH; rr[j] += (v * gr) >> SH; if (gd) mx[j] += (v * gd) >> (SH - 2); }
                    s.at = at; s.vol = vol;
                }
                s.next = s.at + 0x1000; i += k; if (i >= n) break;
            }
        }
        int step = (int)s.step, v;
        if (plfo) { s.pp = (s.pp + s.ps) & 0xffff; step = (step * (s.psc[s.pt[s.pp >> 8] + 128] << 4)) >> SH; }
        if (kind == 0) {
            const u32 a = s.at >> SH, b = s.next >> SH; const int f = s.at & 0xfff; int p, q;
            if (b8) { p = a <= left ? (s8)base[a] << 8 : 0; q = b <= left ? (s8)base[b] << 8 : 0; } else { p = a * 2 <= left ? RS(base + a * 2) : 0; q = b * 2 <= left ? RS(base + b * 2) : 0; }
            v = (p * (0x1000 - f) + q * f) >> SH;
        } else if (kind == 1) { m_rand = 1664525 * m_rand + 1013904223; v = (s16)(m_rand >> 16); } else v = 0;
        if (flip) { if (flip & 1) v ^= 0x7fff; if (flip & 2) v = (s16)(v ^ 0x8000); }
        if (s.back) s.at -= step; else s.at += step;
        s.next = s.at + 0x1000;
        const u32 a1 = s.at >> SH, a2 = s.next >> SH;
        if (a1 >= lsa && !s.back && r[5] & 0x4000 && s.state == 0) s.state = 1;
        switch (loop) {
        case 0: if (a2 >= lsa && a2 >= lea) s.on = false, s.r[0] &= ~0x800; break;
        case 1: if (a1 >= lea) s.at = (lsa << SH) + s.at - (lea << SH); if (a2 >= lea) s.next = (lsa << SH) + s.next - (lea << SH); break;
        case 2: for (u32 *x : {&s.at, &s.next}) { const u32 y = x == &s.at ? a1 : a2; if (y >= lsa && !s.back) { *x = (lea << SH) - (*x - (lsa << SH)); s.back = true; } else if ((y < lsa || *x >> 31) && s.back) *x = (lea << SH) - ((lsa << SH) - *x); } break;
        case 3: for (u32 *x : {&s.at, &s.next}) { const u32 y = x == &s.at ? a1 : a2; if (y >= lea) { *x = (lea << SH) - (*x - (lea << SH)); s.back = true; } else if ((y < lsa || *x >> 31) && s.back) { *x = (lsa << SH) + ((lsa << SH) - *x); s.back = false; } } break;
        }
        if (!sdir) {
            if (alfo) { s.ap = (s.ap + s.as) & 0xffff; v = (v * (s.asc[s.at_[s.ap >> 8]] << 4)) >> SH; }
            const bool att = s.state == 0; const int e = Env(s); v = (v * (att ? e << 2 : g_eg[e])) >> SH;
        }
        m_l[i] += (v * gl) >> SH; m_r[i] += (v * gr) >> SH; if (gd) mix[i] += (v * gd) >> (SH - 2);
    }
    whole = s;
}
// ---- the effects' own processor ----
void Chip::Dsp(int n) {
    const u32 rbl = (8u * 1024) << (m_c[1] >> 7 & 3), rbp = (u32)(m_c[1] & 63) << 12; int el[16], er[16];
    for (int i = 0; i < 16; i++) { const float d = 4 * g_sdl[m_s[i].r[11] >> 5 & 7] * 4096; el[i] = (int)(d * g_pan[m_s[i].r[11] & 31][0]); er[i] = (int)(d * g_pan[m_s[i].r[11] & 31][1]); }
    if (known) { // the game's one program, translated
        const int *in[16]; int *out[16]; for (int i = 0; i < 16; i++) { in[i] = m_mix + i * kMost; out[i] = (known == 2 ? kDspOuts2 : kDspOuts) >> i & 1 ? m_out + i * kMost : nullptr; }
        (known == 2 ? DspRun2 : DspRun)(n, m_temp, m_mems, in, m_coef, m_madrs, ram, rbp, rbl - 1, m_dec, out); m_dec -= n;
        for (int i = 0; i < 16; i++) if (out[i]) { m_ef[i] = (s16)out[i][n - 1]; if (el[i] | er[i]) for (int k = 0; k < n; k++) { m_l[k] += (out[i][k] * el[i]) >> SH; m_r[k] += (out[i][k] * er[i]) >> SH; } }
        return;
    }
    for (int k = 0; k < n; k++) {
        int acc = 0, mem = 0, frc = 0, yreg = 0; u32 adrs = 0; int ef[16] = {};
        for (int st = 0; st < last; st++) {
            const u16 *p = mpro + st * 4; const u32 p0 = p[0], p1 = p[1], p2 = p[2], p3 = p[3]; const u32 ira = p1 >> 6 & 63;
            int in = ira < 32 ? m_mems[ira] : ira < 48 ? m_mix[(ira - 32) * kMost + k] << 4 : 0; if (ira >= 50) break; in = S24(in);
            if (p1 & 0x20) { m_mems[p1 & 31] = mem; if (ira == (p1 & 31)) in = mem; }
            const int tr = m_temp[((p0 >> 8) + m_dec) & 127]; int b = p2 & 2 ? 0 : p2 & 1 ? acc : tr; if (p2 & 4) b = -b;
            const int x = p1 & 0x8000 ? in : tr; int y;
            switch (p1 >> 13 & 3) { case 0: y = frc; break; case 1: y = (s16)m_coef[p3 >> 9 & 63] >> 3; break; case 2: y = yreg >> 11 & 0x1fff; break; default: y = yreg >> 4 & 0xfff; }
            if (p2 & 8) yreg = in;
            const u32 sh = p2 >> 4 & 3; const int sd = sh == 0 ? Clamp24(acc) : sh == 1 ? Clamp24(acc * 2) : sh == 2 ? S24(acc * 2) : S24(acc);
            y = (int)((u32)y << 19) >> 19; acc = (int)(((s64)x * y) >> 12) + b;
            if (p0 & 0x80) m_temp[((p0 & 127) + m_dec) & 127] = sd;
            if (p2 & 0x40) frc = sh == 3 ? sd & 0xfff : sd >> 11 & 0x1fff;
            if (p2 & 0x6000 && st & 1) {
                u32 ad = m_madrs[p3 >> 2 & 31]; if (!(p2 & 0x8000)) ad += m_dec; if (p3 & 2) ad += adrs & 0xfff; if (p3 & 1) ad++; ad = ((p2 & 0x8000 ? ad & 0xffff : ad & (rbl - 1)) + rbp) << 1 & 0x7fffe;
                if (p2 & 0x2000) mem = p3 & 0x8000 ? S24(RB(ram + ad) << 8) : Unpack(RB(ram + ad));
                if (p2 & 0x4000) { const u16 w = p3 & 0x8000 ? (u16)(sd >> 8) : Pack(sd); ram[ad] = w >> 8; ram[ad + 1] = (u8)w; }
            }
            if (p2 & 0x80) adrs = sh == 3 ? sd >> 12 & 0xfff : in >> 16;
            if (p2 & 0x1000) ef[p2 >> 8 & 15] += sd >> 8;
        }
        m_dec--;
        for (int i = 0; i < 16; i++) { m_ef[i] = (s16)ef[i]; if (el[i] | er[i]) { m_l[k] += (m_ef[i] * el[i]) >> SH; m_r[k] += (m_ef[i] * er[i]) >> SH; } }
    }
}
// ---- time ----
void Sound::Run(int n, s16 *out) {
    Chip &a = c[0];
    while (n > 0) {
        int k = n > Chip::kMost ? Chip::kMost : n; const u64 end = m_now + k; u64 e = end;
        for (int t = 0; t < 3; t++) if (a.m_run[t] && a.m_timer[t] < e) e = a.m_timer[t];
        if (m_qr != m_qw) { if (m_qAt < m_now) m_qAt = m_now; if (m_qAt < e) e = m_qAt; }
        if (e < m_now) e = m_now;
        if (e > m_now) {
            Until(e * kCycles);
            e = m_to / kCycles;
            if (e <= m_now) e = m_now + 1;
            k = (int)(e - m_now); static s32 sum[Chip::kMost * 2]; memset(sum, 0, k * 8);
            for (Chip &h : c) {
                memset(h.m_l, 0, k * 4); memset(h.m_r, 0, k * 4);
                for (Chip::Slot &s : h.m_s) if (s.on) h.Voice(s, k);
                if (h.dspOn && h.last) h.Dsp(k);
                for (int i = 0; i < 16; i++) if (h.m_mixUsed >> i & 1) memset(h.m_mix + i * Chip::kMost, 0, k * 4);
                h.m_mixUsed = 0; const int vol = h.m_c[0] & 15; const bool full = vol == 15;
                for (int i = 0; i < k; i++) sum[2 * i] += full ? h.m_l[i] : h.m_l[i] * vol / 15, sum[2 * i + 1] += full ? h.m_r[i] : h.m_r[i] * vol / 15;
            }
            for (int i = 0; i < 2 * k; i++) { const int v = sum[i] * gain >> 2; *out++ = (s16)(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }
            m_now = e; n -= k;
        }
        for (int t = 0; t < 3; t++) if (a.m_run[t] && a.m_timer[t] <= m_now) { a.m_run[t] = false; a.m_cnt[t] = 0xffff; a.m_c[16] |= 0x40 << t; a.m_c[12 + t] |= 0xff; a.Pending(); }
        if (m_qr != m_qw && m_qAt <= m_now) { a.m_midi[a.m_mw] = m_q[m_qr++ & 1023]; a.m_mw = (a.m_mw + 1) & 31; m_qAt = m_now + 14; a.Pending(); }
    }
}
