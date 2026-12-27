# SPDX-License-Identifier: GPL-3.0-only
# The Lost World: Jurassic Park for the Wii.  Run:  sh setup.sh /path/to/lostwsga.zip  once, then  make
# Needs devkitPPC (DEVKITPPC, DEVKITPRO) with libogc and libfat; the output is build/boot.dol
ifeq ($(strip $(DEVKITPPC)),)
$(error DEVKITPPC is not set)
endif
GEN     := work/gen
GENSRC  := $(wildcard $(GEN)/*.cpp)
ifeq ($(strip $(GENSRC)),)
$(error The game is not here yet: run  sh setup.sh /path/to/lostwsga.zip  first)
endif
OUT     := build
CXX     := $(DEVKITPPC)/bin/powerpc-eabi-g++
SIZE    := $(DEVKITPPC)/bin/powerpc-eabi-size
ELF2DOL := $(DEVKITPRO)/tools/bin/elf2dol
MACHDEP := -DGEKKO -mrvl -mcpu=750 -meabi -mhard-float
INC     := -Imachine/lostwsga -Imachine -Iruntime -Iwii -I$(DEVKITPRO)/libogc/include -I$(DEVKITPRO)/portlibs/ppc/include
OPT     ?= -O3
LTO     ?= 1
TUNE    := -fno-math-errno -fno-trapping-math -fno-stack-protector -DNDEBUG -ffunction-sections -fdata-sections
ifeq ($(LTO),1)
TUNE    += -flto=auto -fuse-linker-plugin
endif
CXXFLAGS := -std=gnu++20 -g -fsigned-char -w $(MACHDEP) $(TUNE) $(INC) -fno-strict-aliasing -ffp-contract=off
LDFLAGS := -g $(MACHDEP) $(TUNE) $(OPT) -Wl,--gc-sections -L$(DEVKITPRO)/libogc/lib/wii -L$(DEVKITPRO)/portlibs/ppc/lib
LIBS    := -lfat -lwiiuse -lbte -logc -lm

SRC     := $(wildcard machine/lostwsga/*.cpp) machine/m68k.cpp wii/main_lostwsga.cpp wii/gx_lostwsga.cpp wii/mem2.cpp
OBJS    := $(patsubst $(GEN)/%.cpp,$(OUT)/gen/%.o,$(GENSRC)) $(patsubst %.cpp,$(OUT)/%.o,$(SRC))
# The translated program is a large one: made small, or there is too little memory left beside it
GENOPT  := -Os
# What takes nearly all of its time is made fast (data/hot.txt), and so is the sound's
$(OUT)/gen/lw_hot.o $(addprefix $(OUT)/gen/,native_000.o native_001.o native_002.o native_003.o): GENOPT := -O2
$(OUT)/gen/lw_dsp0.o $(OUT)/gen/lw_dsp1.o: GENOPT := -O2 -fno-schedule-insns
MAXPROG ?= 18874368

all: $(OUT)/boot.dol
$(OUT)/gen/%.o: $(GEN)/%.cpp
	@mkdir -p $(dir $@) && echo CXX $(notdir $<) && $(CXX) $(GENOPT) $(CXXFLAGS) -I$(GEN) -MMD -c $< -o $@
$(OUT)/%.o: %.cpp
	@mkdir -p $(dir $@) && echo CXX $(notdir $<) && $(CXX) $(OPT) $(CXXFLAGS) -MMD -c $< -o $@
$(OUT)/lostwsga.elf: $(OBJS)
	@echo LINK && $(CXX) $(LDFLAGS) $(OBJS) $(LIBS) -o $@
$(OUT)/boot.dol: $(OUT)/lostwsga.elf
	@total=$$($(SIZE) $< | awk 'NR==2{print $$4}'); echo "program size: $$total bytes (limit $(MAXPROG))"; \
	if [ "$$total" -gt "$(MAXPROG)" ]; then echo "too big for the Wii's first memory"; exit 1; fi
	@$(ELF2DOL) $< $@ && ls -l $@
clean:
	rm -rf $(OUT)
.PHONY: all clean
-include $(shell find $(OUT) -name '*.d' 2>/dev/null)
