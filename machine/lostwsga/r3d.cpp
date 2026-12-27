// (r3d.h)  SPDX-License-Identifier: GPL-3.0-only
#include "r3d.h"
#include <algorithm>
static Mat Mul(const Mat &a, const Mat &b) {
    Mat r; for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0); return r;
}
static float Small(u32 u) { const int e = u >> 10 & 63; return std::ldexp(1.0f + (u & 1023) / 1024.0f, e >= 32 ? e - 64 : e); }
void R3d::Parse() {
    views.clear(); mats.clear(); insts.clear(); nodes = culled = 0;
    ViewAt(0x800000);
}
void R3d::ViewAt(u32 at) {
    for (int k = 0; k < 64; k++) {
        u32 w[0x26]; for (int i = 0; i < 0x26; i++) w[i] = Cull(at + i);
        auto f = [&](int i) { return F32(w[i]); };
        if (!(w[0] & 0x20)) {
            View q; q.pri = w[0] >> 3 & 3; const float cv = f(8), cw = f(9), io = f(10), jo = f(11);
            q.left = -jo / cv; q.right = (1 - jo) / cv; q.bottom = -(1 - io) / cw; q.top = io / cw; memcpy(q.clip, w + 12, 32);
            q.x = (w[0x1a] & 0xffff) >> 4; q.y = w[0x1a] >> 20; q.w = (w[0x14] & 0xffff) >> 2; q.h = w[0x14] >> 18;
            q.sun[0] = f(5), q.sun[1] = -f(6), q.sun[2] = -f(4); q.sunI = std::max(0.f, std::min(1.f, f(7))); q.ambient = (w[0x24] >> 8 & 255) / 255.f;
            q.fogRgb[0] = w[0x22] >> 16; q.fogRgb[1] = w[0x22] >> 8; q.fogRgb[2] = w[0x22]; q.fogDensity = std::fabs(f(0x23)); if (!(q.fogDensity < 99999)) q.fogDensity = 0;
            q.fogStart = (s16)w[0x25] / 255.f; q.fogAmbient = (w[0x25] >> 16 & 255) / 255.f; q.scrollFog = w[0x20];
            vi = (int)views.size(); views.push_back(q); v = &views.back(); mbase = w[0x16] & 0xffffff; lods = w[0x17] & 0xffffff;
            static const Mat C = {{{0, 1, 0, 0}, {0, 0, -1, 0}, {-1, 0, 0, 0}}};
            Mat m0; for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) m0.m[r][c] = CullF(mbase + (c == 3 ? r : 3 + 3 * r + c));
            coord = Mul(C, m0); nodeAlpha = scale = 1; tx = ty = 0; page = 0; noCull = false; deep = 0;
            Child(w[2], coord, ~0u);
        }
        if (w[1] == 0x01000000 || !(w[1] & 0xffffff)) break; at = w[1] & 0xffffff;
    }
}
void R3d::Child(u32 p, const Mat &m, u32) {
    if (!(p & 0xffffff)) return;
    switch (p >> 24 & 5) {
    case 0: Node(p & 0xffffff, m); break; case 1: Model(p & 0xffffff, m); break;
    case 4: for (u32 a = p & 0xffffff, k = 0; k < 4096; k++, a++) { const u32 e = Cull(a); if (!(e & 0x1000000)) Node(e & 0xffffff, m); if (e & 0x2000000) break; } break;
    }
}
void R3d::Model(u32 at, const Mat &m) {
    if (nodeAlpha <= 0 || !at) return;
    if (mats.empty() || memcmp(&mats.back(), &m, sizeof m)) mats.push_back(m);
    insts.push_back({at, (u32)mats.size() - 1, tx, ty, page, (u8)vi, nodeAlpha, scale, colours});
}
void R3d::Node(u32 at, const Mat &up) {
    if (++deep > 200) { deep--; return; }
    for (int k = 0; k < 20000; k++) {
        u32 w[10]; for (int i = 0; i < 10; i++) w[i] = Cull(at + i);
        nodes++; if (!(w[0] & 3) || (w[0] & 0x300) == 0x300) break;
        const u32 next = w[8] & 0x1ffffff; const bool more = !((w[0] & 7) == 6 && !(w[0] >> 28 & 1)) && !(next & 0x1000000) && next;
        // (the chip's own order is the next ones first; it only matters to what is see-through)
        if (w[0] & 4) colours = ((w[3] >> 19) | (w[7] >> 28) << 13 | (w[8] >> 25) << 17) & 0xfffff;
        const float a0 = nodeAlpha, s0 = scale; const u16 x0 = tx, y0 = ty; const u8 p0 = page; const bool c0 = noCull;
        if (w[1] & 1) scale = F32(w[1] & ~3u); if (w[1] & 2) noCull = true;
        if (w[2] & 0x8000) tx = 32 * (w[2] >> 7 & 63), ty = 32 * (w[2] & 31), page = w[2] >> 14 & 1;
        Mat m = up;
        if (w[0] & 0x10) { const float t[3] = {F32(w[4]), F32(w[5]), F32(w[6])}; for (int r = 0; r < 3; r++) m.m[r][3] += up.m[r][0] * t[0] + up.m[r][1] * t[1] + up.m[r][2] * t[2]; }
        else if (const u32 i = w[3] & 0xfff) { Mat n; const u32 b = mbase + 12 * i; for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) n.m[r][c] = CullF(b + (c == 3 ? r : 3 + 3 * r + c)); m = Mul(up, n); }
        if (w[0] & 0x80) for (int c = 0; c < 3; c++) { float l = 0; for (int r = 0; r < 3; r++) l += m.m[r][c] * m.m[r][c]; l = std::sqrt(l); for (int r = 0; r < 3; r++) m.m[r][c] = coord.m[r][c] * l; }
        const float x = m.m[0][3], y = m.m[1][3], z = m.m[2][3], cr = Small(w[9]) * scale, br = Small(w[9] >> 16) * scale; const float *q = v->clip;
        const bool out = z * q[0] - x * q[1] > cr || z * q[2] + y * q[3] > cr || z * q[4] - x * q[5] > cr || z * q[6] + y * q[7] > cr;
        const u32 li = w[3] >> 12 & 127; const bool flat = li == 127; float lod = INFINITY; if (!noCull && !flat) { const float d = std::sqrt(x * x + y * y + z * z); lod = d > 0 ? br / d : INFINITY; }
        const u32 L = lods + li * 8;
        if (noCull || (!out && (flat || lod >= CullF(L + 6)))) {
            auto Fade = [&](int k) { const float b = CullF(L + 2 * k + 1) * (lod - CullF(L + 2 * k)); return !(b < 1) || lod == INFINITY ? 1.f : b < 0 ? 0.f : b; };
            const u32 ch = w[7] & 0x7ffffff;
            if (w[0] & 8) {
                u32 e[4]; for (int i = 0; i < 4; i++) e[i] = Cull(ch + i);
                int i = 0; while (i < 3 && !(lod >= CullF(L + 2 * i) && e[i] & 0x1000000)) i++;
                float a = Fade(i); a = a > 31 / 32.f ? 1 : a < 1 / 32.f ? 0 : a; const float P = nodeAlpha;
                auto Go = [&](u32 t) { if (ch & 0x1000000) Model(t & 0xffffff, m); else Node(t & 0xffffff, m); };
                nodeAlpha = P * a; Go(e[i]); if (a < 1 && i != 3) nodeAlpha = P * (1 - a), Go(e[i + 1]);
            } else { nodeAlpha *= flat ? 1 : Fade(3); Child(ch, m, 0); }
        } else culled++;
        nodeAlpha = a0; scale = s0; tx = x0; ty = y0; page = p0; noCull = c0;
        if (!more) break; at = next;
    }
    deep--;
}
// ---- textures: laid out in the chip's memory as it does it, 8 x 8 at a time ----
void R3d::Upload(u32 at, u32 h, const u8 *from) {
    static const int X[12] = {0, 1024, 1536, 1792, 1920, 1984, 2016, 2032, 2040, 2044, 2046, 2047}, Y[11] = {0, 512, 768, 896, 960, 992, 1008, 1016, 1020, 1022, 1023};
    const int type = h >> 24; if (type > 2) return;
    int x = 32 * (h & 63), y = 32 * (h >> 7 & 31), w = 32 << (h >> 14 & 7), t = 32 << (h >> 17 & 7); const int pg = (h >> 20 & 1) * 1024; u32 k = 0; texGen++;
    // (a texture's smaller copies often come after it, on their own: whatever was made of it before them is old then)
    if (type == 2) for (int j = (y + pg) >> 5; j <= (y + pg + t - 1) >> 5; j++) for (int i = x >> 5; i <= (x + w - 1) >> 5; i++) texWhen[j & 63][i & 63] = texGen;
    auto Get = [&](u32 i) -> u32 { if (from) return __builtin_bswap16(B16(from + 2 * i)); const u32 a = at + (i >> 1); return Word(a) >> 16 * (i & 1) & 0xffff; };
    for (int L = 0; L < 11; L++) {
        if (L == 0 ? type != 2 : true) {
            const int x0 = X[L] + (x >> L), y0 = Y[L] + (y >> L) + pg, a = w < 8 ? w : 8, b = t < 8 ? t : 8;
            for (int j = 0; j < t; j += b) for (int i = 0; i < w; i += a) {
                for (int yy = 0; yy < b; yy++) for (int xx = 0; xx < a; xx++) {
                    u16 &d = tex[((y0 + j + yy) & 2047) * 2048 + ((x0 + i + xx) & 2047)];
                    if (h >> 23 & 1) d = Get(k + (yy >> 1) * 2 * a + (xx >> 1) * 4 + (yy & 1) * 2 + ((xx & 1) ^ 1));
                    else { const int q = (yy ^ 1), p = (xx ^ 1), D = (q >> 1) * 2 * a + (p >> 1) * 4 + (q & 1) * 2 + ((p & 1) ^ 1); const u32 c = Get(k + D / 2) >> 8 * ((xx & 1) ^ 1) & 255; if (h >> 21 & 1) d = (d & 0xff00) | c; if (h >> 22 & 1) d = (d & 0xff) | c << 8; }
                }
                k += h >> 23 & 1 ? a * b : std::max(1, a * b / 2);
            }
            for (int j = y0 >> 5; j <= (y0 + t - 1) >> 5; j++) for (int i = x0 >> 5; i <= (x0 + w - 1) >> 5; i++) texWhen[j & 63][i & 63] = texGen;
        }
        if (type == 1 || !(w >= 4 && t >= 4)) break; w /= 2, t /= 2; if (L == 0 && type == 2) k = 0;
    }
}
