// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ppc.h"
struct Special { u32 at, was, now; bool idle; };                    // (an instruction exchanged, or a branch that only waits for time to pass)
void AddSpecial(u32 at, u32 was, u32 now, bool idle);
u32 Interp(Cpu &c, u32 pc);                                         // runs from pc until the time is up; where the program is then
