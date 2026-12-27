// SPDX-License-Identifier: GPL-3.0-only
// The Lost World drawn by the Wii's GX. The board's models are lists for that chip already (machine/lostwsga/draw.h): it moves them, lights
// them, turns away what faces away, fogs them and finds what is in front; the processor only says which and where. Two steps of colour:
// the texel by the polygon's own colour, then by the light, which can be more than one: it is kept halved, and doubled there.
#include "gx_lostwsga.h"
#include "gun_marks.h"
#include "gun_note.h"
#include <gccore.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
unsigned g_gxBatches, g_gxStates;
namespace {
enum { kW = 496, kH = 384, kOutW = 640, kOutH = 480 };
u8 *g_out;
GXTexObj g_outTex, g_map[4];
struct Known { u32 id; GXTexObj o; } g_known[1024];
constexpr f32 kNear = 0.1f, kFar = 12000.0f;
void Lights(const View &v) {
    const f32 l = sqrtf(v.sun[0] * v.sun[0] + v.sun[1] * v.sun[1] + v.sun[2] * v.sun[2]), k = l > 0 ? 100000.0f / l : 0;
    auto Half = [](f32 x) { return static_cast<u8>(x < 0 ? 0 : x > 2 ? 255 : x * 127.5f + 0.5f); };
    GXLightObj o;
    memset(&o, 0, sizeof o);
    const u8 s = Half(v.sunI * l), a = Half(v.ambient);
    GX_InitLightPos(&o, v.sun[0] * k, v.sun[1] * k, v.sun[2] * k);
    GX_InitLightColor(&o, GXColor{s, s, s, 255});
    GX_InitLightDir(&o, 0, 0, -1);
    GX_InitLightAttn(&o, 1, 0, 0, 1, 0, 0);
    GX_LoadLightObj(&o, GX_LIGHT0);
    GX_SetChanAmbColor(GX_COLOR1A1, GXColor{a, a, a, 255});
}
struct State { // what the chip was last told
    int light = -1, fog = -1, tex = -2;
    u32 texId = 0, how = ~0u, size = ~0u;
} g_now;
void Fog(const View &v, int amount) {
    const f32 k = static_cast<f32>(amount) / 16.0f, d = v.fogDensity * k;
    const GXColor c = {static_cast<u8>(v.fogRgb[0] * v.fogAmbient), static_cast<u8>(v.fogRgb[1] * v.fogAmbient), static_cast<u8>(v.fogRgb[2] * v.fogAmbient), 255};
    if (d > 0) {
        const f32 from = -v.fogStart / v.fogDensity;
        GX_SetFog(GX_FOG_LIN, from, from + 1.0f / d, kNear, kFar, c);
    } else GX_SetFog(GX_FOG_NONE, 0, 1, kNear, kFar, c);
}
bool Set(const View &v, const Batch &b, Draw &d) { // false: its texture is not there
    const Tex *const t = b.tex == ~0u ? nullptr : d.Texture(b.tex);
    if (b.tex != ~0u && !t) return false;
    g_gxStates++;
    const int light = b.state & (kUnlit | kFixed);
    if (light != g_now.light) {
        g_now.light = light;
        if (light) {
            const f32 x = light & kFixed ? (1 + v.ambient) * 127.5f : 191.0f;
            const u8 q = static_cast<u8>(x > 255 ? 255 : x);
            GX_SetChanCtrl(GX_COLOR1A1, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
            GX_SetChanMatColor(GX_COLOR1A1, GXColor{q, q, q, 255});
        } else {
            GX_SetChanCtrl(GX_COLOR1A1, GX_ENABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT0, GX_DF_CLAMP, GX_AF_NONE);
            GX_SetChanMatColor(GX_COLOR1A1, GXColor{255, 255, 255, 255});
        }
        GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, light & kFixed ? GX_CS_SCALE_4 : GX_CS_SCALE_2, GX_TRUE, GX_TEVPREV);
    }
    if (b.fog != g_now.fog) g_now.fog = b.fog, Fog(v, b.fog);
    const u32 how = (b.tex == ~0u ? 1 : 0) | (b.state & (kHoles | kSoft));
    if (how != g_now.how) {
        g_now.how = how;
        const bool tex = b.tex != ~0u, thick = b.state & (kHoles | kSoft);
        GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, tex ? GX_CC_TEXC : GX_CC_ONE, GX_CC_RASC, GX_CC_ZERO);
        if (tex && thick) GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
        else GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
        GX_SetTevOrder(GX_TEVSTAGE0, tex ? GX_TEXCOORD0 : GX_TEXCOORDNULL, tex ? GX_TEXMAP0 : GX_TEXMAP_NULL, GX_COLOR0A0);
        if (thick) GX_SetAlphaCompare(GX_GREATER, b.state & kHoles ? 31 : 7, GX_AOP_AND, GX_ALWAYS, 0);
        else GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
        GX_SetZCompLoc(thick ? GX_FALSE : GX_TRUE); // (a texel that is not there must not hide what is behind it)
    }
    if (!t) return true;
    if (t->id != g_now.texId) {
        g_now.texId = t->id;
        Known &k = g_known[t - d.TexturesFrom()];
        if (k.id != t->id) {
            static const u8 kFmt[6] = {GX_TF_I4, GX_TF_I8, GX_TF_IA4, GX_TF_IA8, 0, GX_TF_RGB5A3};
            k.id = t->id;
            GX_InitTexObj(&k.o, t->data, t->w, t->h, kFmt[t->fmt], t->mirrorU ? GX_MIRROR : GX_REPEAT, t->mirrorV ? GX_MIRROR : GX_REPEAT, t->levels > 1 ? GX_TRUE : GX_FALSE);
            GX_InitTexObjLOD(&k.o, t->levels > 1 ? GX_LIN_MIP_LIN : GX_LINEAR, GX_LINEAR, 0, static_cast<f32>(t->levels - 1), -0.5f, GX_FALSE, GX_ENABLE, GX_ANISO_1); // (a little sharper than the rule, as the board's looks)
        }
        GX_LoadTexObj(&k.o, GX_TEXMAP0);
    }
    const u32 size = (b.tex >> 12 & 63) | b.tex >> 31 << 6;
    if (size != g_now.size) { // (its corners are counted in texels, or eighths of them)
        g_now.size = size;
        const f32 k = TexScale(b.tex);
        Mtx m;
        memset(m, 0, sizeof m);
        m[0][0] = k / static_cast<f32>(t->w), m[1][1] = k / static_cast<f32>(t->h), m[2][2] = 1;
        GX_LoadTexMtxImm(m, GX_TEXMTX0, GX_MTX2x4);
    }
    return true;
}
void Solid() { // how the models are drawn
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_NRM, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetNumChans(2);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX0);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    GX_SetNumTevStages(2);
    GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR1A1);
    GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_RASC, GX_CC_ZERO);
    GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
    GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GX_SetCullMode(GX_CULL_BACK);
    g_now = State();
}
void Flat(bool colour) { // .. and what is flat: in the board's 496 x 384
    Mtx44 p;
    Mtx id;
    guMtxIdentity(id);
    GX_LoadPosMtxImm(id, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);
    guOrtho(p, 0, kH, 0, kW, 0, 2);
    GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
    GX_SetFog(GX_FOG_NONE, 0, 1, 0, 1, GXColor{0, 0, 0, 255});
    GX_SetCullMode(GX_CULL_NONE);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    if (!colour) GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetNumChans(colour ? 1 : 0); // (the chip has to be given one or the other: with neither, what it draws is anyone's guess)
    GX_SetNumTexGens(colour ? 0 : 1);
    if (colour) GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE), GX_SetChanMatColor(GX_COLOR0A0, GXColor{255, 255, 255, 255});
    GX_SetNumTevStages(1);
    GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    if (colour) {
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
        GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
        GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    } else {
        Mtx in; // (a hair inside the texel: a pixel that falls right between two takes the later one)
        guMtxIdentity(in);
        in[0][3] = in[1][3] = 1.0f / 32768;
        GX_LoadTexMtxImm(in, GX_TEXMTX2, GX_MTX2x4);
        GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX2);
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
        GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_TEXC, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0); // (what is added can be less than nought)
        GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
        GX_SetAlphaCompare(GX_GREATER, 127, GX_AOP_AND, GX_ALWAYS, 0);
        GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    }
}
void Quad(int x, int y, int w, int h) {
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    GX_Position2s16(static_cast<s16>(x), static_cast<s16>(y)), GX_Position2s16(static_cast<s16>(x + w), static_cast<s16>(y));
    GX_Position2s16(static_cast<s16>(x + w), static_cast<s16>(y + h)), GX_Position2s16(static_cast<s16>(x), static_cast<s16>(y + h));
    GX_End();
}
void Layers(const Tiles &t, int top) {
    if (!t.n[top]) return;
    Flat(false);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    int now = -1;
    for (int i = 0; i < t.n[top];) {
        const int L = t.strips[top][i].layer;
        int j = i + 1;
        while (j < t.n[top] && t.strips[top][j].layer == L) j++;
        if (L != now) {
            now = L;
            GX_InitTexObjFilterMode(&g_map[L], top ? GX_NEAR : GX_LINEAR, top ? GX_NEAR : GX_LINEAR);
            GX_LoadTexObj(&g_map[L], GX_TEXMAP0);
            GX_SetTevColorS10(GX_TEVREG0, GXColorS10{t.add[L][0], t.add[L][1], t.add[L][2], 255});
        }
        GX_Begin(GX_QUADS, GX_VTXFMT1, static_cast<u16>((j - i) * 4));
        for (; i < j; i++) {
            const Strip &q = t.strips[top][i];
            const s16 x1 = static_cast<s16>(q.x + q.w), y1 = static_cast<s16>(q.y + q.h);
            const u16 u1 = static_cast<u16>(q.u + q.w), v1 = static_cast<u16>(q.v + q.h);
            GX_Position2s16(q.x, q.y), GX_TexCoord2u16(q.u, q.v), GX_Position2s16(x1, q.y), GX_TexCoord2u16(u1, q.v);
            GX_Position2s16(x1, y1), GX_TexCoord2u16(u1, v1), GX_Position2s16(q.x, y1), GX_TexCoord2u16(q.u, v1);
        }
        GX_End();
    }
}
void Models(R3d &s, Draw &d, int in_, int side) {
    const f32 sx = static_cast<f32>(kOutW - 2 * side) / kW, sy = static_cast<f32>(kOutH - 2 * in_) / kH;
    auto Whole = [&] {
        GX_SetViewport(static_cast<f32>(side), static_cast<f32>(in_), static_cast<f32>(kOutW - 2 * side), static_cast<f32>(kOutH - 2 * in_), 0, 1);
        GX_SetScissor(static_cast<u32>(side), static_cast<u32>(in_), static_cast<u32>(kOutW - 2 * side), static_cast<u32>(kOutH - 2 * in_));
    };
    for (int pri = 0; pri < 4; pri++) { // the fog that lies over what is behind
        const View *b = nullptr;
        for (const View &w : s.views) if (w.pri == pri && w.scrollFog && (!b || w.scrollFog > b->scrollFog)) b = &w;
        if (!b) continue;
        Flat(true);
        GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
        GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
        GX_SetTevColor(GX_TEVREG0, GXColor{static_cast<u8>(b->fogRgb[0] * b->fogAmbient), static_cast<u8>(b->fogRgb[1] * b->fogAmbient), static_cast<u8>(b->fogRgb[2] * b->fogAmbient), b->scrollFog});
        Quad(b->x, b->y, b->w, b->h);
        break;
    }
    bool before = false;
    for (int pri = 0; pri < 4; pri++) {
        bool any = false;
        for (const Inst &i : s.insts) if (s.views[i.view].pri == pri) { any = true; break; }
        if (!any) continue;
        if (before) { // (each of these begins with nothing in front)
            Flat(true);
            Whole();
            GX_SetZCompLoc(GX_TRUE);
            GX_SetColorUpdate(GX_FALSE);
            GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
            Mtx m;
            guMtxIdentity(m);
            m[2][3] = -1.9999998f; // (a hair before the far end, which could be cut off)
            GX_LoadPosMtxImm(m, GX_PNMTX0);
            Quad(0, 0, kW, kH);
            GX_SetColorUpdate(GX_TRUE);
        }
        before = true;
        Solid();
        for (int pass = 0; pass < kPasses; pass++) {
            if (pass == kSolid) GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
            else GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
            GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
            int view = -1;
            u32 mat = ~0u;
            for (const Inst &i : s.insts) {
                const View &v = s.views[i.view];
                if (v.pri != pri) continue;
                const Made *m = d.Model(i.model, i.colours);
                if (!m || !m->count) continue;
                for (u32 k = 0; k < m->count; k++) {
                    const Batch &b = d.batches[m->first + k];
                    if (b.pass != pass) continue;
                    if (view != i.view) {
                        view = i.view;
                        Mtx44 p;
                        guFrustum(p, v.top * kNear, v.bottom * kNear, v.left * kNear, v.right * kNear, kNear, kFar);
                        GX_LoadProjectionMtx(p, GX_PERSPECTIVE);
                        GX_SetViewport(static_cast<f32>(side) + static_cast<f32>(v.x) * sx, static_cast<f32>(in_) + static_cast<f32>(v.y) * sy, static_cast<f32>(v.w) * sx, static_cast<f32>(v.h) * sy, 0, 1);
                        const int x0 = v.x < 0 ? 0 : v.x, y0 = v.y < 0 ? 0 : v.y, x1 = v.x + v.w > kW ? kW : v.x + v.w, y1 = v.y + v.h > kH ? kH : v.y + v.h;
                        const u32 X = static_cast<u32>(static_cast<f32>(side) + static_cast<f32>(x0) * sx), Y = static_cast<u32>(static_cast<f32>(in_) + static_cast<f32>(y0) * sy);
                        GX_SetScissor(X, Y, static_cast<u32>(static_cast<f32>(side) + static_cast<f32>(x1) * sx + 0.5f) - X, static_cast<u32>(static_cast<f32>(in_) + static_cast<f32>(y1) * sy + 0.5f) - Y);
                        Lights(v);
                        g_now.light = g_now.fog = -1;
                    }
                    if (mat != i.mat) {
                        mat = i.mat;
                        const Mat &q = s.mats[i.mat];
                        Mtx a, n;
                        memcpy(a, q.m, sizeof a);
                        GX_LoadPosMtxImm(a, GX_PNMTX0);
                        const f32 z = 1.0f / i.scale;
                        for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) n[r][c] = q.m[r][c] * z;
                        GX_LoadNrmMtxImm(n, GX_PNMTX0);
                    }
                    if (!Set(v, b, d)) continue;
                    g_gxBatches++;
                    GX_CallDispList(d.arena + b.at, b.bytes);
                }
            }
        }
    }
    Whole();
}
} // namespace

bool GxLwInit(Tiles &t) {
    g_out = static_cast<u8 *>(BigMem(kOutW * kOutH * 4));
    if (!g_out) return false;
    memset(g_out, 0, kOutW * kOutH * 4);
    DCFlushRange(g_out, kOutW * kOutH * 4);
    GX_InitTexObj(&g_outTex, g_out, kOutW, kOutH, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&g_outTex, GX_LINEAR, GX_LINEAR);
    for (int i = 0; i < 4; i++) GX_InitTexObj(&g_map[i], t.map[i], 512, 512, GX_TF_RGB5A3, GX_REPEAT, GX_REPEAT, GX_FALSE);
    return true;
}
void GxLwFormats() {
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM, GX_NRM_XYZ, GX_S16, 14);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_U16, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XY, GX_S16, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_TEX0, GX_TEX_ST, GX_U16, 9);
}
void GxLwDraw(R3d &s, Draw &d, Tiles &t, int width, int height, bool two, int in_) {
    GX_InvVtxCache();
    GX_InvalidateTexAll();
    GX_SetColorUpdate(GX_TRUE);
    GX_SetAlphaUpdate(GX_TRUE);
    const int side = in_ / 2; // (a TV hides less of the sides)
    GX_SetViewport(static_cast<f32>(side), static_cast<f32>(in_), static_cast<f32>(kOutW - 2 * side), static_cast<f32>(kOutH - 2 * in_), 0, 1);
    GX_SetScissor(static_cast<u32>(side), static_cast<u32>(in_), static_cast<u32>(kOutW - 2 * side), static_cast<u32>(kOutH - 2 * in_));
    Layers(t, 0);
    Models(s, d, in_, side);
    Layers(t, 1);
    GX_SetScissor(0, 0, kOutW, kOutH);
    if (!two) return; // (as it goes to the TV)
    // out, and two lines to each of the TV's
    Flat(false);
    Mtx44 p;
    GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE); // (or the copy does not clear the depth)
    GX_SetCopyFilter(GX_FALSE, nullptr, GX_FALSE, nullptr);
    GX_SetTexCopySrc(0, 0, kOutW, kOutH);
    GX_SetTexCopyDst(kOutW, kOutH, GX_TF_RGBA8, GX_FALSE);
    GX_CopyTex(g_out, GX_TRUE);
    GX_PixModeSync();
    GX_InvalidateTexAll();
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetTevColorS10(GX_TEVREG0, GXColorS10{0, 0, 0, 255});
    guOrtho(p, 0, height, 0, width, 0, 1);
    GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
    GX_SetViewport(0, 0, static_cast<f32>(width), static_cast<f32>(height), 0, 1);
    GX_SetScissor(0, 0, static_cast<u32>(width), static_cast<u32>(height));
    GX_LoadTexObj(&g_outTex, GX_TEXMAP0);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY); // (each new line falls midway between two: their mean)
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    const s16 W = static_cast<s16>(width), H = static_cast<s16>(height);
    GX_Position2s16(0, 0), GX_TexCoord2u16(0, 0), GX_Position2s16(W, 0), GX_TexCoord2u16(512, 0), GX_Position2s16(W, H), GX_TexCoord2u16(512, 512), GX_Position2s16(0, H), GX_TexCoord2u16(0, 512);
    GX_End();
}
// Where a gun points: that player's own mark (gun_marks.h), its middle on the place
void GxLwMark(float x, float y, int player, int width, int height, int in_) {
    static GXTexObj marks[2];
    static bool made;
    if (!made) {
        made = true;
        DCFlushRange(const_cast<u8 *>(&kGunMarks[0][0]), sizeof kGunMarks);
        for (int i = 0; i < 2; i++) {
            GX_InitTexObj(&marks[i], const_cast<u8 *>(kGunMarks[i]), 64, 64, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
            GX_InitTexObjFilterMode(&marks[i], GX_LINEAR, GX_LINEAR);
        }
    }
    Flat(false);
    Mtx44 p;
    guOrtho(p, 0, height, 0, width, 0, 2);
    GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
    GX_SetViewport(0, 0, static_cast<f32>(width), static_cast<f32>(height), 0, 1);
    GX_SetScissor(0, 0, static_cast<u32>(width), static_cast<u32>(height));
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetTevColorS10(GX_TEVREG0, GXColorS10{0, 0, 0, 255});
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_LoadTexObj(&marks[player & 1], GX_TEXMAP0);
    const f32 side = static_cast<f32>(in_ / 2), top = static_cast<f32>(in_), down = static_cast<f32>(height) / kOutH;
    const int cx = static_cast<int>(side + x * (kOutW - 2 * side) / kW), cy = static_cast<int>((top + y * (kOutH - 2 * top) / kH) * down), half = height < 480 ? 14 : 28; // (240 lines: half as many)
    const s16 x0 = static_cast<s16>(cx - 28), y0 = static_cast<s16>(cy - half), x1 = static_cast<s16>(cx + 28), y1 = static_cast<s16>(cy + half);
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    GX_Position2s16(x0, y0), GX_TexCoord2u16(0, 0), GX_Position2s16(x1, y0), GX_TexCoord2u16(448, 0);
    GX_Position2s16(x1, y1), GX_TexCoord2u16(448, 448), GX_Position2s16(x0, y1), GX_TexCoord2u16(0, 448);
    GX_End();
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
}
void GxLwNote(int which, int width, int height) {
    GXTexObj *const words = GunNote(which);
    Flat(false);
    Mtx44 p;
    guOrtho(p, 0, height, 0, width, 0, 2);
    GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
    GX_SetViewport(0, 0, static_cast<f32>(width), static_cast<f32>(height), 0, 1);
    GX_SetScissor(0, 0, static_cast<u32>(width), static_cast<u32>(height));
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetTevColorS10(GX_TEVREG0, GXColorS10{0, 0, 0, 255});
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_LoadTexObj(words, GX_TEXMAP0);
    const s16 x0 = static_cast<s16>(width / 2 - 192), y0 = static_cast<s16>(height / 5), x1 = static_cast<s16>(x0 + 384), y1 = static_cast<s16>(y0 + (height < 480 ? 24 : 48));
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    GX_Position2s16(x0, y0), GX_TexCoord2u16(0, 0), GX_Position2s16(x1, y0), GX_TexCoord2u16(512, 0);
    GX_Position2s16(x1, y1), GX_TexCoord2u16(512, 512), GX_Position2s16(x0, y1), GX_TexCoord2u16(0, 512);
    GX_End();
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
}
