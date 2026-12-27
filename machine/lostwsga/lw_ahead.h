// What the stage is about to show, made before it is shown: a cut to another place wants thirty new models in one picture, and that is too much for one.
// It knows the order in which each stage first shows its models (lw_ahead_list.cpp, recorded), sees where in it the game is, and makes the next
// ones with the time each picture leaves over.  SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "draw.h"
struct AheadModel { u32 at, colours; u16 words, lines; };   // (words: in the ROM; lines: of 32 bytes, its lists)
struct AheadStage { const AheadModel *models; u32 count, runs; struct { const u16 *order; u32 count; } run[7]; };
extern const AheadStage kAhead[6];                          // (as lw_store.h's stages: 0 the title, nothing)
struct Ahead {
    enum { kWindow = 90, kMostModels = 2048, kMostRuns = 7 };
    void Frame(const R3d &s, Draw &d, int stage, int next); // after the picture is made: what is new in it
    // In the time left: until now() says `until` (microseconds). The graphics chip must be done with the last picture
    void Work(Draw &d, u32 until, u32 (*now)());
    u32 lists = 0, textures = 0, ready = 0;                 // (made ahead; ready: new models that were there when they were wanted)
    u32 news = 0;
private:
    struct Place { int stage = -1; u32 at[kMostRuns]; u8 shown[kMostModels], done[kMostModels]; u16 pos[kMostRuns][kMostModels]; } m_p[2]; u16 m_hash[4096]; // (done: 1 its lists, 2 its textures too)
    const AheadModel *m_half = nullptr; float m_perTexKb = 400; u32 m_texGen = 0; bool m_idle = false;
    void Go(Place &p, int stage); int Name(u32 at, u32 colours) const;
};
