// SPDX-License-Identifier: GPL-3.0-only
// The Wii front end for The Lost World: Jurassic Park (Sega, 1997, a Model 3 Step 1.5; set lostwsga): the board's PowerPC program translated
// (machine/lostwsga/ppc.h), its sound board (lw_sound.h), its picture drawn by GX (gx_lostwsga.cpp). No frame is ever skipped. The ROMs, made
// into one file by tools/mkpak_lostwsga.py and pack_lostwsga: <home>/lostwsga/lostwsga.pak, read as it is played (lw_store.h); what the board
// keeps when it is off (scores and settings): <home>/lostwsga.nv; the log: <home>/lostwsga.log
#include <fat.h>
#include <fcntl.h>
#include <gccore.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <vector>

#include "gx_lostwsga.h"
#include "gun_note.h"
#include "../machine/lostwsga/lw_store.h"
#include "../machine/lostwsga/lw_ahead.h"
#include "../machine/lostwsga/lw_settings.h"
#include "../machine/lostwsga/lw_sound.h"

#include "astropad.h"
#include "bootdol.h"
#include "home.h"

size_t Mem2Used();
size_t Mem2Peak();

#define ID "lostwsga"
#define NAME "The Lost World"

namespace {
enum { kH = 240, kFb = 640 };
void *g_xfbs[3];
int g_cur;
GXRModeObj g_mode;
volatile bool g_quit;

// ---- the log: kept in memory while the game runs, written by a thread of its own (no frame waits for the drive) ----
bool g_hold;
char g_held[24000];
volatile int g_heldN;
volatile bool g_flush;
void WriteHeld() {
    g_flush = false;
    const int n = g_heldN;
    if (!n) return;
    if (FILE *f = fopen(HP("/" ID ".log"), "a")) {
        fwrite(g_held, 1, n, f);
        fclose(f);
    }
    const u32 level = IRQ_Disable();
    if (g_heldN >= n) {
        memmove(g_held, g_held + n, g_heldN - n);
        g_heldN = g_heldN - n;
    }
    IRQ_Restore(level);
}
void Log(const char *fmt, ...) {
    char line[420];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > static_cast<int>(sizeof line) - 2) n = sizeof line - 2;
    line[n++] = '\n';
    if (g_heldN + n > static_cast<int>(sizeof g_held)) return;
    memcpy(g_held + g_heldN, line, n);
    g_heldN = g_heldN + n;
    if (g_hold) return;
    fwrite(line, 1, n, stdout);
    WriteHeld();
}

// ---- unlimited ammunition: RIGHT on the Remote's cross (other pads: START and the reload or bomb button held a second); kept ----
AmmoChoice g_ammo;
void SaveAmmo() { // (the writing thread's)
    const char c = g_ammo.now;
    if (!c) return;
    g_ammo.now = 0;
    if (FILE *f = fopen(HP("/" ID ".ammo"), "w")) fputc(c, f), fclose(f);
    Log("unlimited ammunition %s", c == '1' ? "on" : "off");
}

// ---- the writing thread: the log, and what the board keeps when it has changed ----
enum { kKept = 0x2000 }; // (as much of its battery-kept memory as the game uses)
uint8_t g_card[kKept + 128]; // (that, then its settings chip)
volatile bool g_saveNow, g_writing = true;
lwp_t g_writer = LWP_THREAD_NULL;
int g_size = 2;             // how much smaller the picture is, for a TV that hides its edge: 0 - 3, 8 lines each; MINUS (GameCube: Z) held a second: the next
volatile char g_sizeNow;    // (.. to be written)
void SaveCard() { // (to a file beside the old one first: a stick pulled out half way costs neither)
    g_saveNow = false;
    FILE *f = fopen(HP("/" ID ".new"), "wb");
    if (!f) return;
    const bool good = fwrite(g_card, 1, sizeof g_card, f) == sizeof g_card;
    if (fclose(f) || !good) return;
    remove(HP("/" ID ".nv"));
    rename(HP("/" ID ".new"), HP("/" ID ".nv"));
}

void *Writing(void *) {
    while (g_writing) {
        if (g_saveNow) SaveCard();
        SaveAmmo();
        if (const char c = g_sizeNow) {
            g_sizeNow = 0;
            if (FILE *f = fopen(HP("/" ID ".size"), "w")) fputc(c, f), fclose(f);
            Log("picture size %c", c);
        }
        if (g_flush) WriteHeld();
        usleep(50000);
    }
    return nullptr;
}

// ---- the reading thread: the game's models and data, from the stick ----
int g_pak = -1;
lwp_t g_reader = LWP_THREAD_NULL;
volatile bool g_reading = true;
bool ReadPak(u32 at, u8 *to, u32 n) {
    if (lseek(g_pak, static_cast<off_t>(at), SEEK_SET) != static_cast<off_t>(at)) return false;
    while (n) {
        const int k = read(g_pak, to, n > 0x40000 ? 0x40000 : n);
        if (k <= 0) return false;
        to += k, n -= static_cast<u32>(k);
    }
    return true;
}
void *Reading(void *) {
    while (g_reading) if (!g_store.Work()) usleep(2000);
    return nullptr;
}

// ---- the sound out: 48 kHz ----
constexpr int kChecks = 640; // (the board's first frames, unseen)
constexpr uint32_t kBlock = 512, kBytes = kBlock * 4, kRing = 8192;
uint8_t g_dma[2][kBytes] __attribute__((aligned(32)));
int16_t g_ring[kRing * 2];
volatile uint32_t g_head, g_tail, g_dry, g_blocks;
int g_block;
bool g_sound;
void BlockDone() {
    g_block ^= 1;
    int16_t *out = reinterpret_cast<int16_t *>(g_dma[g_block]);
    const uint32_t have = g_head - g_tail, n = have < kBlock ? have : kBlock;
    g_blocks = g_blocks + 1;
    if (n < kBlock) g_dry = g_dry + 1;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t at = (g_tail + i) & (kRing - 1);
        out[2 * i] = g_ring[2 * at];
        out[2 * i + 1] = g_ring[2 * at + 1];
    }
    if (n < kBlock) memset(out + 2 * n, 0, (kBlock - n) * 4);
    g_tail = g_tail + n;
    DCFlushRange(out, kBytes);
    AUDIO_InitDMA(reinterpret_cast<u32>(out), kBytes);
}
void SoundOpen() {
    AUDIO_Init(nullptr);
    AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ);
    memset(g_dma, 0, sizeof g_dma);
    DCFlushRange(g_dma, sizeof g_dma);
    AUDIO_RegisterDMACallback(BlockDone);
    AUDIO_InitDMA(reinterpret_cast<u32>(g_dma[0]), kBytes);
    AUDIO_StartDMA();
    g_sound = true;
}
void SoundClose() {
    if (!g_sound) return;
    AUDIO_RegisterDMACallback(nullptr);
    AUDIO_StopDMA();
    g_sound = false;
}
// A frame's sound (about 745 pairs, 44.6 kHz) into as many as the TV's frame lasts (about 802), by cubics between the samples. The count
// follows the ring's level, slowly: no change of pitch is heard
void SoundPush(const int16_t *in, int n, float frame) {
    static int16_t last[3 * 2];             // (the three pairs before `in`)
    static float level = 1600, at = 0;      // (at: where the next one made is, from last[1])
    if (!n) return;
    level += (static_cast<float>(g_head - g_tail) - level) * (1.0f / 64);
    float make = 802.3f + (1600.0f - level) * (1.0f / 128);
    make = make < 790 ? 790 : make > 815 ? 815 : make;
    const float step = frame / make;
    static int16_t all[6 + 2 * 800];
    memcpy(all, last, sizeof last);
    memcpy(all + 6, in, n * 4);
    uint32_t head = g_head;
    while (at < n) {
        const int i = static_cast<int>(at);
        const float t = at - static_cast<float>(i);
        const int16_t *p = &all[2 * i];
        if (head - g_tail < kRing) {
            for (int c = 0; c < 2; c++) {
                const float a = p[c], b = p[2 + c], d = p[4 + c], e = p[6 + c];
                const float v = b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
                g_ring[2 * (head & (kRing - 1)) + c] = static_cast<int16_t>(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            }
            head++;
        }
        at += step;
    }
    at -= static_cast<float>(n);
    g_head = head;
    memcpy(last, all + 2 * n, sizeof last);
}
// The sound board's part of a TV frame: at its true speed (44100 a second), whatever the game's
Sound g_board;
void BoardFrame() {
    static int16_t out[2 * 800];
    static double at;
    at += 44100.0 / (g_mode.viTVMode & VI_NON_INTERLACE ? 59.826 : 59.94);
    const int n = static_cast<int>(at);
    at -= n;
    g_board.Run(n, out);
    SoundPush(out, n, 737.0f);
}
void PowerCb() { g_quit = true; }
volatile unsigned g_retraces;
// The pictures go to the TV one a refresh, by turns. One may be ready ahead, so a longer one costs nothing
volatile int g_next = -1, g_shown;
volatile unsigned g_late;
volatile bool g_pacing;
void Retraced(u32) { g_retraces = g_retraces + 1; }
void BeforeRetrace(u32) {
    if (g_next >= 0) {
        VIDEO_SetNextFramebuffer(g_xfbs[g_next]);
        VIDEO_Flush();
        g_shown = g_next, g_next = -1;
    } else if (g_pacing) g_late = g_late + 1;
}

void *g_spare; // (the board's texture sheet, 8 MB of the big memory: the launcher is read into it once the game is over, as nothing else is left)
enum { kSpare = 2048 * 2048 * 2 };
void BackToLauncher() {
    g_reading = false;
    if (g_reader != LWP_THREAD_NULL) LWP_JoinThread(g_reader, nullptr);
    g_reader = LWP_THREAD_NULL;
    g_writing = false;
    if (g_writer != LWP_THREAD_NULL) LWP_JoinThread(g_writer, nullptr);
    g_writer = LWP_THREAD_NULL;
    if (g_saveNow) SaveCard();
    SaveAmmo();
    WriteHeld();
    SoundClose();
    astropad::Stop();
    const char *err = BootDol(BootDolPath(), [](u32 sz) -> void * { return g_spare && sz <= kSpare ? g_spare : ::operator new(sz, std::nothrow); });
    g_hold = false;
    if (err && !strcmp(err, "program not found")) exit(0); // (no launcher here: back to where it was started from)
    Log("could not return to the launcher: %s", err ? err : "?");
}
void WaitHome() {
    g_hold = false;
    Log("Press HOME to leave.");
    while (!g_quit) {
        WPAD_ScanPads();
        PAD_ScanPads();
        if ((WPAD_ButtonsDown(0) & (WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_HOME)) || (PAD_ButtonsDown(0) & PAD_BUTTON_START)) break;
        VIDEO_WaitVSync();
    }
    BackToLauncher();
    exit(0);
}

// ---- settings: cps2.cfg, as every game here ----
int g_want = 1, g_alignX, g_alignY; // (want: 0 480i, 1 240p, 2 480p)
bool g_defl = true;
void ReadCfg() {
    char line[200];
    if (FILE *f = fopen(HP("/cps2.cfg"), "r")) {
        while (fgets(line, sizeof line, f)) {
            if (line[0] == '#') continue;
            const char *q = strchr(line, '=');
            if (!strncmp(line, "deflicker", 9) && q) g_defl = atoi(q + 1) != 0;
            if (!strncmp(line, "alignx", 6) && q) g_alignX = atoi(q + 1);
            if (!strncmp(line, "aligny", 6) && q) g_alignY = atoi(q + 1);
            if (!strstr(line, "video")) continue;
            if (strstr(line, "480i")) g_want = 0;
            else if (strstr(line, "240")) g_want = 1;
            else if (strstr(line, "480p")) g_want = 2;
        }
        fclose(f);
    }
}
// this game's own choice of picture, made as it is started: <home>/lostwsga.video
void ReadVideo() {
    g_want = 0;
    if (FILE *f = fopen(HP("/" ID ".video"), "r")) {
        int v;
        if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 2) g_want = v;
        fclose(f);
    }
}
void VideoStart() {
    VIDEO_Init();
    if (g_want == 2 && !VIDEO_HaveComponentCable()) g_want = 0; // (480p goes by the component cable only)
    const bool pal = VIDEO_GetCurrentTvMode() == VI_PAL;
    switch (g_want) {
    case 1: g_mode = pal ? TVEurgb60Hz240Ds : TVNtsc240Ds; break;
    case 2: g_mode = pal ? TVEurgb60Hz480Prog : TVNtsc480Prog; break;
    default: g_mode = pal ? TVEurgb60Hz480IntDf : TVNtsc480IntDf; break;
    }
    // Two of the frame buffer's pixels to each of the 256 the game shows: as wide on the TV as a Super Nintendo's
    g_mode.fbWidth = kFb;
    g_mode.viWidth = 640;
    int x = (720 - 640) / 2 + g_alignX;
    x = x < 0 ? 0 : x > 80 ? 80 : x;
    g_mode.viXOrigin = static_cast<u16>(x & ~1);
    for (void *&b : g_xfbs) {
        b = SYS_AllocateFramebuffer(&g_mode);
        VIDEO_ClearFrameBuffer(&g_mode, b, COLOR_BLACK);
    }
    VIDEO_Configure(&g_mode);
    console_init(g_xfbs[0], 20, 20, g_mode.fbWidth, g_mode.xfbHeight - 20, g_mode.fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_SetNextFramebuffer(g_xfbs[0]);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (g_mode.viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
    printf("\x1b[2;0H");
}

// ---- GX: drawn in the EFB (gx_snes.cpp), then copied out ----
void GxStart() {
    void *fifo = memalign(32, 512 * 1024);
    if (!fifo) {
        Log("not enough memory for the graphics chip's list");
        WaitHome();
    }
    memset(fifo, 0, 512 * 1024);
    GX_Init(fifo, 512 * 1024);
    const GXColor black = {0, 0, 0, 255};
    GX_SetCopyClear(black, GX_MAX_Z24);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetFieldMode(GX_FALSE, GX_DISABLE);
    GX_SetCullMode(GX_CULL_NONE);
    GX_SetDither(GX_FALSE);
    GX_SetDispCopyGamma(GX_GM_1_0);
    Mtx id;
    guMtxIdentity(id);
    GX_LoadPosMtxImm(id, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);
}
u64 g_soundTime;
bool Soft() { return !(g_mode.viTVMode & VI_NON_INTERLACE) && g_want == 0 && g_defl; }
void Next() { // the picture to draw into: not the one on the TV, nor the one waiting
    for (int i = 0; i < 3; i++) if (i != g_shown && i != g_next) g_cur = i;
}
void Present() {
    static u8 flat[7] = {0, 0, 21, 22, 21, 0, 0}, soft[7] = {8, 8, 10, 12, 10, 8, 8};
    GX_SetCopyFilter(GX_FALSE, nullptr, GX_TRUE, Soft() ? soft : flat);
    GX_SetDispCopySrc(0, 0, kFb, g_mode.xfbHeight);
    GX_SetDispCopyYScale(1);
    GX_SetDispCopyDst(kFb, g_mode.xfbHeight);
    GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE); // (or the copy does not clear the depth)
    GX_CopyDisp(g_xfbs[g_cur], GX_TRUE);
    GX_SetDrawDone();
    const u64 t = gettime();
    BoardFrame(); // (while the graphics chip draws)
    g_soundTime = gettime() - t;
    GX_WaitDrawDone();
}

// ---- the controls: two guns. Wii Remote: point; B or A fires, C (Nunchuk) or MINUS puts the gun beside the screen and fires: a new clip, as does
// firing while it points away. PLUS starts, 1 shows or hides the marks. The second Remote is the second player. GameCube and Classic Controllers, and
// the Astro pad: the stick or cross moves the mark, A or R fires, B or L a new clip, START starts. 2 (GameCube: Z, Classic: MINUS) held a second: the
// picture's next size (kept). PLUS and 1 held together two seconds: the board's own test menu (PLUS moves on, B chooses). HOME (GameCube: L+R+START) held three seconds leaves ----
enum { kFire = 1, kClip = 2, kStart = 4, kSize = 8, kUp = 16, kDown = 32, kLeft = 64, kRight = 128, kMarks = 256, kAmmo = 512 };
struct Map { u32 from; uint32_t to; };
template <int N> uint32_t Decode(u32 held, const Map (&map)[N]) {
    uint32_t b = 0;
    for (const Map &m : map) if (held & m.from) b |= m.to;
    return b;
}
const Map kPad[] = {{PAD_BUTTON_UP, kUp}, {PAD_BUTTON_DOWN, kDown}, {PAD_BUTTON_LEFT, kLeft}, {PAD_BUTTON_RIGHT, kRight}, {PAD_BUTTON_A | PAD_TRIGGER_R, kFire}, {PAD_BUTTON_B | PAD_TRIGGER_L, kClip}, {PAD_TRIGGER_Z, kSize}, {PAD_BUTTON_START, kStart}};
const Map kClassic[] = {{WPAD_CLASSIC_BUTTON_UP, kUp}, {WPAD_CLASSIC_BUTTON_DOWN, kDown}, {WPAD_CLASSIC_BUTTON_LEFT, kLeft}, {WPAD_CLASSIC_BUTTON_RIGHT, kRight}, {WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_FULL_R | WPAD_CLASSIC_BUTTON_ZR, kFire},
                        {WPAD_CLASSIC_BUTTON_B | WPAD_CLASSIC_BUTTON_FULL_L | WPAD_CLASSIC_BUTTON_ZL, kClip}, {WPAD_CLASSIC_BUTTON_MINUS, kSize}, {WPAD_CLASSIC_BUTTON_PLUS, kStart}};
const Map kAstro[] = {{astropad::kUp, kUp}, {astropad::kDown, kDown}, {astropad::kLeft, kLeft}, {astropad::kRight, kRight}, {astropad::kB1 | astropad::kB3, kFire}, {astropad::kB2 | astropad::kB4, kClip}, {astropad::kCoin, kSize}, {astropad::kStart, kStart}};
const Map kRemote[] = {{WPAD_BUTTON_B | WPAD_BUTTON_A, kFire}, {WPAD_NUNCHUK_BUTTON_C | WPAD_BUTTON_MINUS, kClip}, {WPAD_BUTTON_PLUS, kStart}, {WPAD_BUTTON_2, kSize}, {WPAD_BUTTON_1, kMarks}, {WPAD_BUTTON_RIGHT, kAmmo}};
void Settings() { memset(g_m.backup, 0, 0x20000), FirstSettings(g_m.eeprom, 1); } // (the first time: free play, the USA)
void Keep(uint8_t *to) { memcpy(to, g_m.backup, kKept), memcpy(to + kKept, g_m.eeprom, 128); }
bool g_shake[4];
int g_shakeLeft[2];
void Rumble(int c, bool on) {
    if (on == g_shake[c]) return;
    g_shake[c] = on;
    PAD_ControlMotor(c, on ? PAD_MOTOR_RUMBLE : PAD_MOTOR_STOP), WPAD_Rumble(c, on);
}
// The guns kick (the arcade's did not): short as a bullet leaves, so not when there is none; long as its player is hit
int g_kicks, g_hits;
int g_sinceShot[2] = {9999, 9999}; // (refreshes since that player last fired: the game's own demonstration shakes nothing)
void Kick() {
    static int lastShots[2], lastLife[2];
    for (int p = 0; p < 2; p++) { // (the game's own counts: bullets, lives)
        const int shots = static_cast<int>(B32(g_m.ram + 0x1a3680 + 4 * p)), life = static_cast<int>(B32(g_m.ram + 0x1a3720 + 0x5c * p));
        const bool plays = g_sinceShot[p] < 600 && life < 10;
        if (plays && shots < lastShots[p] && lastShots[p] - shots < 3 && g_shakeLeft[p] < 4) g_shakeLeft[p] = 4, g_kicks++;
        if (plays && life + 1 == lastLife[p]) g_shakeLeft[p] = 20, g_hits++;
        lastShots[p] = shots, lastLife[p] = life;
        if (g_ammo.on && life > 0 && life < 10 && g_sinceShot[p] < 9999 && shots >= 0 && shots < 5) P32(g_m.ram + 0x1a3680 + 4 * p, 5), lastShots[p] = 5, g_ammo.filled++; // (five to a clip)
        if (g_sinceShot[p] < 9999) g_sinceShot[p]++;
    }
}
struct Gun { float x = 248, y = 192, vx = 0, vy = 0; bool there = false, mark = false; int fire = 0, clip = 0; } g_gun[2];
bool g_marks = true;
unsigned g_aimed, g_away;
int g_homeHeld; // (refreshes HOME has been held)
void ReadInputs() {
    bool home = false; // (it has to be held three seconds: a hand on a gun is soon on it)
    static uint32_t last[2];
    static int start[2], test, size;
    if (astropad::Poll()) Log("astro pad: %s", astropad::g_status);
    if ((astropad::Bits(0) | astropad::Bits(1)) & astropad::kHome) home = true;
    const u32 on = PAD_ScanPads();
    WPAD_ScanPads();
    uint32_t b[2] = {};
    float sx[2] = {}, sy[2] = {};
    bool remote[2] = {}, pointed[2] = {};
    for (int a = 0; a < astropad::kPads; a++) if (astropad::Found(a)) b[a & 1] |= Decode(astropad::Bits(a), kAstro);
    auto Stick = [&](int p, int x, int y) { // (-100 to 100: slow near the middle)
        const float m = sqrtf(static_cast<float>(x * x + y * y));
        if (m < 14) return;
        const float s = (m > 90 ? 76 : m - 14) / 76, v = (1 + 7 * s * s) / m;
        sx[p] += static_cast<float>(x) * v, sy[p] -= static_cast<float>(y) * v;
    };
    const float top = static_cast<float>(g_size * 8), side = static_cast<float>(g_size * 4); // (where the picture lies on the TV)
    for (int c = 0; c < 4; c++) {
        const int p = c & 1;
        if (on & (1u << c)) {
            const u32 w = PAD_ButtonsHeld(c), all = PAD_TRIGGER_L | PAD_TRIGGER_R | PAD_BUTTON_START;
            if ((w & all) == all) home = true;
            b[p] |= Decode(w, kPad);
            Stick(p, PAD_StickX(c), PAD_StickY(c));
        }
        u32 type;
        if (WPAD_Probe(c, &type) != WPAD_ERR_NONE) continue;
        const u32 w = WPAD_ButtonsHeld(c);
        if (w & (WPAD_CLASSIC_BUTTON_HOME | WPAD_BUTTON_HOME)) home = true;
        const WPADData *d = WPAD_Data(c);
        if (type == WPAD_EXP_CLASSIC) {
            const joystick_t &j = d->exp.classic.ljs;
            b[p] |= Decode(w, kClassic);
            Stick(p, (static_cast<int>(j.pos.x) - static_cast<int>(j.center.x)) * 4, (static_cast<int>(j.pos.y) - static_cast<int>(j.center.y)) * 4);
        }
        b[p] |= Decode(w & 0xFFFF, kRemote);
        if (type == WPAD_EXP_NUNCHUK && w & WPAD_NUNCHUK_BUTTON_C) b[p] |= kClip;
        if (type == WPAD_EXP_CLASSIC && !d->ir.valid) continue;
        remote[p] = true;
        if (d->ir.valid) pointed[p] = true, g_gun[p].x = (d->ir.x - side) * 496 / (kFb - 2 * side), g_gun[p].y = (d->ir.y - top) * 384 / (480 - 2 * top);
    }
    const u32 route = B32(g_m.ram + 0x1c2ad8);
    static int since;
    since = B32(g_m.ram + 0x1a6164) == 0xb && route ? 0 : since + 1; // (a game is being played, or its way chosen: else nothing is aimed at)
    u8 in0 = 0xFF, in1 = 0xFF, in2 = 0xFF;
    for (int p = 0; p < 2; p++) {
        Gun &g = g_gun[p];
        const uint32_t down = b[p] & ~last[p];
        last[p] = b[p];
        const float cx = static_cast<float>((b[p] & kRight ? 5 : 0) - (b[p] & kLeft ? 5 : 0)) + sx[p], cy = static_cast<float>((b[p] & kDown ? 5 : 0) - (b[p] & kUp ? 5 : 0)) + sy[p];
        if (cx != 0 || cy != 0 || (b[p] && !remote[p])) g.there = true;
        g.x += cx, g.y += cy;
        if (!remote[p]) g.x = g.x < 0 ? 0 : g.x > 495 ? 495 : g.x, g.y = g.y < 0 ? 0 : g.y > 383 ? 383 : g.y;
        const bool away = remote[p] ? !pointed[p] || g.x < 0 || g.y < 0 || g.x > 495 || g.y > 383 : !g.there;
        if (down & kFire) g_sinceShot[p] = 0, g.fire = 5, (away ? g_away : g_aimed)++;
        if (down & kClip) g_sinceShot[p] = 0, g.clip = 6, g.fire = 5;
        const bool fire = g.fire > 0 || (b[p] & kFire); // (the game looks thirty times a second: no pull is lost)
        if (g.fire > 0) g.fire--;
        const bool off = away || g.clip > 0;
        if (g.clip > 0) g.clip--;
        g_m.off[p] = off;
        g_m.gunX[p] = static_cast<u16>(kGunX + (g.x - 248) / 0.9797f + 0.5f), g_m.gunY[p] = static_cast<u16>(kGunY + (g.y - 192) / 0.9957f + 0.5f);
        if (fire) (p ? in2 : in1) &= ~1;
        g.mark = g_marks && !away && since < 60;
        if (down & kStart && !start[p]) start[p] = 1;
        if (start[p] > 0) in0 &= static_cast<u8>(~(0x10 << p)), start[p] = start[p] < 8 ? start[p] + 1 : 0;
        if (down & kMarks) g_marks = !g_marks;
        static int both[2];
        both[p] = (b[p] & (kStart | kClip)) == (kStart | kClip) ? both[p] + 1 : 0;
        if (down & kAmmo || both[p] == 60) g_ammo.Turn();
        if (g_shakeLeft[p] > 0) g_shakeLeft[p]--;
        Rumble(p, g_shakeLeft[p] > 0);
    }
    size = (b[0] | b[1]) & kSize ? size + 1 : 0;
    if (size == 60) g_size = (g_size + 1) & 3, g_sizeNow = static_cast<char>('0' + g_size);
    // the test menu: in with PLUS and 1, moved through with PLUS, chosen with B
    static bool menu;
    test = (b[0] & (kStart | kMarks)) == (kStart | kMarks) ? test + 1 : 0;
    if (test == 120) menu = !menu, in0 = 0xFB;
    if (test > 120 && test < 130) in0 = 0xFB;
    if (menu && !test) in0 = static_cast<u8>(0xFF & ~((b[0] & kStart ? 8 : 0) | (b[0] & kFire ? 4 : 0))), in1 = in2 = 0xFF;
    g_m.in0 = in0, g_m.in1 = in1, g_m.in2 = in2;
    g_homeHeld = home ? g_homeHeld + 1 : 0;
    if (g_homeHeld >= 180) g_quit = true;
}

Ahead g_ahead; // (what is about to be shown, made in the time left)
u64 g_from;     // (when this picture was begun)
unsigned Us(u64 t) { return static_cast<unsigned>(ticks_to_microsecs(t)); }

void *Main(void *) {
    fatInitDefault();
    InitHome();
    astropad::g_keepUsb = strcmp(g_dev, "usb:") == 0;
    mkdir(HP(""), 0777);
    mkdir(HP("/" ID), 0777);
    ReadCfg();
    ReadVideo();
    VideoStart();
    PAD_Init();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR);
    WPAD_SetVRes(WPAD_CHAN_ALL, kFb, 480);
    VIDEO_SetPostRetraceCallback(Retraced);
    VIDEO_SetPreRetraceCallback(BeforeRetrace);
    SYS_SetPowerCallback(PowerCb);
    printf(NAME " for the Wii\n\n");
    const u32 mem2 = reinterpret_cast<u32>(SYS_GetArena2Hi()) - reinterpret_cast<u32>(SYS_GetArena2Lo());
    Log("---- build %s %s ---- " NAME " (Sega, 1997), MEM1 arena %u KB, MEM2 free %u KB", __DATE__, __TIME__,
        static_cast<unsigned>((reinterpret_cast<u32>(SYS_GetArena1Hi()) - reinterpret_cast<u32>(SYS_GetArena1Lo())) >> 10),
        static_cast<unsigned>((reinterpret_cast<u32>(SYS_GetArena2Hi()) - reinterpret_cast<u32>(SYS_GetArena2Lo())) >> 10));

    static R3d s;
    static Draw d;
    static Tiles tiles;
    Store &pak = g_store;
    g_pak = open(HP("/" ID "/" ID ".pak"), O_RDONLY);
    if (g_pak < 0) {
        Log("No game: %s/" ID "/" ID ".pak (made from the ROMs by tools/mkpak.py)", g_home);
        WaitHome();
    }
    printf("Loading...\n");
    auto Mem = [](u32 n, int v) {
        u8 *p = static_cast<u8 *>(memalign(32, n));
        if (!p) {
            Log("not enough memory (%u bytes)", static_cast<unsigned>(n));
            WaitHome();
        }
        memset(p, v, n);
        return p;
    };
    auto Big = [](u32 n) { // (what is seldom read by the processor: from the farther memory)
        u8 *p = static_cast<u8 *>(BigMem(n));
        if (!p) {
            Log("not enough memory (%u bytes)", static_cast<unsigned>(n));
            WaitHome();
        }
        memset(p, 0, n);
        DCFlushRange(p, n);
        return p;
    };
    enum { kLists = 4608 << 10, kTexels = 6 << 20, kOpen = 40, kLeft = 1 << 20 };
    g_m.ram = Mem(kRam, 0), g_m.cullLo = Mem(kCullLo, 0), g_m.cullHi = Mem(kCullHi, 0), g_m.poly = Mem(kPoly, 0), g_m.tile = Mem(0x120000, 0), g_m.backup = Mem(0x20000, 0);
    u8 *const fixed = Big(Store::kFixed * Store::kPiece);
    if (!ReadPak(0, fixed, Store::kPiece) || !pak.Head(fixed) || !ReadPak(Store::kPiece, fixed, Store::kFixed * Store::kPiece)) {
        Log("lostwsga.pak is not whole, or not one of this version's");
        WaitHome();
    }
    g_m.crom = fixed, g_m.fifo = Big(0x100000), s.tex = reinterpret_cast<u16 *>(Big(kSpare)), g_spare = s.tex;
    Settings();
    if (FILE *n = fopen(HP("/" ID ".nv"), "rb")) {
        if (fread(g_m.backup, 1, kKept, n) != kKept || fread(g_m.eeprom, 1, 128, n) != 128) Settings();
        else Log("the board's settings and rankings read");
        fclose(n);
    }
    Keep(g_card);
    for (u16 *&m : tiles.map) m = reinterpret_cast<u16 *>(Big(512 * 512 * 2));
    d.Init(s, Big(kLists), kLists, Big(kTexels), kTexels);
    d.flush = [](const void *p, u32 n) { DCFlushRange(const_cast<void *>(p), n); };
    tiles.flush = [](const void *p, u32 n) { DCFlushRange(const_cast<void *>(p), n); };
    if (!GxLwInit(tiles)) {
        Log("not enough memory for the picture");
        WaitHome();
    }
    if (!g_board.Init(fixed + 32 * Store::kPiece, fixed + 40 * Store::kPiece)) {
        Log("not enough memory for the sound");
        WaitHome();
    }
    { // what the stick's pieces are kept in, packed: as much as is left
        u8 *const open = Big(kOpen * Store::kPiece);
        const u32 used = static_cast<u32>(Mem2Used()) + kLeft;
        u32 room = mem2 > used ? mem2 - used : 0;
        room = room > (28u << 20) ? 28u << 20 : room < (6u << 20) ? 6u << 20 : room & ~0xffffu;
        if (!pak.Init(Big(room), room, open, kOpen, ReadPak, [] { usleep(200); })) {
            Log("not enough memory to read the ROMs into");
            WaitHome();
        }
        Log("room for %u KB of packed ROMs", static_cast<unsigned>(room >> 10));
    }
    LWP_CreateThread(&g_reader, Reading, nullptr, nullptr, 32 * 1024, 70); // (above the game: it mostly waits for the stick, and takes little of the processor)
    g_m.piece = [](u32 i) { return g_store.Get(Store::kData + i); };
    s.vrom = [](u32 i) { return g_store.Get(i); };
    static Tiles *flat = &tiles;
    static Draw *draw = &d;
    static R3d *scene = &s;
    g_m.tileWrite = [](u32 a) { flat->Written(a); };
    g_m.polyWrite = [](u32 a) { draw->PolyWritten(a); };
    g_m.onTexture = [](u32 a, u32 h, const u8 *p) { scene->Upload(a, h, p); };
    static u64 parse, make;
    g_m.onVblank = [] {
        const u64 t = gettime();
        scene->Parse();
        flat->Build();
        const u64 u = gettime();
        draw->Frame();
        draw->Ready();
        g_ahead.Frame(*scene, *draw, g_store.stage, g_store.next);
        parse += u - t, make += gettime() - u;
    };
    g_m.Reset();
    g_m.onSound = [](u8 b) { g_board.Byte(b); };
    const u64 before = gettime();
    for (int i = 0; i < kChecks && !g_m.missing && !g_quit; i++) { // (the board looks itself over: eleven seconds with nothing to see, done while this loads)
        static int16_t quiet[2 * 800];
        pak.Frame(g_m.ram);
        g_m.RunFrame();
        g_board.Run(735, quiet);
    }
    Log("the board has looked itself over: %u ms; %u pieces read, %u still wanted", static_cast<unsigned>(ticks_to_millisecs(gettime() - before)), static_cast<unsigned>(pak.reads), static_cast<unsigned>(pak.Missing(0)));
    if (IOS_GetVersion() == 58) astropad::Start();
    Log("astro pad: %s", astropad::g_status);
    Log("memory before the picture: MEM2 used %u KB, MEM1 left %u KB", static_cast<unsigned>(Mem2Used() >> 10), static_cast<unsigned>((reinterpret_cast<u32>(SYS_GetArena1Hi()) - reinterpret_cast<u32>(SYS_GetArena1Lo())) >> 10));
    GxStart();
    GxLwFormats();
    SoundOpen();
    LWP_CreateThread(&g_writer, Writing, nullptr, nullptr, 32 * 1024, 40);
    if (FILE *f = fopen(HP("/" ID ".size"), "r")) {
        const int c = fgetc(f);
        fclose(f);
        if (c >= '0' && c <= '3') g_size = c - '0';
    }
    Log("picture size %d", g_size);
    if (FILE *f = fopen(HP("/" ID ".ammo"), "r")) g_ammo.on = fgetc(f) == '1', fclose(f);
    Log("unlimited ammunition %s", g_ammo.on ? "on" : "off");
    Log("running; video %dx%d (efb %d); MEM2 used %u KB", g_mode.fbWidth, g_mode.xfbHeight, g_mode.efbHeight, static_cast<unsigned>(Mem2Used() >> 10));
    g_hold = true;

    u64 sumRun = 0, sumSend = 0, sumGpu = 0, sumSound = 0, worst = 0;
    unsigned n = 0, over = 0, missed = 0, late = g_late, settle = 0, models = 0, mostModels = 0;
    const int lines = g_mode.xfbHeight;
    parse = make = 0;
    g_gxBatches = g_gxStates = 0;
    try {
        while (!g_quit) {
            const u64 a = gettime();
            const unsigned waited = pak.waited, opened = pak.unpacked, made = d.compiled, texels = d.decoded;
            ReadInputs();
            pak.Frame(g_m.ram);
            g_m.RunFrame();
            if (g_m.missing || pak.failed) break;
            Kick();
            const u64 c = gettime();
            Next();
            GxLwDraw(s, d, tiles, kFb, lines, lines < 480, g_size * 8);
            for (int p = 0; p < 2; p++) if (g_gun[p].mark) GxLwMark(g_gun[p].x, g_gun[p].y, p, kFb, lines, g_size * 8);
            if (g_homeHeld > 10) GxLwNote(2, kFb, lines);
            else if (g_ammo.note > 0) g_ammo.note--, GxLwNote(g_ammo.on, kFb, lines);
            const u64 e0 = gettime();
            Present();
            const u64 e = gettime();
            if (n % 60 == 59) { // (kept a second after the game last wrote it)
                static uint8_t seen[sizeof g_card], is[sizeof g_card];
                Keep(is);
                if (memcmp(seen, is, sizeof seen)) memcpy(seen, is, sizeof seen), settle = 1;
                else if (settle && !g_saveNow) {
                    settle = 0;
                    if (memcmp(g_card, is, sizeof g_card)) memcpy(g_card, is, sizeof g_card), g_saveNow = true;
                }
            }
            sumRun += c - a, sumSend += e0 - c, sumGpu += e - e0, sumSound += g_soundTime;
            if (e - a > worst) worst = e - a;
            models += s.insts.size();
            if (s.insts.size() > mostModels) mostModels = s.insts.size();
            if (Us(e - a) > 16600) {
                over++;
                static unsigned told;
                if (n > 60 && told < 200) told++, Log("slow frame %u (stage %d): %u us = game %u, sending %u, sound and gpu %u (sound %u); %u models, %u lists and %u textures made, %u pieces unpacked, %u waited for", n, pak.stage, Us(e - a), Us(c - a), Us(e0 - c), Us(e - e0), Us(g_soundTime), static_cast<unsigned>(s.insts.size()), static_cast<unsigned>(d.compiled - made), static_cast<unsigned>(d.decoded - texels), static_cast<unsigned>(pak.unpacked - opened), static_cast<unsigned>(pak.waited - waited));
            }
            if (g_next >= 0) g_from = a, g_ahead.Work(d, 13500, [] { return static_cast<u32>(ticks_to_microsecs(gettime() - g_from)); }); // (the chip is done, and there is time left)
            while (g_next >= 0 && !g_quit) VIDEO_WaitVSync(); // (the last one is not on the TV yet)
            g_next = g_cur, g_pacing = true;
            missed = g_late - late;
            if (n % 60 == 59 && n % 300 != 299) { // (a line a second, on the stick at once: should it ever stop dead, this says where)
                Log("at %u: stage %d scene %u, models %u, lists %u made %u recoloured (ahead %u and %u textures; of %u new ones %u were ready), worst %u us, %u waited for, list overflows %u", n + 1, pak.stage, static_cast<unsigned>(g_m.ram[0x1a3987]), static_cast<unsigned>(s.insts.size()), static_cast<unsigned>(d.compiled), static_cast<unsigned>(d.tinted), static_cast<unsigned>(g_ahead.lists), static_cast<unsigned>(g_ahead.textures), static_cast<unsigned>(g_ahead.news), static_cast<unsigned>(g_ahead.ready), Us(worst), static_cast<unsigned>(pak.waited), static_cast<unsigned>(GX_GetOverflowCount()));
                g_flush = true;
            }
            if (++n % 300 == 0) {
                Log("frame %u (stage %d, next %d): game %u us (its scene and flat layers %u, lists and textures %u), sending %u, sound and gpu %u (sound %u, %u + %u voices so far, %u of %u blocks dry%s); worst frame %u, %u over, %u refreshes missed; models %u (most %u), %u lists in %u states a frame; so far %u lists and %u textures made%s, %u pieces unpacked (most in a frame %u), %u read, %u waited for, %u given up", n, pak.stage, pak.next, Us(sumRun) / 300, Us(parse) / 300,
                    Us(make) / 300, Us(sumSend) / 300, Us(sumGpu) / 300, Us(sumSound) / 300, static_cast<unsigned>(g_board.c[0].voices), static_cast<unsigned>(g_board.c[1].voices), static_cast<unsigned>(g_dry), static_cast<unsigned>(g_blocks), (g_board.c[0].dspOn && !g_board.c[0].known) || (g_board.c[1].dspOn && !g_board.c[1].known) ? ", effects not translated" : "", Us(worst), over, missed, models / 300, mostModels,
                    g_gxBatches / 300, g_gxStates / 300, static_cast<unsigned>(d.compiled), static_cast<unsigned>(d.decoded), d.full ? " (the room for textures was too small)" : "", static_cast<unsigned>(pak.unpacked), static_cast<unsigned>(pak.worst), static_cast<unsigned>(pak.reads), static_cast<unsigned>(pak.waited), static_cast<unsigned>(pak.lost));
                sumRun = sumSend = sumGpu = sumSound = worst = parse = make = 0;
                late = g_late, over = missed = models = mostModels = g_gxBatches = g_gxStates = 0;
                g_flush = true;
            }
        }
        static uint8_t is[sizeof g_card];
        Keep(is);
        if (memcmp(g_card, is, sizeof g_card)) {
            while (g_saveNow) usleep(5000);
            memcpy(g_card, is, sizeof g_card), g_saveNow = true;
        }
        for (int c = 0; c < 4; c++) Rumble(c, false);
        g_pacing = false;
        VIDEO_WaitVSync();
        VIDEO_SetNextFramebuffer(g_xfbs[0]); // (where the words are)
        VIDEO_SetBlack(FALSE);
        VIDEO_Flush();
        if (pak.failed) {
            g_hold = false;
            Log("the game stopped at frame %u: lostwsga.pak could not be read", n);
            WaitHome();
        }
        if (g_m.missing) {
            g_hold = false;
            Log("the game stopped at frame %u: no translation of %X (frame of the game %u)", n, static_cast<unsigned>(g_m.missing), static_cast<unsigned>(g_m.frame));
            WaitHome();
        }
        Log("stopped after %u frames", n);
    } catch (const std::exception &e) {
        g_hold = false;
        Log("the game stopped: %s", e.what());
        WaitHome();
    }
    BackToLauncher();
    WaitHome();
    return nullptr;
}
} // namespace

int main() { // (a stack of its own)
    lwp_t t;
    void *stack = memalign(32, 512 * 1024);
    LWP_CreateThread(&t, Main, nullptr, stack, 512 * 1024, 64);
    LWP_JoinThread(t, nullptr);
    return 0;
}
