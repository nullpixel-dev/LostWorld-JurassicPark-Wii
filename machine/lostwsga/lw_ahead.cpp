// (lw_ahead.h)  SPDX-License-Identifier: GPL-3.0-only
#include "lw_ahead.h"
#include "lw_store.h"
static inline u32 H(u32 a) { return a * 2654435761u >> 20; }
void Ahead::Go(Place &p, int stage) {
    p.stage = stage; memset(p.at, 0, sizeof p.at); memset(p.shown, 0, sizeof p.shown); memset(p.done, 0, sizeof p.done); memset(p.pos, 0xff, sizeof p.pos); if (stage < 1 || stage > 5) return;
    const AheadStage &g = kAhead[stage]; for (u32 r = 0; r < g.runs; r++) for (u32 k = 0; k < g.run[r].count; k++) p.pos[r][g.run[r].order[k]] = (u16)k;
    if (&p == m_p) { memset(m_hash, 0xff, sizeof m_hash); for (u32 k = 0; k < g.count; k++) { u32 h = H(g.models[k].at); while (m_hash[h] != 0xffff) h = (h + 1) & 4095; m_hash[h] = (u16)k; } }
}
int Ahead::Name(u32 at, u32 colours) const { const AheadModel *m = kAhead[m_p[0].stage].models; for (u32 h = H(at); m_hash[h] != 0xffff; h = (h + 1) & 4095) if (m[m_hash[h]].at == at && m[m_hash[h]].colours == colours) return m_hash[h]; return -1; }
void Ahead::Frame(const R3d &s, Draw &d, int stage, int next) {
    Place &p = m_p[0]; if (stage != p.stage) Go(p, stage); if (next == stage) next = -1; if (next != m_p[1].stage) Go(m_p[1], next); m_idle = false;
    if (stage < 1 || stage > 5) return; const AheadStage &g = kAhead[stage];
    for (const Inst &i : s.insts) if (i.model >= 0x100000) if (const Made *m = d.Model(i.model, i.colours)) {
        const int k = Name(i.model, m->colours); if (k < 0 || p.shown[k]) continue; p.shown[k] = 1; news++; if (p.done[k]) ready++;
        for (u32 r = 0; r < g.runs; r++) if (p.pos[r][k] != 0xffff && p.pos[r][k] >= p.at[r]) p.at[r] = p.pos[r][k] + 1;
    }
    if (d.r->texGen != m_texGen) { m_texGen = d.r->texGen; for (u8 &x : p.done) x &= 1; }
}
static u32 g_until; static u32 (*g_now)(); static bool Enough() { return (s32)(g_until - g_now()) < 150; }
// (0: a piece of it is not here yet; else 1 and how many have to be unpacked)
static u32 Pieces(const AheadModel &m) { u32 open = 1; for (u32 q = m.at >> 14; q <= (m.at + m.words - 1) >> 14; q++) { const int o = g_store.Near(q & 511); if (!o) return 0; open += o == 1; } return open; }
void Ahead::Work(Draw &d, u32 until, u32 (*now)()) {
    if (m_idle || (s32)(until - now()) < 1000) return; const bool was = d.closed, full = d.full; d.closed = false; g_until = until; g_now = now; bool all = true, first = true;
    { u32 a, c; if (d.Halfway(a, c)) { const u32 open = Pieces(*m_half); if (!open || (s32)(until - now()) < (s32)(300 + 700 * open) || !d.Ahead(a, c, Enough)) { d.closed = was; return; } lists++; } }
    for (int w = 0; w < 2 && !Enough(); w++) {
        Place &p = m_p[w]; if (p.stage < 1 || p.stage > 5) continue; const AheadStage &g = kAhead[p.stage];
        for (u32 far = 0; far < kWindow && !Enough(); far++) for (u32 r = 0; r < g.runs && !Enough(); r++) {
            const u32 at = p.at[r] + far; if (at >= g.run[r].count) continue; const u32 k = g.run[r].order[at]; const u8 want = w ? 1 : 3; if (p.shown[k] || p.done[k] >= want) continue; const AheadModel &m = g.models[k];
            if (!d.Has(m.at, m.colours)) {
                all = false; u32 a, c; if (d.Halfway(a, c)) continue; // (one is half done: it goes first, below)
                const u32 open = Pieces(m); if (!open || (s32)(until - now()) < (s32)(300 + 700 * open)) continue;
                first = false; m_half = &m; if (!d.Ahead(m.at, m.colours, Enough)) { d.closed = was; d.full = full; return; } lists++; if (!d.Has(m.at, m.colours)) { p.done[k] = want; continue; }
            }
            p.done[k] |= 1; if (w) continue;
            const Made *x = d.Model(m.at, m.colours); bool rest = false; if (x) for (u32 b = 0; b < x->count; b++) {
                const u32 key = d.batches[x->first + b].tex; if (key == ~0u) continue; const u32 z = d.TextureWanted(key); if (!z) continue; const float kb = z / 1024.f, cost = 200 + kb * m_perTexKb; const s32 left = (s32)(until - now());
                if (left < cost && !(first && left > 4000 && left + 8000 >= cost)) { rest = true; break; } // (a big one may run over, alone: a picture is always waiting its turn, and the next ones catch up)
                first = false; const u32 t = now(); d.Texture(key); const float per = (float)(now() - t) / (kb + .5f); m_perTexKb += (per - m_perTexKb) * (per > m_perTexKb ? .3f : .05f); textures++; }
            if (rest) all = false; else p.done[k] = 3;
        }
    }
    m_idle = all && !Enough(); d.closed = was; d.full = full;
}
