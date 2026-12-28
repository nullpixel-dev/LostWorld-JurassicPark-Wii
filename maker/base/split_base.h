// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "split.h"
extern unsigned char g_room[];
static inline __attribute__((always_inline)) const GameHead *Game() { const GameHead *p = reinterpret_cast<const GameHead *>(g_room); __asm__("" : "+r"(p)); return p; } // (not what the compiler sees there now)
