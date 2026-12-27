// (draw.h)  SPDX-License-Identifier: GPL-3.0-only
#include "draw.h"
#include <algorithm>
static inline void PF(u8 *&p, float f) { P32(p, U32(f)); p += 4; }
void Draw::Init(R3d &scene, u8 *a, u32 aSize, u8 *t, u32 tSize) {
    r = &scene; arena = a; arenaSize = aSize & ~31u; texArena = t; texSize = tSize & ~31u; batches.resize(kBatches); made.resize(kMade); hash.assign(16384, -1); texs.resize(kTexs);
    for (Made &m : made) m.model = ~0u; for (Tex &x : texs) x.key = ~0u; spans.reserve(kMade); texSpans.reserve(kTexs);
}
void Draw::Frame() { frame++; polys = 0; closed = false; }
void Draw::Ready() {
    for (int lap = 0; lap < 3; lap++) {
        const u32 c = compiled, t = decoded;
        for (const Inst &i : r->insts) if (const Made *m = Model(i.model, i.colours)) for (u32 k = 0; k < m->count; k++) { const u32 x = batches[m->first + k].tex; if (x != ~0u) Texture(x); }
        if (c == compiled && t == decoded) break;
    }
    closed = true;
}
static inline u32 Hash(u32 a) { return a * 2654435761u >> 18; }
Made *Draw::Find(u32 a, u32 colours) { // (one that takes colours from a table is another one with another table)
    for (u32 h = Hash(a);; h = (h + 1) & 16383) { const s32 i = hash[h]; if (i == -1) return nullptr; if (made[i].model == a && (!made[i].colours || made[i].colours == colours)) return &made[i]; } }
void Draw::Drop(Made &m) {
    if (m.model == ~0u) return;
    u32 h = Hash(m.model); while (hash[h] != (s32)(&m - made.data())) h = (h + 1) & 16383;
    m.model = ~0u; if (m.span != ~0u) { const u32 k = m.span; spans[k] = spans.back(); made[spans[k].who].span = k; spans.pop_back(); m.span = ~0u; } hash[h] = -1; // (those after it move up, so that none is lost behind the gap)
    for (u32 k = (h + 1) & 16383; hash[k] != -1; k = (k + 1) & 16383) { const s32 i = hash[k]; hash[k] = -1; u32 q = Hash(made[i].model); while (hash[q] != -1) q = (q + 1) & 16383; hash[q] = i; }
}
// A polygon's words, unpacked
// (ListPol: draw.h)
static bool Read(const R3d &r, u32 &a, ListPol &q, ListPol &prev, bool &last, bool &skip) {
    u32 h[7]; for (int i = 0; i < 7; i++) h[i] = r.Word(a + i); if (!h[6]) return false; a += 7;
    const int n = h[0] & 64 ? 4 : 3; int j = 0; const bool smooth = h[1] & 8;
    for (int i = 0; i < 4; i++) if (h[0] >> i & 1 && j < 4) q.c[j++] = prev.c[i];
    for (; j < n; j++, a += 4) {
        const u32 x = r.Word(a), y = r.Word(a + 1), z = r.Word(a + 2), t = r.Word(a + 3); auto &c = q.c[j]; auto N = [](u32 b) { return (s16)((2 * (s8)b + 1) * 16384 / 255); };
        c.p[0] = ((s32)x >> 8) / 2048.f; c.p[1] = ((s32)y >> 8) / 2048.f; c.p[2] = ((s32)z >> 8) / 2048.f; c.n[0] = N(x); c.n[1] = N(y); c.n[2] = N(z); c.u = t >> 16; c.v = (u16)t; c.own = h[0] & 128 ? (x & 255) / 255.f : (2 * (s8)x + 1) / 255.f;
    }
    for (; j < 4; j++) q.c[j] = prev.c[j]; memcpy(prev.c, q.c, sizeof q.c);
    q.n = n; last = h[1] & 4; skip = (h[0] & 0x300) == 0x300; for (int i = 0; i < 3; i++) q.face[i] = (s16)((s32)h[1 + i] >> 16); // (2.22 to 2.14)
    if (!smooth) for (int i = 0; i < n; i++) memcpy(q.c[i].n, q.face, 6);
    const bool tex = h[6] & 0x400, holes = h[6] >> 31, soft = h[6] & 7; int al = h[6] >> 23 & 1 ? 255 : (int)(h[6] >> 18 & 31) * 255 / 32; if ((h[0] & 0x300) == 0x200) al /= 2;
    u32 rgb = h[4] >> 8; q.table = !(h[1] & 2); q.from = (rgb & 0xfff) | (h[4] & 128 ? 0x8000 : 0); if (q.table) rgb = r.Word(r.table + (rgb & 0xfff)) & 0xffffff;
    if (h[4] & 128) { u32 v = 0; for (int s = 0; s < 24; s += 8) v |= std::min<u32>(255, (rgb >> s & 255) * 16) << s; rgb = v; }
    q.state = (h[6] >> 16 & 1 ? kUnlit : 0) | (tex && holes ? kHoles : 0) | (tex && soft ? kSoft : 0) | (h[6] >> 17 & 1 ? kLayerB : 0);
    const bool fixed = h[6] >> 16 & 1 && h[1] & 32 && !smooth; if (fixed) q.state ^= kUnlit | kFixed;
    q.rgba = rgb << 8 | al; q.pass = al < 255 || (tex && soft) ? kSeen : kSolid; if (q.pass == kSolid) q.state &= ~kLayerB; q.fog = h[6] >> 11 & 31; q.twice = h[1] & 16; if (!al) skip = true;
    if (!tex) { q.key = ~0u; return true; }
    // the texture's name: x y (in 32s), page, how wide and high, its format, turned about, how its corners count
    int fm = h[6] >> 7 & 7; if (holes && fm >= 1 && fm <= 4) fm += 7; const u32 wc = (h[3] >> 3 & 7) > 5 ? 0 : h[3] >> 3 & 7, hc = (h[3] & 7) > 5 ? 0 : h[3] & 7;
    q.key = ((h[4] & 31) << 1 | (h[5] >> 7 & 1)) | (h[5] & 31) << 6 | (h[4] >> 6 & 1) << 11 | wc << 12 | hc << 15 | (u32)fm << 18 | (h[2] & 3) << 22 | (u32)(holes || soft) << 24 | (h[1] >> 6 & 1) << 31;
    return true;
}
bool Draw::MakeRoom(u32 size) { // (round the arena: what is in the way is forgotten, but for what this picture shows, which is stepped over)
    for (int turns = 0;;) {
        if (at + size > arenaSize) { at = 0; if (++turns > 1) return false; }
        const Made *in = nullptr; for (const ListSpan &q : spans) if (q.from < at + size && q.end > at && Busy(made[q.who])) { in = &made[q.who]; break; }
        if (!in) break; at = in->from + in->size;
    }
    for (u32 k = 0; k < spans.size();) if (spans[k].from < at + size && spans[k].end > at) Drop(made[spans[k].who]); else k++;
    return true;
}
void Draw::Recolour(const Made &m) { // (only its colours changed, as when a lamp flickers: they are written where they are)
    const u32 lists = (m.size - m.tints * sizeof(Tint)) & ~31u; const Tint *t = (const Tint *)(arena + m.from + lists); u32 lo = ~0u, hi = 0;
    for (u32 i = 0; i < m.tints; i++, t++) {
        u32 rgb = r->Word(m.colours + (t->from & 0xfff)) & 0xffffff; if (t->from & 0x8000) { u32 v = 0; for (int s = 0; s < 24; s += 8) v |= std::min<u32>(255, (rgb >> s & 255) * 16) << s; rgb = v; }
        const u32 c = rgb << 8 | t->alpha; u8 *p = arena + m.from + t->at; if (B32(p) == c) continue; if (t->at < lo) lo = t->at; for (int j = 0; j < t->corners; j++, p += kCorner) P32(p, c); if ((u32)(p - arena) - m.from > hi) hi = (u32)(p - arena) - m.from;
    }
    tinted++; if (hi && flush) lo &= ~31u, flush(arena + m.from + lo, hi - lo);
}
u32 Draw::Sum(u32 a, u32 end) const { u32 h = 1; if (end >= kPoly / 4) end = kPoly / 4 - 1; const u8 *p = g_m.poly + 4 * a; for (; a <= end; a++, p += 4) h = (h ^ B32(p)) * 16777619u + (h >> 15); return h; }
const Made *Draw::Model(u32 a, u32 colours) {
    const bool rom = a >= 0x100000; Made *m = Find(a, colours), *again = nullptr;
    if (m) {
        if (!closed && (!rom || m->colours) && m->gen != genNow) { // (did something write there since? or in its colours)
            bool old = false; if (!rom) for (u32 k = a >> 10; k <= m->end >> 10 && !old; k++) old = polyGen[k & 1023] > m->gen; if (old && Sum(a, m->end) == m->sum) old = false; // (a neighbour's words, or the same ones again)
            bool tint = false; if (m->colours) for (u32 k = m->colours >> 10; k <= (m->colours + 4095) >> 10 && !tint; k++) tint = polyGen[k & 1023] > m->gen;
            if (!old && tint) { if (m->tints != ~0u && m->used != frame) Recolour(*m); else old = true; }
            if (old) { again = m; m = nullptr; } else m->gen = genNow;
        }
        if (m) { m->used = frame; return m; }
    }
    if (closed) { late++; return nullptr; }
    static ListJob now; now.Start(a, colours); Count(now, nullptr); if (!Place(now, again)) return nullptr; Fill(now, nullptr); return Finish(now);
}
// Making one, in steps that can be left off and taken up again: `enough` says when (null: never)
void ListJob::Start(u32 a, u32 c) { model = w = a; colours = c; kinds = n = i = 0; tints = 0; byTable = last = same = false; allTints = true; o = nullptr; memset(&prev, 0, sizeof prev); }
bool Draw::Count(ListJob &g, bool (*enough)()) { // first: which kinds there are and how many corners each
    const bool rom = g.model >= 0x100000; r->table = g.colours; ListPol &p = g.p; bool skip; auto *kind = g.kind; int &kinds = g.kinds;
    while (g.n < 8192 && !g.last) {
        if (enough && !(g.n & 15) && g.n != g.i) { g.i = g.n; if (enough()) return false; }
        if (!Read(*r, g.w, p, g.prev, g.last, skip)) break;
        int k = 255; if (!skip) { g.byTable |= p.table; if (p.table) { g.tints++; if (p.state & kFixed) g.allTints = false; } for (k = 0; k < kinds; k++) if (kind[k].key == p.key && kind[k].state == p.state && kind[k].pass == p.pass && kind[k].fog == p.fog) break; if (k == kinds) { if (kinds == 254) { k = 253; } else kind[kinds++] = {p.key, p.state, p.pass, p.fog, 0, 0, 0}; } const int c = p.twice ? 2 : 1; (p.n == 4 ? kind[k].quads : kind[k].tris) += c; }
        g.which[g.n++] = (u8)k; if (rom ? g.w >= 0x1000000 : g.w >= 0x100000) break;
    }
    return true;
}
bool Draw::Place(ListJob &g, Made *again) { // then: room for them
    compiled++; auto *kind = g.kind; int &kinds = g.kinds; const bool rom = g.model >= 0x100000;
    u32 size = 0; for (int k = 0; k < kinds; k++) { auto &q = kind[k]; q.at = size; size += ((q.quads ? 3 + q.quads * 4 * kCorner : 0) + (q.tris ? 3 + q.tris * 3 * kCorner : 0) + 31) & ~31u; }
    if (!g.allTints) g.tints = 0; const u32 lists = size; if (g.tints) size = (size + g.tints * sizeof(Tint) + 31) & ~31u;
    if (size > arenaSize / 2) size = 0, kinds = 0, g.tints = 0;
    // (made before, and no other size: in its own place)
    const bool same = again && size && again->size == size && again->count == (u32)kinds && again->used != frame; u32 from = at, batch = nextBatch; if (same) from = again->from, batch = again->first; if (again) Drop(*again);
    if (!same && size && !MakeRoom(size)) { full = true; return false; }
    for (int turns = 0; kinds && !same;) { // (the list of lists goes round the same way)
        if (nextBatch + kinds > kBatches) { nextBatch = 0; if (++turns > 1) { full = true; return false; } }
        const Made *in = nullptr; for (const ListSpan &q : spans) if (q.first < nextBatch + kinds && q.last > nextBatch && Busy(made[q.who])) { in = &made[q.who]; break; }
        if (!in) break; nextBatch = in->first + in->count;
    }
    if (kinds && !same) for (u32 k = 0; k < spans.size();) if (spans[k].first < nextBatch + kinds && spans[k].last > nextBatch) Drop(made[spans[k].who]); else k++;
    if (!same) { for (u32 k = 0; k < kMade && Busy(made[nextMade]); k++) nextMade = (nextMade + 1) % kMade; if (Busy(made[nextMade])) { full = true; return false; } from = at; batch = nextBatch; }
    Made &o = same ? *again : made[nextMade]; if (!same) nextMade = (nextMade + 1) % kMade, Drop(o); o = {g.model, from, size, batch, (u32)kinds, genNow, g.w - 1, g.byTable ? g.colours : 0, frame, g.allTints ? g.tints : ~0u, ~0u, rom ? 0 : Sum(g.model, g.w - 1)}; if (size) o.span = spans.size(), spans.push_back({from, from + size, batch, batch + kinds, (u32)(&o - made.data())});
    g.o = &o; g.ti = (Tint *)(arena + from + ((size - g.tints * sizeof(Tint)) & ~31u)); g.tiEnd = g.ti + g.tints; if (g.tints) memset(arena + from + lists, 0, size - lists);
    for (int k = 0; k < kinds; k++) {
        auto &q = kind[k]; u8 *d = arena + from + q.at; const u32 z = ((q.quads ? 3 + q.quads * 4 * kCorner : 0) + (q.tris ? 3 + q.tris * 3 * kCorner : 0) + 31) & ~31u; memset(d, 0, z);
        if (q.quads) d[0] = kQuads, d[1] = q.quads * 4 >> 8, d[2] = (u8)(q.quads * 4), d += 3; g.to[k][0] = d; d += q.quads * 4 * kCorner; if (q.tris) d[0] = kTris, d[1] = q.tris * 3 >> 8, d[2] = (u8)(q.tris * 3), d += 3; g.to[k][1] = d;
        batches[batch + k] = {q.key, q.state, q.pass, q.fog, from + q.at, z};
    }
    if (!same) at += size, nextBatch += kinds;
    memset(&g.prev, 0, sizeof g.prev); g.w = g.model; g.last = false; g.i = 0; return true;
}
bool Draw::Fill(ListJob &g, bool (*enough)()) { // and the corners themselves
    r->table = g.colours; ListPol &p = g.p; bool skip; u8 *const base = arena + g.o->from; int since = 0;
    for (; g.i < g.n; g.i++) {
        if (enough && ++since > 16) { since = 1; if (enough()) return false; }
        if (!Read(*r, g.w, p, g.prev, g.last, skip)) break; if (g.which[g.i] == 255 || !g.kinds) continue; u8 *&d = g.to[g.which[g.i]][p.n == 3]; if (p.table && g.ti < g.tiEnd) *g.ti++ = {(u32)(d - base) + 18, p.from, (u8)p.rgba, (u8)(p.n * (p.twice ? 2 : 1))};
        for (int turn = 0; turn < (p.twice ? 2 : 1); turn++) for (int j = 0; j < p.n; j++) {
            const auto &c = p.c[turn ? p.n - 1 - j : j]; PF(d, c.p[0]); PF(d, c.p[1]); PF(d, c.p[2]); for (int e = 0; e < 3; e++, d += 2) P16(d, (u16)(turn ? -c.n[e] : c.n[e])); u32 col = p.rgba; if (p.state & kFixed) { col &= 255; for (int g2 = 8; g2 < 32; g2 += 8) col |= (u32)std::max(0.f, (p.rgba >> g2 & 255) * (1 + c.own) / 2) << g2; } P32(d, col); d += 4; P16(d, c.u); P16(d + 2, c.v); d += 4;
        }
    }
    return true;
}
const Made *Draw::Finish(ListJob &g) { Made &o = *g.o; { u32 h = Hash(g.model); while (hash[h] != -1) h = (h + 1) & 16383; hash[h] = (s32)(&o - made.data()); } if (flush && o.size) flush(arena + o.from, o.size); return &o; }
bool Draw::Ahead(u32 a, u32 colours, bool (*enough)()) { // (nobody shows it yet: it is not to be found until it is done, and its room is kept)
    static ListJob g; if (pending != ~0u && (g.model != a || g.colours != colours)) return false;
    if (stage == 0) halfAt = a, halfColours = colours, g.Start(a, colours), stage = 1, pending = kMade;
    if (stage == 1) { if (!Count(g, enough)) return false; if (Find(a, colours) || !Place(g, nullptr)) { stage = 0; pending = ~0u; return true; } pending = (u32)(g.o - made.data()); stage = 2; }
    if (!Fill(g, enough)) return false;
    pending = ~0u; stage = 0; if (Find(a, colours)) { Made &o = *g.o; if (o.span != ~0u) { const u32 k = o.span; spans[k] = spans.back(); made[spans[k].who].span = k; spans.pop_back(); } o.model = o.span = ~0u; } else Finish(g);
    return true;
}
// ---- textures ----
static const int kMipX[12] = {0, 1024, 1536, 1792, 1920, 1984, 2016, 2032, 2040, 2044, 2046, 2047}, kMipY[11] = {0, 512, 768, 896, 960, 992, 1008, 1016, 1020, 1022, 1023};
static u32 Size(int fmt, int w, int h) { switch (fmt) { case kI4: return ((w + 7) & ~7) * ((h + 7) & ~7) / 2; case kI8: case kIA4: return ((w + 7) & ~7) * ((h + 3) & ~3); default: return ((w + 3) & ~3) * ((h + 3) & ~3) * 2; } }
void Draw::Kill(Tex &t) { if (t.key == ~0u) return; t.key = ~0u; const u32 w = (u32)(&t - texs.data()); for (ListSpan &q : texSpans) if (q.who == w) { q = texSpans.back(); texSpans.pop_back(); break; } }
u32 Draw::When(u32 key) const { const int x = key & 63, y = key >> 6 & 31, pg = key >> 11 & 1, w = 1 << (key >> 12 & 7), h = 1 << (key >> 15 & 7); u32 when = 0; for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) when = std::max(when, r->texWhen[(j & 31) + 32 * pg][i & 63]); return when; }
u32 Draw::TextureWanted(u32 key) {
    key &= 0x7fffffff; const u32 s = key * 2654435761u >> 22; for (int k = 0; k < 16; k++) { const Tex &q = texs[(s + k) & 1023]; if (q.key == key && q.gen >= When(key)) return 0; }
    return (64u << (key >> 12 & 7)) * (32u << (key >> 15 & 7)); // (about)
}
const Tex *Draw::Texture(u32 key) {
    key &= 0x7fffffff; // (how the corners count is the drawer's business)
    const int x = 32 * (key & 63), y = 32 * (key >> 6 & 31), pg = key >> 11 & 1, w = 32 << (key >> 12 & 7), h = 32 << (key >> 15 & 7), fm = key >> 18 & 15;
    u32 s = key * 2654435761u >> 22; Tex *t = nullptr, *old = nullptr;
    for (int k = 0; k < 16; k++) { Tex &q = texs[(s + k) & 1023]; if (q.key == key) { t = &q; break; } if (!old || q.key == ~0u || (old->key != ~0u && q.used < old->used)) old = &q; }
    if (t && (t->used == frame || closed)) return t;
    if (closed) { late++; return nullptr; }
    const u32 when = When(key);
    if (t && t->gen >= when) { t->used = frame; return t; }
    const bool a = key >> 24 & 1; int fmt = fm == 0 || fm == 7 ? kRGB5A3 : fm <= 4 ? kIA4 : fm <= 6 ? (a ? kIA8 : kI8) : (a ? kIA4 : kI4), levels = 1; u32 size = Size(fmt, w, h);
    for (int W = w / 2, H = h / 2; W >= 4 && H >= 4 && levels < 7; W /= 2, H /= 2) size += Size(fmt, W, H), levels++;
    size = (size + 31) & ~31u;
    if (!t || t->size != size) {
        if (!t) { t = old; if (t->key != ~0u && t->used == frame) { full = true; return nullptr; } } Kill(*t); // (round the arena, as the models)
        for (int turns = 0;;) { // (what this picture or the last one shows is stepped over)
            if (texAt + size > texSize) { texAt = 0; if (++turns > 1) { full = true; return nullptr; } }
            const Tex *in = nullptr; for (const ListSpan &q : texSpans) if (q.from < texAt + size && q.end > texAt && texs[q.who].used + 1 >= frame) { in = &texs[q.who]; break; }
            if (!in) break; texAt = (u32)(in->data - texArena) + in->size;
        }
        for (u32 k = 0; k < texSpans.size();) if (texSpans[k].from < texAt + size && texSpans[k].end > texAt) Kill(texs[texSpans[k].who]); else k++;
        t->data = texArena + texAt; texSpans.push_back({texAt, texAt + size, 0, 0, (u32)(t - texs.data())}); texAt += size; t->size = size;
    }
    t->key = key; t->gen = r->texGen; t->fmt = fmt; t->levels = levels; t->w = w; t->h = h; t->mirrorU = key >> 23 & 1; t->mirrorV = key >> 22 & 1; t->used = frame; t->id = texId++; decoded++;
    Decode(*t, key); if (flush) flush(t->data, t->size); return t;
}
void Draw::Decode(const Tex &t, u32 key) {
    const int x = 32 * (key & 63), y = 32 * (key >> 6 & 31), pg = key >> 11 & 1, fm = key >> 18 & 15; u8 *d = t.data; const u16 *T = r->tex;
    for (int L = 0; L < t.levels; L++) {
        const int w = t.w >> L, h = t.h >> L, x0 = kMipX[L] + (x >> L), y0 = kMipY[L] + (y >> L); auto At = [&](int i, int j) { return T[(((y0 + j) & 1023) + 1024 * pg) * 2048 + ((x0 + i) & 2047)]; };
        if (t.fmt == kRGB5A3) for (int j = 0; j < h; j += 4) for (int i = 0; i < w; i += 4) for (int b = 0; b < 4; b++) {
            const u16 *q = T + (((y0 + j + b) & 1023) + 1024 * pg) * 2048 + ((x0 + i) & 2047);
            for (int c = 0; c < 4; c++, d += 2) { const u32 v = q[c]; P16(d, fm == 0 ? (v & 0x8000 ? (v >> 3 & 0xf00) | (v >> 2 & 0xf0) | (v >> 1 & 15) : v | 0x8000) : (v & 14) << 11 | v >> 4); }
        }
        else if (t.fmt == kI4) for (int j = 0; j < h; j += 8) for (int i = 0; i < w; i += 8) for (int b = 0; b < 8; b++) for (int c = 0; c < 8; c += 2) *d++ = (At(i + c, j + b) >> 4 * (fm - 8) & 15) << 4 | (At(i + c + 1, j + b) >> 4 * (fm - 8) & 15);
        else if (t.fmt == kI8) for (int j = 0; j < h; j += 4) for (int i = 0; i < w; i += 8) for (int b = 0; b < 4; b++) for (int c = 0; c < 8; c++) *d++ = At(i + c, j + b) >> (fm == 6 ? 8 : 0);
        else if (t.fmt == kIA8) for (int j = 0; j < h; j += 4) for (int i = 0; i < w; i += 4) for (int b = 0; b < 4; b++) for (int c = 0; c < 4; c++) { const u8 v = At(i + c, j + b) >> (fm == 6 ? 8 : 0); *d++ = v == 255 ? 0 : 255; *d++ = v; }
        else for (int j = 0; j < h; j += 4) for (int i = 0; i < w; i += 8) for (int b = 0; b < 4; b++) for (int c = 0; c < 8; c++) {
            const u32 v = At(i + c, j + b); u32 l, a; switch (fm) { case 1: l = v & 15, a = v >> 4 & 15; break; case 2: a = v & 15, l = v >> 4 & 15; break; case 3: l = v >> 8 & 15, a = v >> 12; break; case 4: a = v >> 8 & 15, l = v >> 12; break; default: l = v >> 4 * (fm - 8) & 15, a = l == 15 ? 0 : 15; } *d++ = a << 4 | l;
        }
    }
}
