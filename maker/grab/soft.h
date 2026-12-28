// a picture made in software, for checks on the computer
#pragma once
#include "r3d.h"
#include <string>
#include <vector>
static R3d s;
#include <algorithm>
struct Soft {
    float c[384][496][3]; float z[384][496]; u8 st[384][496];
    static float Sh(u32 b) { return (2 * (s8)b + 1) / 255.f; }
    void Tile(int top) {
        static u8 mk[4] = {2, 3, 0, 1}; const u32 r20 = g_m.tileReg[8];
        for (int k = 0; k < 4; k++) {
            const int L = mk[k]; const u32 r = g_m.tileReg[0x18 + L]; if (!(r >> 31) || (int)(r20 >> (8 + L) & 1) != top) continue; const bool four = r20 >> (12 + L) & 1; const u32 co = g_m.tileReg[L < 2 ? 0x10 : 0x11];
            auto T = [](u32 a) { return __builtin_bswap32(B32(g_m.tile + a)); };
            for (int y = 0; y < 384; y++) {
                const u32 ms = T(0xf7000 + 4 * y) >> (L < 2 ? 16 : 0) & 0xffff; int xs = r & 0x3ff; if (r & 0x8000) { const u32 w = T(0xf6000 + 0x400 * L + (y >> 1) * 4); xs = (y & 1 ? w : w >> 16) & 0x3ff; } const int ys = r >> 16 & 511, Y = y + ys & 511;
                for (int x = 0; x < 496; x++) {
                    if ((int)(ms >> (15 - x / 32) & 1) != !(L & 1)) continue; const int X = x + xs & 511; const u32 w = T(0xf8000 + 0x2000 * L + ((Y >> 3) * 32 + (X >> 4)) * 4), e = (X & 8 ? w : w >> 16) & 0xffff; u32 p;
                    if (four) p = (e & 0x7ff0) | (T(((e & 0x3fff) << 1 | e >> 15) * 32 + (Y & 7) * 4) >> (7 - (X & 7)) * 4 & 15);
                    else p = (e & 0x7f00) | (T((e & 0x3fff) * 64 + (Y & 7) * 8 + (X & 4)) >> (3 - (X & 3)) * 8 & 255);
                    const u32 q = T(0x100000 + p * 4); if (q & 0x8000) continue; const int R[3] = {(int)(q & 31), (int)(q >> 5 & 31), (int)(q >> 10 & 31)};
                    for (int i = 0; i < 3; i++) c[y][x][i] = std::max(0, std::min(255, R[i] * 255 / 31 + 2 * (s8)(co >> 8 * i)));
                }
            }
        }
    }
    struct V { float x, y, z, n[3], u, v, l; };
    static void Texel(u16 t, int f, float *o) {
        auto G = [&](float l, float a) { o[0] = o[1] = o[2] = l; o[3] = a; };
        switch (f) {
        case 0: o[0] = (t >> 10 & 31) / 31.f, o[1] = (t >> 5 & 31) / 31.f, o[2] = (t & 31) / 31.f, o[3] = !(t >> 15); break;
        case 1: G((t & 15) / 15.f, (t >> 4 & 15) / 15.f); break; case 2: G((t >> 4 & 15) / 15.f, (t & 15) / 15.f); break; case 3: G((t >> 8 & 15) / 15.f, (t >> 12) / 15.f); break; case 4: G((t >> 12) / 15.f, (t >> 8 & 15) / 15.f); break;
        case 5: G((t & 255) / 255.f, (t & 255) != 255); break; case 6: G((t >> 8) / 255.f, (t >> 8) != 255); break;
        case 7: o[0] = (t >> 12) / 15.f, o[1] = (t >> 8 & 15) / 15.f, o[2] = (t >> 4 & 15) / 15.f, o[3] = (t & 15) / 15.f; break;
        default: { const int n = t >> 4 * (f - 8) & 15; G(n / 15.f, n != 15); }
        }
    }
    void Poly(const View &w, const Inst &in, const u32 *h, V *q, int n, int pass) {
        const u32 h6 = h[6]; const bool tex = h6 & 0x400, atest = h6 >> 31, talpha = h6 & 7, light = !(h6 >> 16 & 1); float al = h6 >> 23 & 1 ? 1 : (h6 >> 18 & 31) / 32.f; if ((h[0] & 0x300) == 0x300) return; if (h[0] & 0x200 && !(h[0] & 0x100)) al /= 2; al *= in.alpha; const bool blend = al < 1 || talpha;
        if (pass == 0 && al < 1) return; if (pass == 1 && !blend) return; if (al <= 0) return;
        float rgb[3]; u32 cc = h[4] >> 8; if (!(h[1] & 2)) cc = s.Word(s.colours + (cc & 0xfff)) ; for (int i = 0; i < 3; i++) rgb[i] = (cc >> (16 - 8 * i) & 255) / 255.f * (h[4] & 128 ? 16 : 1);
        const int tw = 32 << ((h[3] >> 3 & 7) > 5 ? 0 : h[3] >> 3 & 7), th = 32 << ((h[3] & 7) > 5 ? 0 : h[3] & 7), tx = 32 * ((h[4] & 31) << 1 | (h[5] >> 7 & 1)) + in.texX, ty = 32 * (h[5] & 31) + in.texY, pg = (h[4] >> 6 & 1) ^ in.page; int fm = h6 >> 7 & 7; if (atest && fm >= 1 && fm <= 4) fm += 7; const float us = h[1] & 64 ? 1 : 1 / 8.f, fogI = (h6 >> 11 & 31) / 16.f;
        V p[16]; int m = 0; for (int i = 0; i < n; i++) { const V &a = q[i], &b = q[(i + 1) % n]; const float da = -a.z - .1f, db = -b.z - .1f; if (da >= 0) p[m++] = a; if ((da >= 0) != (db >= 0)) { const float t = da / (da - db); V r; for (int k = 0; k < 9; k++) ((float *)&r)[k] = ((float *)&a)[k] + t * (((float *)&b)[k] - ((float *)&a)[k]); p[m++] = r; } }
        if (m < 3) return; float X[16], Y[16], I[16]; for (int i = 0; i < m; i++) { I[i] = 1 / -p[i].z; X[i] = w.x + w.w * (p[i].x * I[i] - w.left) / (w.right - w.left); Y[i] = w.y + w.h * (w.top - p[i].y * I[i]) / (w.top - w.bottom); }
        for (int k = 1; k + 1 < m; k++) {
            const int a = 0, b = k, d = k + 1; const float A = (X[b] - X[a]) * (Y[d] - Y[a]) - (X[d] - X[a]) * (Y[b] - Y[a]); if (A == 0) continue;
            const int x0 = std::max<float>(std::max(0, w.x), std::floor(std::min({X[a], X[b], X[d]}))), x1 = std::min<float>(std::min(495, w.x + w.w - 1), std::ceil(std::max({X[a], X[b], X[d]}))), y0 = std::max<float>(std::max(0, w.y), std::floor(std::min({Y[a], Y[b], Y[d]}))), y1 = std::min<float>(std::min(383, w.y + w.h - 1), std::ceil(std::max({Y[a], Y[b], Y[d]})));
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                const float fx = x + .5f, fy = y + .5f; float wb = ((fx - X[a]) * (Y[d] - Y[a]) - (X[d] - X[a]) * (fy - Y[a])) / A, wd = ((X[b] - X[a]) * (fy - Y[a]) - (fx - X[a]) * (Y[b] - Y[a])) / A, wa = 1 - wb - wd; if (wa < 0 || wb < 0 || wd < 0) continue;
                const float iz = wa * I[a] + wb * I[b] + wd * I[d]; const bool decal = h6 & 8; if (iz * (decal ? 1.002f : 1) < z[y][x] || (decal && st[y][x])) continue; auto At = [&](float V::*f) { return (wa * p[a].*f * I[a] + wb * p[b].*f * I[b] + wd * p[d].*f * I[d]) / iz; };
                float o[4] = {1, 1, 1, 1}; if (tex) {
                    float u = At(&V::u) * us, v = At(&V::v) * us; int U = (int)std::floor(u), W = (int)std::floor(v); if (h[2] & 2 && U & tw) U = ~U; if (h[2] & 1 && W & th) W = ~W; U &= tw - 1, W &= th - 1; Texel(s.tex[((ty + W & 1023) + 1024 * pg) * 2048 + (tx + U & 2047)], fm, o); if (!talpha && !atest) o[3] = 1; }
                if (atest && o[3] < .13f) continue; float aa = al * o[3]; if (pass == 0 && talpha && aa < 1) continue; if (pass == 1 && talpha && aa >= 1) continue; if (aa < 1 / 32.f) continue;
                float li = light ? At(&V::l) : h[1] & 32 && !(h[1] & 8) ? 1 + At(&V::l) + w.ambient : 1.5f; if (light) li = std::max(0.f, std::min(1.f, li)) * w.sunI + w.ambient; const float fg = std::min(1.f, std::max(0.f, w.fogStart + w.fogDensity / iz)) * fogI;
                z[y][x] = iz; if (decal) st[y][x] = 1; for (int i = 0; i < 3; i++) { float e = std::min(1.f, o[i] * rgb[i] * li); e = e + (w.fogRgb[i] / 255.f * w.fogAmbient - e) * fg; c[y][x][i] += (e * 255 - c[y][x][i]) * aa; }
            }
        }
    }
    void Draw() {
        memset(c, 0, sizeof c); Tile(0);
        for (int pri = 0; pri < 4; pri++) { const View *b = nullptr; for (auto &w : s.views) if (w.pri == pri && w.scrollFog && (!b || w.scrollFog > b->scrollFog)) b = &w; if (!b) continue; for (int y = std::max(0, b->y); y < std::min(384, b->y + b->h); y++) for (int x = std::max(0, b->x); x < std::min(496, b->x + b->w); x++) for (int i = 0; i < 3; i++) c[y][x][i] += (b->fogRgb[i] * b->fogAmbient - c[y][x][i]) * b->scrollFog / 255.f; break; }
        for (int pri = 0; pri < 4; pri++) for (int hi = 0; hi < 2; hi++) { memset(z, 0, sizeof z); memset(st, 0, sizeof st);
            for (int pass = 0; pass < 2; pass++) for (auto &in : s.insts) {
                const View &w = s.views[in.view]; if (w.pri != pri) continue; const Mat &M = s.mats[in.mat]; u32 a = in.model; static V pv[4]; u32 h[7];
                for (int k = 0; k < 20000; k++) {
                    for (int i = 0; i < 7; i++) h[i] = s.Word(a + i); if (!h[6]) break; a += 7; const int n = h[0] & 64 ? 4 : 3; V q[4]; int j = 0; for (int i = 0; i < 4; i++) if (h[0] >> i & 1 && j < 4) q[j++] = pv[i];
                    for (; j < n; j++, a += 4) { const u32 x = s.Word(a), y = s.Word(a + 1), z = s.Word(a + 2), t = s.Word(a + 3); q[j] = {((s32)x >> 8) / 2048.f, ((s32)y >> 8) / 2048.f, ((s32)z >> 8) / 2048.f, {Sh(x), Sh(y), Sh(z)}, (float)(t >> 16), (float)(t & 0xffff), 0}; }
                    memcpy(pv, q, sizeof q); const float F[3] = {((s32)h[1] >> 8) / 4194304.f, ((s32)h[2] >> 8) / 4194304.f, ((s32)h[3] >> 8) / 4194304.f};
                    if ((h[6] >> 4 & 1) != hi) { if (h[1] & 4) break; continue; }
                    V r[4]; for (int i = 0; i < n; i++) { const float *g = h[1] & 8 ? q[i].n : F; const float P[3] = {q[i].x, q[i].y, q[i].z}; float o[3], nn[3]; for (int e = 0; e < 3; e++) o[e] = M.m[e][0] * P[0] + M.m[e][1] * P[1] + M.m[e][2] * P[2] + M.m[e][3], nn[e] = (M.m[e][0] * g[0] + M.m[e][1] * g[1] + M.m[e][2] * g[2]) / in.scale; r[i] = {o[0], o[1], o[2], {}, q[i].u, q[i].v, nn[0] * w.sun[0] + nn[1] * w.sun[1] + nn[2] * w.sun[2]}; if (h[1] & 32 && !(h[1] & 8)) r[i].l = h[0] & 128 ? (u8)(s8)std::lround((q[i].n[0] * 255 - 1) / 2) / 255.f : q[i].n[0]; }
                    float N[3]; for (int e = 0; e < 3; e++) N[e] = M.m[e][0] * F[0] + M.m[e][1] * F[1] + M.m[e][2] * F[2]; const bool back = N[0] * r[0].x + N[1] * r[0].y + N[2] * r[0].z > 0;
                    if (!back || h[1] & 16) { if (back) for (int i = 0; i < n; i++) r[i].l = -r[i].l; Poly(w, in, h, r, n, pass); }
                    if (h[1] & 4) break;
                } } }
        Tile(1);
    }
    void Save(const char *f) { FILE *o = fopen(f, "wb"); fprintf(o, "P6 496 384 255\n"); for (auto &r : c) for (auto &p : r) for (float v : p) fputc((int)v, o); fclose(o); }
};
