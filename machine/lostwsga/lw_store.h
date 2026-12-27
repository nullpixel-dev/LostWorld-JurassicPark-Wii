// The Lost World's models, textures and data are 96 MB, more than the Wii has: they stay on the stick, packed in pieces of 64 KB, and what a
// stage uses is read ahead by a thread of its own, kept packed in memory, and unpacked as it is wanted.  SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ppc.h"
struct Store {
    enum { kPiece = 0x10000, kModels = 0, kData = 512, kPieces = kData + 1024, kFixed = 32 + 8 + 128, kBlock = 4096, kQueue = 64 };
    // (the file: a head of 64 KB; the program, the sound board's and its samples as they are; the pieces)
    bool Head(const u8 *h);                                    // its first 64 KB: false, it is not one of these
    // room: for packed ones, so many bytes; open: for unpacked ones, `slots` of 64 KB
    bool Init(u8 *room, u32 bytes, u8 *open, u32 slots, bool (*read)(u32 at, u8 *to, u32 n), void (*wait)());
    const u8 *Get(u32 piece);                                  // a piece: at once, if it is at hand; else it is waited for
    int Near(u32 p);                                           // 2: open, 1: at hand but packed, 0: not here (it is asked for, unless the reader has enough to do)
    void Frame(const u8 *ram);                                 // once a frame: which stage it is, and what to read next
    bool Work();                                               // the reading thread's: reads one, if one is wanted
    u32 unpacked = 0, waited = 0, reads = 0, lost = 0, inFrame = 0, worst = 0; volatile bool failed = false; int stage = -1, next = -1; // (counted; waited: for the stick)
    u32 At(u32 piece) const { return at[piece]; } u32 Length(u32 piece) const { return len[piece]; }
    bool Here(u32 p) const { return state[p] == 2; } u32 Missing(int s) const; // (how many of a stage's are not at hand)
private:
    u32 at[kPieces], len[kPieces]; volatile u8 state[kPieces]; u16 first[kPieces]; u32 used[kPieces]; s16 slotOf[kPieces]; // (state: 1 asked for, 2 here)
    u16 *m_next; u32 m_free = 0, m_blocks = 0, m_now = 1; u16 m_freeAt = 0xffff; u8 *m_room, *m_open; struct Slot { s32 piece; u32 used; } m_slot[256]; u32 m_slots = 0;
    volatile u16 m_q[kQueue]; volatile u32 m_qw = 0, m_qr = 0; bool (*m_read)(u32, u8 *, u32); void (*m_wait)(); u32 m_scan[2] = {};
    bool Ask(u32 p, bool must); void Drop(u32 p); u8 Wish(u32 p) const;
};
extern const u8 kUsedBy[Store::kPieces]; // (which stages use it, a bit each; bit 0: the title and the demonstrations)
extern Store g_store;
bool Unpack(const u8 *s, u32 n, u8 *d, u32 size); // an LZ4 block (Yann Collet's format)
