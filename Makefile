# Crush Roller native port -- build with MinGW-w64:  mingw32-make
#
#   mingw32-make          assets + game
#   mingw32-make test     differential tests and disassembly round trip
#   mingw32-make disasm   regenerate disasm/crush.asm
#   mingw32-make music    render tunes and effects to assets/*.wav
#   mingw32-make run      play the showcase

CC     = gcc
CFLAGS = -O2 -std=c11 -Wall -Wextra -Iinclude
SDL    = third_party/SDL2-2.32.10/x86_64-w64-mingw32
PYTHON = python

GAME     = $(wildcard src/game/*.c)
PLATFORM = $(wildcard src/platform/*.c)
HEADERS  = $(wildcard include/*.h)

.PHONY: all test disasm music sounds shots run

all: assets/gfx.dat build/crush.exe

build assets:
	mkdir $@

build/extract_assets.exe: tools/extract_assets.c $(HEADERS) | build
	$(CC) $(CFLAGS) -o $@ $<

assets/gfx.dat: build/extract_assets.exe $(wildcard roms_cr/crushkrl.*) | assets
	build/extract_assets.exe roms assets roms_cr

FRONT = src/main_sdl.c src/gallery.c

build/crush.exe: $(FRONT) $(GAME) $(PLATFORM) $(HEADERS) | build
	$(CC) $(CFLAGS) -I$(SDL)/include/SDL2 -Dmain=SDL_main -o $@ $(FRONT) \
	  $(GAME) $(PLATFORM) -L$(SDL)/lib -lmingw32 -lSDL2main -lSDL2
	cp $(SDL)/bin/SDL2.dll build/

# the only program that links the Z80 interpreter
TESTS = $(wildcard tests/*.c)

build/oracle_test.exe: $(TESTS) $(wildcard tests/*.h) $(GAME) $(PLATFORM) $(HEADERS) | build
	$(CC) $(CFLAGS) -Itests -o $@ $(TESTS) $(GAME) $(PLATFORM)

build/music_export.exe: tools/music_export.c $(GAME) $(PLATFORM) $(HEADERS) | build
	$(CC) $(CFLAGS) -o $@ tools/music_export.c $(GAME) $(PLATFORM)

build/pickup_sounds.exe: tools/pickup_sounds.c $(GAME) $(PLATFORM) $(HEADERS) | build
	$(CC) $(CFLAGS) -o $@ tools/pickup_sounds.c $(GAME) $(PLATFORM) -lm

# candidate pick-up sounds of the extra mode
sounds: assets/gfx.dat build/pickup_sounds.exe
	build/pickup_sounds.exe assets/gfx.dat assets/sounds

build/screenshots.exe: tools/screenshots.c $(GAME) $(PLATFORM) $(HEADERS) | build
	$(CC) $(CFLAGS) -o $@ tools/screenshots.c $(GAME) $(PLATFORM) -lm

# the pictures of the extra mode in the README
shots: assets/gfx.dat build/screenshots.exe
	build/screenshots.exe assets/gfx.dat assets

disasm:
	$(PYTHON) tools/z80dis.py roms disasm/symbols.txt disasm/crush.asm
	$(PYTHON) tools/z80asm.py disasm/crush.asm --compare roms

test: disasm assets/gfx.dat build/oracle_test.exe
	build/oracle_test.exe assets/gfx.dat

music: assets/gfx.dat build/music_export.exe
	build/music_export.exe assets/gfx.dat assets

run: all
	build/crush.exe
