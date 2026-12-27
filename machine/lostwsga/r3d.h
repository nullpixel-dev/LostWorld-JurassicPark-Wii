// The Real3D's scene: walked each frame into a list of models to draw, with their places.  SPDX-License-Identifier: GPL-3.0-only
// What its memory means: Supermodel's Real3D.cpp and New3D (GPL-3.0; Bart Trzynadlowski, Ian Curtis), MAME's model3_v.cpp (BSD-3-Clause), and
// snicolast's description of it in LostWorldNative (MIT).
#pragma once
#include "ppc.h"
#include <vector>
struct Mat { float m[3][4]; };                             // rows; the last column is where to
struct View { float left, right, bottom, top; int x, y, w, h, pri; float sun[3], sunI, ambient, fogStart, fogDensity, fogAmbient; u8 fogRgb[3], scrollFog; float clip[8]; };
struct Inst { u32 model, mat; u16 texX, texY; u8 page, view; float alpha, scale; u32 colours; };
struct R3d {
    std::vector<View> views; std::vector<Mat> mats; std::vector<Inst> insts;
    u32 colours = 0x400;                                   // where the colour table is (words of polygon memory); it stays from frame to frame
    u32 table = 0;                                         // (the one a model being made takes its colours from)
    u32 nodes = 0, culled = 0;
    const u8 *(*vrom)(u32 piece) = nullptr;                // 64 KB of the models' and textures' ROM
    u16 *tex;                                              // 2048 x 2048 texels as they are in the chip
    u32 texGen = 1; u32 texWhen[64][64] = {};              // when each 32 x 32 of it was last written
    void Upload(u32 at, u32 header, const u8 *from);
    void Parse();
    u32 Word(u32 at) const { return at < kPoly / 4 ? __builtin_bswap32(B32(g_m.poly + 4 * at)) : at < 0x100000 ? 0 : __builtin_bswap32(B32(vrom(at >> 14 & 511) + (at & 0x3fff) * 4)); }
private:
    View *v; int vi; u32 mbase, lods; Mat coord; float nodeAlpha, scale; u16 tx, ty; u8 page; bool noCull; int deep;
    void ViewAt(u32 at); void Node(u32 at, const Mat &m); void Child(u32 p, const Mat &m, u32 mat); void Model(u32 at, const Mat &m);
    static u32 Cull(u32 a) { a &= 0xffffff; return a < kCullLo / 4 ? __builtin_bswap32(B32(g_m.cullLo + 4 * a)) : (a & 0xfc0000) == 0x800000 && (a & 0x3ffff) < kCullHi / 4 ? __builtin_bswap32(B32(g_m.cullHi + 4 * (a & 0x3ffff))) : 0; }
    static float CullF(u32 a) { return F32(Cull(a)); }
};
