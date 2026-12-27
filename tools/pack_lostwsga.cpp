// Packs The Lost World's ROMs, put together by mkpak_lostwsga.py, into the one file the Wii reads: LZ4 blocks (Yann Collet's format) of 64 KB.
//   pack_lostwsga IN OUT      SPDX-License-Identifier: GPL-3.0-only
// IN: for each piece a byte (0: to be packed, 1: to stay as it is) and its 64 KB
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
typedef uint8_t u8; typedef uint32_t u32;
enum { kPiece = 0x10000 };
static u32 More(u32 n) { return n < 15 ? 0 : 1 + (n - 15) / 255; } // (bytes beside the four bits, for a count)
static std::vector<u8> Pack(const u8 *s) { // the cheapest way through: from the end back, for each place the best that can be done there
    const int N = kPiece; static int head[65536], prev[kPiece]; std::fill(head, head + 65536, -1);
    static std::vector<std::pair<int, int>> way[kPiece]; // (the matches there: length, how far back; each longer than the ones before)
    for (int i = 0; i < N; i++) {
        way[i].clear(); prev[i] = -1; if (i + 4 > N) continue;
        u32 v; memcpy(&v, s + i, 4); const u32 h = v * 2654435761u >> 16; int best = 3, tries = 256, lim = N - 5 - i;
        if (i < N - 12) for (int j = head[h]; j >= 0 && tries--; j = prev[j]) {
            if (s[j + best] != s[i + best] || i - j > 65535) continue;
            int n = 0; while (n < lim && s[j + n] == s[i + n]) n++;
            if (n > best) { best = n; way[i].push_back({n, i - j}); if (n >= lim || n > 2000) break; }
        }
        prev[i] = head[h]; head[h] = i;
    }
    static u32 cost[kPiece + 1]; static int len[kPiece + 1], back[kPiece + 1], lits[kPiece + 1]; cost[N] = 0; lits[N] = 0; len[N] = 0;
    for (int i = N - 1; i >= 0; i--) {
        const int l = lits[i + 1] + 1; cost[i] = cost[i + 1] + 1 + (More(l) - More(l - 1)); lits[i] = l; len[i] = 0;
        int from = 4;
        for (auto &m : way[i]) {
            const int lo = m.first - from > 64 ? m.first - 64 : from; for (int n = lo; n <= m.first; n++) { const u32 c = 3 + More(n - 4) + cost[i + n]; if (c <= cost[i]) cost[i] = c, len[i] = n, back[i] = m.second, lits[i] = 0; }
            from = m.first + 1;
        }
    }
    std::vector<u8> o; int i = 0;
    auto Count = [&](u32 n) { if (n < 15) return; n -= 15; while (n >= 255) o.push_back(255), n -= 255; o.push_back((u8)n); };
    while (true) {
        int j = i; while (j < N && !len[j]) j++;
        const u32 l = j - i, m = j < N ? len[j] - 4 : 0; o.push_back((u8)(std::min(l, 15u) << 4 | std::min(m, 15u))); Count(l); o.insert(o.end(), s + i, s + j);
        if (j >= N) break;
        o.push_back((u8)back[j]); o.push_back((u8)(back[j] >> 8)); Count(m); i = j + len[j];
    }
    return o;
}
static bool Good(const std::vector<u8> &p, const u8 *want) { // unpacked again, as a check
    std::vector<u8> d; size_t i = 0;
    while (i < p.size()) {
        const u32 t = p[i++]; u32 n = t >> 4; if (n == 15) { u32 b; do b = p[i++], n += b; while (b == 255); }
        d.insert(d.end(), p.begin() + i, p.begin() + i + n); i += n; if (i >= p.size()) break;
        const u32 back = p[i] | p[i + 1] << 8; i += 2; n = (t & 15) + 4; if (n == 19) { u32 b; do b = p[i++], n += b; while (b == 255); }
        if (!back || back > d.size()) return false; while (n--) d.push_back(d[d.size() - back]);
    }
    return d.size() == kPiece && !memcmp(d.data(), want, kPiece);
}
int main(int c, char **v) {
    if (c < 3) return puts("pack_lostwsga IN OUT"), 1;
    FILE *f = fopen(v[1], "rb"), *o = fopen(v[2], "wb"); if (!f || !o) return puts("cannot open the files"), 1;
    fseek(f, 0, SEEK_END); const u32 n = (u32)(ftell(f) / (kPiece + 1)); fseek(f, 0, SEEK_SET);
    std::vector<u8> head(kPiece); static u8 b[kPiece + 1]; u32 at = 0; if (16 + 8 * n > kPiece) return 1;
    auto Put = [&](u32 k, u32 x) { head[k] = x >> 24; head[k + 1] = x >> 16; head[k + 2] = x >> 8; head[k + 3] = x; };
    fwrite(head.data(), 1, kPiece, o);
    for (u32 i = 0; i < n; i++) {
        if (fread(b, 1, sizeof b, f) != sizeof b) return puts("IN ends too soon"), 1;
        const u8 *p = b + 1; u32 len = kPiece; const bool same = !memcmp(p, p + 1, kPiece - 1);
        if (!b[0] && same && (p[0] == 0 || p[0] == 0xff)) len = p[0] ? 1 : 0;
        else {
            std::vector<u8> q; if (!b[0]) { q = Pack(p); if (!Good(q, p)) return printf("piece %u: packed wrongly\n", i), 1; }
            if (!q.empty() && q.size() < kPiece - 1024) len = (u32)q.size(), fwrite(q.data(), 1, len, o); else fwrite(p, 1, kPiece, o);
        }
        Put(16 + 8 * i, at); Put(20 + 8 * i, len);
        if (len > 1) { at += len; const u8 no[32] = {}; const u32 k = -at & 31; fwrite(no, 1, k, o); at += k; }
        if (i % 128 == 127) printf("  %u of %u pieces\n", i + 1, n), fflush(stdout);
    }
    memcpy(head.data(), "LWPAK001", 8); Put(8, n); Put(12, at); fseek(o, 0, SEEK_SET); fwrite(head.data(), 1, kPiece, o); fclose(o);
    printf("%s: %.1f MB\n", v[2], (at + kPiece) / 1048576.0);
}
