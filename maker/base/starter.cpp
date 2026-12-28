// SPDX-License-Identifier: GPL-3.0-only
// What the channel runs: it finds The Lost World on the SD card or the USB stick and starts it, as Astro Arcade does.
#include <gccore.h>
#include <fat.h>
#include <malloc.h>
#include <unistd.h>
#include <wiiuse/wpad.h>
#include <new>
#include "bootdol.h"
int main() {
    VIDEO_Init();
    GXRModeObj *m = VIDEO_GetPreferredMode(nullptr);
    void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(m));
    VIDEO_ClearFrameBuffer(m, fb, COLOR_BLACK);
    VIDEO_Configure(m);
    VIDEO_SetNextFramebuffer(fb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    void *fifo = memalign(32, 256 * 1024); // (starting a program waits for the graphics chip to be done: it has to be running)
    memset(fifo, 0, 256 * 1024);
    GX_Init(fifo, 256 * 1024);
    AUDIO_Init(nullptr);
    WPAD_Init();
    fatInitDefault();
    // The game itself is looked for, on both, for up to 20 seconds: a USB stick can take a while to wake up, and an SD card with other things on it
    // must not end the search
    const char *err = "it was not found";
    static const char *const where[] = {"usb:/cps2/games/lostwsga.dol", "sd:/cps2/games/lostwsga.dol", "usb:/apps/lostworld/boot.dol", "sd:/apps/lostworld/boot.dol"};
    bool found = false;
    struct stat st;
    for (int tries = 0; tries < 80 && !found; tries++) {
        for (const char *path : where) {
            if (stat(path, &st)) continue;
            found = true;
            err = BootDol(path, [](u32 n) -> void * { return ::operator new(n, std::nothrow); });
            break;
        }
        if (found) break;
        if (tries % 4 == 3 && stat("usb:/", &st)) fatMountSimple("usb", &__io_usbstorage);
        usleep(250000);
    }
    const bool usb = stat("usb:/", &st) == 0, sd = stat("sd:/", &st) == 0;
    console_init(fb, 40, 40, m->fbWidth - 80, m->xfbHeight - 80, m->fbWidth * VI_DISPLAY_PIX_SZ);
    printf("\n\n  The Lost World could not be started: %s.\n\n  USB stick: %s\n  SD card: %s\n\n  Put in the USB stick (or SD card) with cps2/games/lostwsga.dol on it,\n  then start the channel again.\n\n  Back to the Wii Menu in a moment.\n", err, usb ? "in" : "not seen", sd ? "in" : "not seen");
    sleep(12);
    SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
    return 0;
}
