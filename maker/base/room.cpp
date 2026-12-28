// SPDX-License-Identifier: GPL-3.0-only
// The room for the game's code, and what that code uses of this program (built without the linker's own optimizer: all of it has to be there)
#include "split.h"
extern unsigned char g_room[kRoom];
__attribute__((used, section(".data"), aligned(4096))) unsigned char g_room[kRoom] = {'L', 'W', 'R', 'O', 'O', 'M', '0', '1'};
#define X(n) extern "C" char n[];
#include "uses.h"
#undef X
#define X(n) n,
struct Uses { char magic[16]; unsigned char *room; uint32_t bytes; const char *at[24]; };
extern "C" __attribute__((used, aligned(32))) const Uses g_uses; // (make.sh tells the linker to keep it: nothing here reads it, the app does)
const Uses g_uses = {{'L','W',' ','u','s','e','s',' ','t','h','e','s','e',':','0','1'}, g_room, kRoom, {
#include "uses.h"
}};
