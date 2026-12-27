// The Real3D's models made into lists for the Wii's graphics chip, once each, and its textures into that chip's own formats.
// SPDX-License-Identifier: GPL-3.0-only      (whose facts: r3d.h)
#pragma once
#include "r3d.h"
enum { kSolid = 0, kSeen = 1, kPasses = 2 };                // (solid ones first, then what can be seen through)
enum { kUnlit = 1, kHoles = 2, kSoft = 4, kLayerB = 8, kFixed = 16 };    // (fixed: a light of its own in its colour, one and that halved; the room's light on top. holes: its texture has texels that are not there; soft: its texture's own thickness counts)
struct Batch { u32 tex; u16 state; u8 pass; u8 fog; u32 at, bytes; }; // tex: TexKey, ~0 none; at: in the arena, 32 bytes a line; fog: sixteenths
struct Made { u32 model, from, size, first, count, gen, end, colours, used, tints; u32 span, sum; }; // (tints: how many Tints lie behind its lists; ~0: they cannot say it all)
struct Tint { u32 at; u16 from; u8 alpha, corners; };          // (a polygon's colour that comes from the table: where its first corner has it, which one, how many corners) // (colours: which table it took some from, or 0) // (gen: of polygon memory, or 0: from ROM, for good)
// A corner in the lists: x y z (floats), its normal (three times 16 bits, 14 of them a fraction), its colour (four bytes), u v (16 bits each, in texels or eighths)
enum { kCorner = 26, kQuads = 0x80, kTris = 0x90 };
struct Tex { u32 key, gen; u8 *data; u32 size, used; u8 fmt, levels; u16 w, h; bool mirrorU, mirrorV; u32 id; };
enum { kI4 = 0, kI8 = 1, kIA4 = 2, kIA8 = 3, kRGB5A3 = 5 };
static inline float TexScale(u32 key) { return key >> 31 ? 1.0f : 0.125f; }
struct ListPol { bool table; u16 from; u32 key; u16 state; u8 pass, fog, n; bool twice; u32 rgba; s16 face[3]; struct { float p[3]; s16 n[3]; u16 u, v; float own; } c[4]; };
struct ListJob {                                                // (one being made)
    u32 model, colours, w, tints; bool byTable, allTints, last, same; int kinds, n, i; Made *o; ListPol p, prev; Tint *ti, *tiEnd;
    struct Kind { u32 key; u16 state; u8 pass, fog; u16 quads, tris; u32 at; } kind[256]; u8 which[8192]; u8 *to[256][2];
    void Start(u32 at, u32 colours);
};
struct ListSpan { u32 from, end, first, last; u32 who; };        // (where a live one lies: these are looked through for every new one, so they are kept small and together)
struct Draw {
    R3d *r = nullptr; u32 frame = 0, compiled = 0, decoded = 0, tinted = 0, polys = 0; bool full = false, closed = false; u32 late = 0; // (closed: the chip may be reading; nothing is made till the next picture, and what is not there is left out: late counts them)
    u8 *arena = nullptr, *texArena = nullptr; u32 arenaSize = 0, texSize = 0;
    std::vector<Batch> batches;                             // (a ring: a model's are together)
    void Init(R3d &scene, u8 *a, u32 aSize, u8 *t, u32 tSize);
    void Frame();
    void Ready();                                           // (all that this frame's models want is made before the first is drawn: a list or texture in use is never written over)
    const Made *Model(u32 at, u32 colours);                             // null: nothing there
    const Tex *Texture(u32 key);                            // (null: there was no room for it)
    const Tex *TexturesFrom() const { return texs.data(); }
    bool Has(u32 at, u32 colours) { return Find(at, colours); }
    bool Ahead(u32 at, u32 colours, bool (*enough)());      // makes one before it is wanted, a bit at a time, one at once: true, it is done with. (Between pictures, and not closed)
    bool Halfway(u32 &at, u32 &colours) const { at = halfAt; colours = halfColours; return stage; }
    u32 TextureWanted(u32 key);                             // how many bytes would have to be made for it now (0: it is there)
    void (*flush)(const void *p, u32 n) = nullptr;          // (written for the graphics chip)
    void PolyWritten(u32 at) { polyGen[at >> 12 & 1023] = ++genNow; }
    u32 polyGen[1024] = {}, genNow = 1;
private:
    enum { kMade = 8192, kTexs = 1024, kBatches = 32768, kMost = 4096 };
    std::vector<Made> made; std::vector<s32> hash; std::vector<Tex> texs; std::vector<ListSpan> spans, texSpans; u32 at = 0, nextBatch = 0, nextMade = 0, texAt = 0, texId = 1;
    Made *Find(u32 at, u32 colours); void Drop(Made &m); void Kill(Tex &t); u32 When(u32 key) const; u32 Sum(u32 at, u32 end) const; bool MakeRoom(u32 size); void Recolour(const Made &m); bool Busy(const Made &m) const { return m.model != ~0u && (m.used == frame || (u32)(&m - made.data()) == pending); }
    u32 pending = ~0u, halfAt = 0, halfColours = 0; int stage = 0; bool Count(ListJob &g, bool (*enough)()); bool Place(ListJob &g, Made *again); bool Fill(ListJob &g, bool (*enough)()); const Made *Finish(ListJob &g);
    void Decode(const Tex &t, u32 key);
};
