// SPDX-License-Identifier: GPL-3.0-only
// Unlimited ammunition, if the players want it: the choice, and the words that say so on the screen, 5 x 7 dots a letter, put together once
#pragma once
#include <gccore.h>
#include <string.h>
struct AmmoChoice {
    bool on = false;
    int note = 0; // so many frames more it is said on the screen
    unsigned filled = 0;
    volatile char now = 0; // to be written: '1' or '0'
    void Turn() { on = !on, note = 150, now = on ? '1' : '0'; }
};
inline GXTexObj *GunNote(int which) { // 128 x 16: 0 off, 1 on; 2 how to leave
    static const char *const words[3] = {"UNLIMITED AMMO OFF", "UNLIMITED AMMO ON", "HOLD HOME TO EXIT"};
    static const char letters[] = "UNLIMTEDAOFHX";
    static const u8 dots[13][7] = {{17, 17, 17, 17, 17, 17, 14}, {17, 25, 21, 19, 17, 17, 17}, {16, 16, 16, 16, 16, 16, 31}, {14, 4, 4, 4, 4, 4, 14}, {17, 27, 21, 21, 17, 17, 17}, {31, 4, 4, 4, 4, 4, 4}, {31, 16, 16, 30, 16, 16, 31},
                                   {30, 17, 17, 17, 17, 17, 30}, {14, 17, 17, 31, 17, 17, 17}, {14, 17, 17, 17, 17, 17, 14}, {31, 16, 16, 30, 16, 16, 16}, {17, 17, 17, 31, 17, 17, 17}, {17, 17, 10, 4, 10, 17, 17}};
    static u8 texels[3][128 * 16 * 4] __attribute__((aligned(32)));
    static GXTexObj notes[3];
    static bool made;
    if (!made) {
        made = true;
        memset(texels, 0, sizeof texels);
        for (int i = 0; i < 3; i++) {
            auto Dot = [&](int x, int y, u8 v) { // (4 x 4 texels together: alpha and red, then green and blue)
                if (x < 0 || y < 0 || x > 127 || y > 15) return;
                u8 *t = texels[i] + (y / 4 * 32 + x / 4) * 64 + (y % 4 * 4 + x % 4) * 2;
                t[0] = 255, t[1] = v, t[32] = v, t[33] = static_cast<u8>(v / 4);
            };
            for (int pass = 0; pass < 2; pass++) // (a dark edge first)
                for (int c = 0; words[i][c]; c++) {
                    const char *l = strchr(letters, words[i][c]);
                    if (!l) continue;
                    for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (dots[l - letters][y] >> (4 - x) & 1) {
                        if (pass) Dot(3 + c * 6 + x, 4 + y, 255);
                        else for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) Dot(3 + c * 6 + x + dx, 4 + y + dy, 0);
                    }
                }
            DCFlushRange(texels[i], sizeof texels[i]);
            GX_InitTexObj(&notes[i], texels[i], 128, 16, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
            GX_InitTexObjFilterMode(&notes[i], GX_NEAR, GX_NEAR);
        }
    }
    return &notes[which];
}
