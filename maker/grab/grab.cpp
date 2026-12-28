// SPDX-License-Identifier: GPL-3.0-only
// The channel's picture, from the player's own ROMs: the game is run up to its title, unseen, and that is drawn (in software, as the board would).
//   grab ROMS.raw OUTDIR      (made by tools/mkpak_lostwsga.py)  writes banner.bin and icon.bin, the pixels as the Wii's textures have them, and
//                             icon.rgb, 128 x 48, for the Homebrew Channel
//   grab aes KEY IV IN OUT    AES-128-CBC, for the WAD (FIPS 197)
#include "soft.h"
#include "lw_settings.h"
#include "interp.h"
enum { kTitle = 3100, kW = 496, kH = 384, kPiece = 65537 };
static u8 *Read(const char *p, size_t &n) { FILE *f = fopen(p, "rb"); if (!f) return nullptr; fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); u8 *b = (u8 *)malloc(n + 16); const bool ok = b && fread(b, 1, n, f) == n; fclose(f); return ok ? b : nullptr; }
static bool Write(const std::string &p, const void *b, size_t n) { FILE *f = fopen(p.c_str(), "wb"); if (!f) return false; const bool ok = fwrite(b, 1, n, f) == n; return !fclose(f) && ok; }
// ---- the picture at another size: (x0, y0) of it at the new one's corner, `step` of its dots to a new one; past its edges it is mirrored ----
static Soft so;
static void Dot(float x, float y, float *o) {
    auto M = [](int v, int n) { v = v < 0 ? -1 - v : v; v %= 2 * n; return v < n ? v : 2 * n - 1 - v; };
    x -= .5f, y -= .5f; const int X = (int)std::floor(x), Y = (int)std::floor(y); const float u = x - X, v = y - Y;
    for (int i = 0; i < 3; i++) o[i] = (so.c[M(Y, kH)][M(X, kW)][i] * (1 - u) + so.c[M(Y, kH)][M(X + 1, kW)][i] * u) * (1 - v) + (so.c[M(Y + 1, kH)][M(X, kW)][i] * (1 - u) + so.c[M(Y + 1, kH)][M(X + 1, kW)][i] * u) * v;
}
static std::vector<u8> Size(int w, int h, float x0, float y0, float step) {
    std::vector<u8> o(w * h * 3); const int N = step > 1 ? 8 : 2;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float t[3] = {}, q[3]; for (int k = 0; k < N * N; k++) { Dot(x0 + (x + (k % N + .5f) / N) * step, y0 + (y + (k / N + .5f) / N) * step, q); for (int i = 0; i < 3; i++) t[i] += q[i]; }
        for (int i = 0; i < 3; i++) o[(y * w + x) * 3 + i] = (u8)std::max(0.f, std::min(255.f, t[i] / (N * N) + .5f)); }
    return o;
}
static std::vector<u8> Texture(const std::vector<u8> &p, int w, int h) { // RGB565, in blocks of 4 x 4
    std::vector<u8> o; for (int by = 0; by < h; by += 4) for (int bx = 0; bx < w; bx += 4) for (int y = by; y < by + 4; y++) for (int x = bx; x < bx + 4; x++) { const u8 *q = &p[(y * w + x) * 3]; const int d = (int)("\0\10\2\12\14\4\16\6\3\13\1\11\17\7\15\5"[(y & 3) * 4 + (x & 3)]) - 8; // (a little noise against bands)
        const int r = std::max(0, std::min(255, q[0] + d / 2)) >> 3, g = std::max(0, std::min(255, q[1] + d / 4)) >> 2, b = std::max(0, std::min(255, q[2] + d / 2)) >> 3; const u16 v = (u16)(r << 11 | g << 5 | b); o.push_back(v >> 8); o.push_back((u8)v); }
    return o;
}
static int Aes(char **v) {
    static u8 S[256]; u8 p = 1, q = 1; do { p = p ^ (u8)(p << 1) ^ (p & 0x80 ? 0x1b : 0); q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 9; auto R = [&](int n) { return (u8)(q << n | q >> (8 - n)); }; S[p] = q ^ R(1) ^ R(2) ^ R(3) ^ R(4) ^ 0x63; } while (p != 1); S[0] = 0x63;
    u8 k[176], iv[16]; for (int i = 0; i < 16; i++) { unsigned a, b; if (sscanf(v[2] + 2 * i, "%2x", &a) != 1 || sscanf(v[3] + 2 * i, "%2x", &b) != 1) return 2; k[i] = (u8)a, iv[i] = (u8)b; }
    u8 rc = 1; for (int i = 16; i < 176; i += 4) { u8 t[4]; memcpy(t, k + i - 4, 4); if (i % 16 == 0) { const u8 a = t[0]; t[0] = S[t[1]] ^ rc, t[1] = S[t[2]], t[2] = S[t[3]], t[3] = S[a]; rc = (u8)(rc << 1) ^ (rc & 0x80 ? 0x1b : 0); } for (int j = 0; j < 4; j++) k[i + j] = k[i + j - 16] ^ t[j]; }
    size_t n; u8 *d = Read(v[4], n); if (!d || n & 15) return 2;
    for (size_t at = 0; at < n; at += 16) {
        u8 *s = d + at; for (int i = 0; i < 16; i++) s[i] ^= iv[i] ^ k[i];
        for (int r = 1; r <= 10; r++) { u8 t[16]; for (int i = 0; i < 16; i++) t[i] = S[s[(i + 4 * (i & 3)) & 15]]; for (int c = 0; c < 16; c += 4) { const u8 *a = t + c; const u8 x = a[0] ^ a[1] ^ a[2] ^ a[3]; for (int i = 0; i < 4; i++) { const u8 e = a[i] ^ a[(i + 1) & 3]; s[c + i] = (r < 10 ? a[i] ^ x ^ (u8)(e << 1) ^ (e & 0x80 ? 0x1b : 0) : a[i]) ^ k[16 * r + c + i]; } } }
        memcpy(iv, s, 16);
    }
    return Write(v[5], d, n) ? 0 : 2;
}
int main(int c, char **v) {
    if (c == 6 && !strcmp(v[1], "aes")) return Aes(v);
    if (c != 3) return fprintf(stderr, "grab ROMS.raw OUTDIR\n"), 1;
    static u8 *raw; size_t n; raw = Read(v[1], n); if (!raw || n != (size_t)kPiece * (32 + 8 + 128 + 512 + 1024)) return fprintf(stderr, "the game's data could not be read\n"), 1;
    static u8 crom[0x200000]; for (int i = 0; i < 32; i++) memcpy(crom + i * 65536, raw + (size_t)i * kPiece + 1, 65536);
    auto N = [](u32 z) { return (u8 *)calloc(1, z); }; g_m.crom = crom; g_m.ram = N(kRam + 64); g_m.cullLo = N(kCullLo); g_m.cullHi = N(kCullHi); g_m.poly = N(kPoly); g_m.tile = N(0x120000); g_m.backup = N(0x20000); g_m.fifo = N(0x100000);
    s.vrom = [](u32 i) { return (const u8 *)raw + (size_t)(168 + (i & 511)) * kPiece + 1; }; g_m.piece = [](u32 i) { return (const u8 *)raw + (size_t)(680 + (i & 1023)) * kPiece + 1; }; s.tex = (u16 *)calloc(2048 * 2048, 2);
    memset(g_m.eeprom, 0xff, 128); g_m.Reset(); FirstSettings(g_m.eeprom, 1); g_m.onTexture = [](u32 a, u32 h, const u8 *p) { s.Upload(a, h, p); };
    AddSpecial(0x1182a0, 0, 0, true); AddSpecial(0x11837c, 0, 0, true); AddSpecial(0xc718, 0x4186001c, 0x60000000, false); AddSpecial(0xc72c, 0x41860008, 0x60000000, false); // (data/lostwsga.map says what they are)
    g_m.onVblank = [] { s.Parse(); if (g_m.frame != kTitle) return; g_m.tileReg[0x18] &= 0x7fffffff; so.Draw(); }; // (the first of the flat layers is the writing: PUSH START BUTTON)
    for (int f = 0; f <= kTitle; f++) { g_m.in0 = g_m.in1 = g_m.in2 = 0xff; g_m.RunFrame(); if (g_m.missing) return fprintf(stderr, "the game stopped at %x, frame %d\n", (unsigned)g_m.missing, f), 1; }
    double red = 0; for (auto &r : so.c) for (auto &p : r) red += p[0] > 150 && p[1] < 90; if (red < 3000) return fprintf(stderr, "the title was not there (%d)\n", (int)red), 1; // (the sign is mostly red)
    // the banner: 608 x 456, of which the Wii Menu's two buttons hide all below 338; the sign (from 22 to 314 of 384, its middle at 250) between 34 and 330
    const std::string o = std::string(v[2]) + "/"; const float a = 292 / 296.f; auto B = Size(608, 456, 250 - 304 * a, 22 - 34 * a, a), I = Size(128, 96, 48, 14, 404 / 128.f), H = Size(128, 48, 48, 150, 404 / 128.f);
    B = Texture(B, 608, 456), I = Texture(I, 128, 96); if (!Write(o + "banner.bin", B.data(), B.size()) || !Write(o + "icon.bin", I.data(), I.size()) || !Write(o + "icon.rgb", H.data(), H.size())) return fprintf(stderr, "no room to write\n"), 1;
    return 0;
}
