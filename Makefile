# MorseWave -- build with:   make          (builds ./morsewave)
#                            make check    (builds and runs the tests)
#                            make clean
#
# Needs: gcc, make, nasm, and (optionally) PortAudio for the microphone and speaker.
#   Windows (MSYS2 MINGW64 shell):
#     pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-nasm make mingw-w64-x86_64-portaudio mingw-w64-x86_64-pkgconf
#   Linux (Debian/Ubuntu):
#     sudo apt install build-essential nasm portaudio19-dev pkg-config

CC      ?= gcc
NASM    ?= nasm
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic -Iinclude

# ---- platform: the object format of the assembly must match the C compiler -----
TARGET := $(shell $(CC) -dumpmachine)
ifneq (,$(findstring mingw,$(TARGET)))
  NASMFMT := win64
  EXE     := .exe
else
  NASMFMT := elf64
  EXE     :=
endif

# ---- PortAudio (optional: without it only .wav files work) ------------------------
PA_LIBS := $(shell pkg-config --libs portaudio-2.0 2>/dev/null)
ifeq ($(PA_LIBS),)
  $(warning PortAudio not found: microphone and speaker will NOT work (.wav files still do). See README.md)
else
  CFLAGS += $(shell pkg-config --cflags portaudio-2.0) -DMW_HAVE_PORTAUDIO=1
endif
LDLIBS := $(PA_LIBS) -lm

# ---- files ---------------------------------------------------------------------------
ASM_SRC  := $(wildcard asm/*/*.asm)
CORE_SRC := $(wildcard c/common/*.c c/encoder/*.c c/decoder/*.c c/audio/*.c) c/ui/terminal.c
UI_SRC   := $(filter-out c/ui/terminal.c,$(wildcard c/ui/*.c))
CORE_OBJ := $(patsubst %,build/%.o,$(ASM_SRC) $(CORE_SRC))
UI_OBJ   := $(patsubst %,build/%.o,$(UI_SRC))
TESTS    := morse asm encoder decoder

all: morsewave$(EXE)

morsewave$(EXE): $(CORE_OBJ) $(UI_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

build/%.c.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.asm.o: %.asm asm/common/mw_abi.inc
	@mkdir -p $(@D)
	$(NASM) -f $(NASMFMT) -I asm/common/ $< -o $@

build/tests/test_%$(EXE): tests/test_%.c $(CORE_OBJ) $(wildcard tests/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Itests -o $@ $< $(CORE_OBJ) $(LDLIBS)

check: $(TESTS:%=build/tests/test_%$(EXE))
	@set -e; for t in $(TESTS); do ./build/tests/test_$$t$(EXE); done; echo; echo "All tests passed."

clean:
	rm -rf build morsewave morsewave.exe

.PHONY: all check clean
