// SPDX-License-Identifier: GPL-3.0-only
// The start of the game's own code (split.h)
#include "ppc.h"
#include "lw_dsp.h"
#include "native68k.h"
#include "split.h"
extern "C" void (*const start_[])(), (*const start_end_[])(); extern "C" char room_[], room_end_[];
extern "C" __attribute__((used, section(".head"))) const GameHead kHead = {{'L','W','G','A','M','E','0','1'}, g_fns, g_fnPage, g_fnOf, g_fnRom, &g_ramCode, &g_romCode, &g_romCodeEnd, &spelunk::kNativeCode,
    {DspRun, DspRun2}, {&kDspSteps, &kDspSteps2}, {kDspProg, kDspProg2}, {&kDspOuts, &kDspOuts2}, start_, start_end_, 0};
