// (lw_store.h)  SPDX-License-Identifier: GPL-3.0-only
#include "lw_store.h"
Store g_store;
bool Unpack(const u8 *s, u32 n, u8 *d, u32 size) {
    const u8 *const e = s + n; u8 *const d0 = d, *const de = d + size;
    while (s < e) {
        const u32 t = *s++; u32 k = t >> 4; if (k == 15) { u32 b; do { if (s >= e) return false; b = *s++; k += b; } while (b == 255); }
        if (k > (u32)(e - s) || k > (u32)(de - d)) return false; memcpy(d, s, k); d += k; s += k; if (s >= e) break;
        if (e - s < 2) return false; const u32 back = s[0] | s[1] << 8; s += 2; k = (t & 15) + 4; if (k == 19) { u32 b; do { if (s >= e) return false; b = *s++; k += b; } while (b == 255); }
        if (!back || back > (u32)(d - d0) || k > (u32)(de - d)) return false;
        const u8 *f = d - back; if (back >= k) memcpy(d, f, k), d += k; else if (back >= 4) { while (k >= 4) memcpy(d, f, 4), d += 4, f += 4, k -= 4; while (k--) *d++ = *f++; } else while (k--) *d++ = *f++;
    }
    return d == de;
}
bool Store::Head(const u8 *h) {
    if (memcmp(h, "LWPAK001", 8) || B32(h + 8) != kFixed + kPieces) return false; const u8 *q = h + 16 + 8 * kFixed;
    for (u32 i = 0; i < kPieces; i++) { at[i] = kPiece + B32(q + 8 * i); len[i] = B32(q + 4 + 8 * i); if (len[i] > kPiece) return false; }
    return true;
}
bool Store::Init(u8 *room, u32 bytes, u8 *open, u32 slots, bool (*read)(u32, u8 *, u32), void (*wait)()) {
    m_room = room; m_open = open; m_read = read; m_wait = wait; m_blocks = bytes / kBlock; if (m_blocks > 0xfff0) m_blocks = 0xfff0; m_slots = slots > 256 ? 256 : slots;
    m_next = (u16 *)malloc(2 * m_blocks); if (!m_next || m_blocks < 64 || m_slots < 8) return false;
    for (u32 i = 0; i < m_blocks; i++) m_next[i] = i + 1 < m_blocks ? (u16)(i + 1) : 0xffff; m_freeAt = 0; m_free = m_blocks;
    for (u32 i = 0; i < kPieces; i++) state[i] = 0, first[i] = 0xffff, used[i] = 0, slotOf[i] = -1; for (Slot &q : m_slot) q = {-1, 0}; return true;
}
u8 Store::Wish(u32 p) const { return (stage >= 0 && kUsedBy[p] >> stage & 1 ? 2 : 0) | (next >= 0 && kUsedBy[p] >> next & 1 ? 1 : 0); }
void Store::Drop(u32 p) { u16 b = first[p]; while (b != 0xffff) { const u16 n = m_next[b]; m_next[b] = m_freeAt; m_freeAt = b; m_free++; b = n; } first[p] = 0xffff; state[p] = 0; }
bool Store::Ask(u32 p, bool must) { // room for it, and into the thread's list. (Only what is read ahead gives way to what is wanted: never the other way about)
    if (m_qw - m_qr >= kQueue) return false; const u32 want = (len[p] + kBlock - 1) / kBlock; const int mine = must ? 4 : Wish(p);
    while (m_free < want) {
        s32 o = -1; u8 ow = 9; for (u32 k = 0; k < kPieces; k++) if (state[k] == 2 && len[k] > 1) { const u8 w = Wish(k); if (o < 0 || w < ow || (w == ow && used[k] < used[o])) o = (s32)k, ow = w; }
        if (o < 0 || ow >= mine) return false; Drop((u32)o); lost++;
    }
    u16 *to = &first[p]; for (u32 k = 0; k < want; k++) { const u16 b = m_freeAt; m_freeAt = m_next[b]; m_next[b] = 0xffff; m_free--; *to = b; to = &m_next[b]; }
    used[p] = m_now; state[p] = 1; m_q[m_qw % kQueue] = (u16)p; __sync_synchronize(); m_qw = m_qw + 1; return true;
}
bool Store::Work() {
    if (m_qr == m_qw || failed) return false; static u8 in[kPiece + 64] __attribute__((aligned(32))); const u32 p = m_q[m_qr % kQueue];
    if (!m_read(at[p], in, (len[p] + 31) & ~31u) && !m_read(at[p], in, (len[p] + 31) & ~31u)) { failed = true; return false; }
    u16 b = first[p]; for (u32 k = 0; k < len[p]; k += kBlock, b = m_next[b]) memcpy(m_room + b * kBlock, in + k, len[p] - k < kBlock ? len[p] - k : (u32)kBlock);
    __sync_synchronize(); state[p] = 2; m_qr = m_qr + 1; reads++; return true;
}
const u8 *Store::Get(u32 p) {
    s32 s = slotOf[p]; if (s >= 0) { m_slot[s].used = ++m_now; return m_open + s * kPiece; }
    if (len[p] > 1 && state[p] != 2) { waited++; while (state[p] != 2 && !failed) { if (!state[p]) Ask(p, true); m_wait(); } }
    s = 0; for (u32 k = 1; k < m_slots; k++) if (m_slot[k].used < m_slot[s].used) s = (s32)k; Slot &q = m_slot[s]; if (q.piece >= 0) slotOf[q.piece] = -1; u8 *d = m_open + s * kPiece;
    if (len[p] <= 1) memset(d, len[p] ? 0xff : 0, kPiece);
    else if (failed && state[p] != 2) memset(d, 0, kPiece);
    else {
        static u8 one[kPiece + 64] __attribute__((aligned(32))); u16 b = first[p]; for (u32 k = 0; k < len[p]; k += kBlock, b = m_next[b]) memcpy(one + k, m_room + b * kBlock, len[p] - k < kBlock ? len[p] - k : (u32)kBlock);
        used[p] = m_now; if (len[p] == kPiece) memcpy(d, one, kPiece); else if (!Unpack(one, len[p], d, kPiece)) failed = true;
    }
    q = {(s32)p, ++m_now}; slotOf[p] = (s16)s; unpacked++; inFrame++; return d;
}
int Store::Near(u32 p) { if (slotOf[p] >= 0) return 2; if (len[p] <= 1 || state[p] == 2) return 1; if (!state[p] && m_qw - m_qr < 3) Ask(p, true); return 0; }
u32 Store::Missing(int s) const { u32 n = 0; for (u32 p = 0; p < kPieces; p++) n += s >= 0 && kUsedBy[p] >> s & 1 && len[p] > 1 && state[p] != 2; return n; }
void Store::Frame(const u8 *ram) {
    if (inFrame > worst) worst = inFrame; inFrame = 0;
    const u32 mode = B32(ram + 0x1a6164), now = ram[0x1a623c]; int s = 0, n = -1; u32 order[5]; for (int i = 0; i < 5; i++) order[i] = B32(ram + 0x1c2afc + 4 * i);
    if (mode >= 0xb && now < 5) { s = 1 + (int)now; for (int i = 0; i < 4; i++) if (order[i] == now && order[i + 1] < 5) n = 1 + (int)order[i + 1]; if (n < 0) n = now < 4 ? 2 + (int)now : 0; }
    else n = order[0] < 5 && order[1] < 5 && order[0] != order[1] ? 1 + (int)order[0] : 1;
    if (s != stage || n != next) stage = s, next = n, m_scan[0] = m_scan[1] = 0;
    for (int w = 0; w < 2; w++) { const int g = w ? next : stage; if (g < 0) continue; for (u32 &k = m_scan[w]; k < kPieces && m_qw - m_qr < 3; k++) if (kUsedBy[k] >> g & 1 && len[k] > 1 && !state[k] && !Ask(k, false)) { k = kPieces; break; } if (m_scan[w] < kPieces) return; }
}
