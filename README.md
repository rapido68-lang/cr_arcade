# Crush Roller — native C port

A routine by routine translation of the arcade game **Crush Roller / Make Trax** into C, with no
emulation.

> **Status: the whole game is translated.** Title, demonstration, play with enemies, pursuer,
> rollers, levels, two players, high scores and sound. It still has to be played thoroughly in the
> window and compared with a real machine or with MAME.

## Usage

Needs MinGW-w64 (gcc), Python 3 and the ROMs in `roms/`.

```powershell
mingw32-make
```

```powershell
build\crush.exe
```

| Action | Keyboard | Gamepad |
|---|---|---|
| joystick | arrows | d-pad, left stick |
| coin (service coin) | 5 (9) | Back |
| start with 1 or 2 players | 1, 2 | Start, Y |
| pause | P | Start during a game |
| options menu | Tab, F1 | X |
| full screen | F11, Alt+Enter | menu |
| volume | +, - | menu |
| reset | F2 | menu |
| attract: demonstration game, from the beginning (see Extra mode) | F3, Shift+F3 | |
| quit | Esc | menu |

The cabinet has a four way joystick: if two directions are held, the last one wins. Any gamepad that
SDL recognises as a `GameController` works; if one is unplugged during a game, the game pauses.

`build\crush.exe --gallery` opens the viewer: 1–3 tunes, Q–Y effects, Space silence, V board → tiles
→ sprites.

## Options and high scores

The menu (inside it: arrows or d-pad, Enter or A accept, Esc or B go back) offers:

| Option on screen | What it is | Values | When it applies |
|---|---|---|---|
| `SCREEN` | display | `WINDOW`, `FULL` | at once |
| `SCALING` | scaling (integer: sharp pixels) | `INTEGER`, `FIT` | at once |
| `VOLUME` | volume | 0–10 | at once |
| `MODE` | game mode | `CLASSIC`, `EXTRA` | on game reset |
| `LIVES` | lives | 3–6 | on game reset |
| `FIRST LEVEL` | first level | `EASY`, `HARD` | on game reset |
| `TELEPORT HOLES` | teleport holes | `OFF`, `ON` | on game reset |
| `COINAGE` | coins | `1 COIN 1 PLAY`, `1 COIN 2 PLAYS`, `2 COINS 1 PLAY`, `FREE PLAY` | on game reset |
| `RESET GAME`, `ERASE HIGH SCORES` | reset, erase the records | ask for confirmation | at once |

The port's on-screen texts are in English, like those of the original game.

Lives, first level, teleport and coinage are the switches of the board. With `FREE PLAY` no coins
are needed.

Options and high scores are saved in `%APPDATA%\cr_arcade\CrushRoller\` (`crush.ini`, `records.dat`
and, for the extra mode, `records_extra.dat`). `--data FOLDER` uses another folder, which must
exist. The records are written when the initials have been entered, and also on quitting or
resetting.

## Extra mode

The classic mode is the original. The extra mode changes board on every level and starts over every
four:

| Level | Board |
|---|---|
| 1, 5, 9… | original |
| 2, 6, 10… | Crossroads: more junctions |
| 3, 7, 11… | Battlements: notched top edge |
| 4, 8, 12… | Zigzag: asymmetric |

The title and the demonstration always use the original board.

The boards are in [src/game/boards.c](src/game/boards.c) as text maps (`#` wall, `.` corridor); the
outlines are chosen automatically from the original tiles. A new board must keep the central
structure, the decorations and the openings, have no dead ends and declare how many units of paint
complete it. `tests/board_test.c` checks those conditions by playing.

![The four boards of the extra mode](assets/extra_mode.png)

### Powerups and bonuses

Only in the extra mode, during a game (and in its demonstrations, below). There is at most one thing on the board at a time, on
already painted floor and away from the player: the first after 8 s, and each following one 8 s
after the previous one disappears. Helpful items last 9 s (the prize and the traps, 12 s) and blink
before leaving. Everything is activated by running over it.

| Item | Effect | Frequency (out of 31) |
|---|---|---|
| Turbo (`TURBO`) | 8 s with half a pixel more per frame (2 at most), on unpainted floor too | 3 |
| Ice (`FREEZE`) | 5 s with both enemies standing still; touching them still costs a life | 2 |
| Shield (`SHIELD`) | forgives the next hit and gives 2 s to get away; lasts until used | 2 |
| Paint bomb (`PAINT BOMB`) | paints in a straight line from the player, up to 80 pixels in each open direction | 2 |
| Counter attack, star (`COUNTER ATTACK`) | 6 s: the enemies flee at two thirds of their speed; touching them squashes them (200 and 400 points) | 2 |
| Decoy, false roller (`DECOY`) | 5 s: the enemies head for the spot where it was picked up | 2 |
| Glue (`GLUE`) | 6 s leaving a trail; on it the enemies move at half speed. Each stretch lasts 6 s | 2 |
| PAINT letter (`LETTER`, `EXTRA LIFE`) | all five give a life. They are kept for the whole game, each player their own | 6 |
| Prize, a sweet (`PRIZE`) | runs away along the corridors; catching it is worth 1,000 points plus 500 per level (up to 5,000) | 2 |
| Oil, trap (`OIL SPILL`) | 4 s at half speed | 2 |
| Double trouble, trap (`DOUBLE TROUBLE`) | 8 s: two copies of the enemies appear and all four chase you 25 % faster | 2 |
| Reverse, trap (`REVERSE`) | 5 s with the joystick inverted | 2 |
| Dry roller, trap (`DRY ROLLER`) | 4 s without painting (the bomb still paints) | 1 |
| Blackout, trap (`BLACKOUT`) | 6 s seeing only around the player | 1 |

The traps can be told apart by their black body. The copies of the enemies blink for a second when
they appear, doing no harm; after that, touching them costs a life. The shield, the ice, the glue,
the decoy and the counter attack affect them too.

**Paint combo** (no item): painting new floor without stopping for more than 0.75 s multiplies the
paint points, ×2 from 24 cells on and ×3 from 64. The bomb does not count.

**PAINT** appears at the bottom right, in the same coins as the letters on the board: the ones you
have are lit. To make room for it, the extra mode shows a single level icon and, to its left, **the
number of levels finished** in the game's digits. The counter is a byte, so it goes up to 255 (three
digits); level 256 is 0 again, as in the original. Active effects are shown to the left of PAINT,
with a time bar (two fit). Except for the letters, everything is lost on losing a life, changing
player or finishing the level. Durations are in [include/cr_power.h](include/cr_power.h), logic and
frequencies in `src/game/powers.c`, drawings in `src/platform/power_art.c`. The drawings are 16×16
like the game's sprites, with a blue outline and colours from its palette.

These pictures are taken from the program itself (`mingw32-make shots`, `tools/screenshots.c`):

![The helpful items and their icons](assets/powerups.png)

![The bonuses in play](assets/bonuses_ingame.png)

![The traps](assets/traps_ingame.png)

![The PAINT indicator](assets/paint_bottom.png)

![The number of levels](assets/level_number.png)

**Pick-up animation.** When a letter or a powerup is collected its icon does not simply appear: it
shoots out of the spot where it was picked up (shock wave with sparks, a small jump in size) and
flies in an arc, trailing small coloured squares (yellow/white/cyan; red/white/orange for traps), to
its place: its PAINT coin or the active effects slot. On arrival it bounces, throws a ring and
sparks and a white shine crosses it; only then does the coin light up or the effect appear with its
bar. The flight lasts 44 frames of play (the bomb and the sweet only burst, 14) and stops nothing:
it is pure drawing over the `cr_powers.flight[]` state, which only counts frames of play. Another
item can be collected while the previous one is still in the air. It exists only in the extra mode.

![Pick-up animation](assets/animations/pickup.gif)

**Demonstrations.** The attract is the original's: title, the scene in which the enemies are
squashed, a game the machine plays by itself, and the high scores. In the extra mode that game
follows one of six scripts, taken at random without repeating any until all have been seen:

| Demo | Shows |
|---|---|
| [1](assets/animations/demo_1.gif) | shield, ice |
| [2](assets/animations/demo_2.gif) | counter attack, turbo |
| [3](assets/animations/demo_3.gif) | decoy, glue |
| [4](assets/animations/demo_4.gif) | paint bomb, prize, the last letter of PAINT (extra life) |
| [5](assets/animations/demo_5.gif) | oil, reverse |
| [6](assets/animations/demo_6.gif) | double trouble, dry roller, blackout |

Each thing turns up a few steps away, the roller goes for it and plays on while it lasts; a line at
the top says what it is for. The roller cannot be caught until the script ends (20 to 40 s). There
are no new sounds, no records are set, and a coin ends it at once. The scripts are a table in
`src/game/showcase.c`: add or change entries there.

**F3** jumps straight to the demonstration game (in the extra mode each press shows the next
script, 1 to 6) and **Shift+F3** restarts the attract from its beginning. Both work only between
games, without credits and not in free play, where the original never shows the attract.

**Pick-up sounds.** Three new sounds (not in the ROM) played on the WSG voices: letter = chime (an
arpeggio and a note that rings out), powerup = rocket (a rising growl with sparkles), trap =
out-of-tune fall. They are written as notes in `src/game/power_sfx.c` and applied at the end of each
interrupt in the extra mode only, on the voices they use. `mingw32-make sounds` renders the twelve
proposals that were listened to when choosing (`tools/pickup_sounds.c`, into `assets/sounds/`).

| Command | What it does |
|---|---|
| `mingw32-make test` | reassembles and compares with the ROM; tests the C code against the original |
| `mingw32-make disasm` | regenerates `disasm/crush.asm` from `disasm/symbols.txt` |
| `mingw32-make music` | exports tunes and effects to `assets/*.wav` |
| `mingw32-make shots` | retakes the pictures of the extra mode in `assets/` |

## The dump

The four program files are the MAME bootleg set `crushbl`; `cr3.bin` is identical to the original.

| File | CRC32 | Contents |
|---|---|---|
| cr1.bin – cr4.bin | e2e84cd1 ec020e6f d4455f27 9936ae06 | Z80 program, 0000–3FFF |
| maketrax.5e | 91bad2da | 256 tiles 8×8, 2 bits per pixel |
| maketrax.5f | aea79f55 | 64 sprites 16×16 |
| 82s123.7f | 2fc650bd | palette (16 colours used) |
| 2s140.4a | 63efb927 | colour table (code × 4 + colour) |
| 82s126.1m | a9cc86bf | 8 waveforms of 32 samples |

`82s123.7f` and `82s126.1m` were copied from `maze_Game/roms` (same CRC).

### Original credits

The pirate copy erased the authors' signature. If `roms_cr/` holds the original program (set
`crush`: `crushkrl.6e` a8dd8f54 and `crushkrl.6f` 91387299), the extractor recovers just these bytes
and the port shows **© 1981 KURAL SAMNO ELECTRIC LTD** and the initials `KRL` in the empty table:

| Bytes | What they are |
|---|---|
| `0D08`–`0D1F`, `0D3F`–`0D42` | company name and year |
| `0D2D`, `0D30`, `0D35`, `0D38` | position and sprite of the © sign |
| `1DB0`, `1DB3`, `1DB6` | initials of the entries with no score |

Nothing else is copied; the protections of the original are left out. Without `roms_cr/`, the game
looks like the copy. Entries with no score in an already saved table take the program's initials.
The disassembly and the sources are still based on `crushbl`.

![Original credits in the port](assets/credits_port.png)

## Hardware (Pac-Man board)

Z80 with no sound CPU · Namco WSG 3-voice sound · vertical 224×288 screen at 60.6 Hz.

| Address | Use |
|---|---|
| 0000–3FFF | program |
| 4000–43FF | screen tiles (by columns, right to left) |
| 4400–47FF | colour of each tile |
| 4C00–4FFF | RAM; stack from 4FB0; sprite attributes at 4FF0 |
| 5000–5007 | interrupt, sound, flip, protection, coins |
| 5040–505F | sound registers |
| 5060–506F | sprite positions |

## Program

- Start-up `0000`: memory check, start grid (`0B66`, about 160 frames) and clearing at `0246`.
- Main loop `027B`: one step per frame, waiting at `0393` for the interrupt to set `4C22`.
- Interrupt `0038`, in order: coins (`0BD2`), start buttons (`2BDD`), sprites (`13D6`), controls
  (`2DF7`), status lines (`2800`), sound (`320D`) and frame counter (`1050`).
- Outside a game: high scores (`3C80`), demonstration (`0575`), "PUSH START BUTTON" (`0C54`) and
  initials entry (`1DC4`).
- A frame of play is the sequence `030B`–`0383`, in `src/game/frame.c`. The order matters: each
  steering routine can override what the earlier ones decided.
- Level change `0424` (with the board dissolving, `12C6`) and life or player change `047F`.
- Texts: drawn with `2880`, with the data following the `CALL` and written backwards.
- Base board: `3000–31BF`, one nibble per cell (tiles F0–FF); drawn by `2E6F`.
- Make Trax protection: counter at `1800`/`3AB5`. The bootleg disables the checks with NOPs. The C
  code keeps the counter in RAM and the anti-tamper traps that write to RAM.
- Areas that look like leftovers of the development system's memory (not part of the game): the end
  of `0FC0`, `1E7B`, `3757–3803`, among others.

### Work RAM

The names are in [include/cr_ramdefs.h](include/cr_ramdefs.h) and `src/game/objects.h`: `4C1E`
credits (BCD), `4C20` game mode, `4C87` and `4C90` timers, `4D00`/`4D80` state of each player,
`4E00` score, `4E06` level, `4E07` pursuer, `4E12` pending footprints, `4E40` high score table.

Moving objects (described in [include/cr_play.h](include/cr_play.h)): coordinates at `4FE4`
(player), `4FE6` (ridden roller), `4FE8` and `4FEA` (enemies) and `4FEC` (pursuer); their
directions, sprites and limits are `10`, `20` and `30` bytes before.

### Behaviours of the original that are kept

- On squashing an enemy, the loop at `2D55` loses its counter and goes on walking through memory;
  something that looks close counts as contact with the second enemy (`cr_squash_enemies`).
- With two players, a footprint on the top row can be stored as 0, the end-of-column mark (`2481`):
  the following footprints reappear one column off. The classic mode keeps this; the extra mode
  avoids it.
- Waits inside a routine (points of a squash, of the pursuer, dissolve) call `cr_wait_frame`, which
  lets one interrupt through and draws that frame.

### Sound engine

- Requests: `4C5C` music (81–83), `4C5D`–`4C5F` effects; bit 7 means "start".
- A player takes 12 bytes (`4C50`); the effects are swapped in and out of it.
- Note byte: bits 0–2 duration (`3488`), bits 3–7 pitch (`3490`).
- Volume envelopes (`3447`): two 4-bit steps per byte, 0 = end.
- A 0 byte in a tune introduces **embedded Z80 code** that changes instruments or jumps; in C it is
  the function `command()` in `src/game/sound.c`.

## Layout

```
disasm/symbols.txt   annotations (edit here; crush.asm is generated)
tools/               extractor, disassembler, verifying assembler, WAV exporter
include/, src/game/  translated logic over a data model (no SDL, no CPU)
src/platform/        video, sound, data, options, high scores and menu (no SDL)
src/main_sdl.c       window, keyboard, gamepad and audio
tests/               comparison with the original (the only place with a Z80 interpreter)
```

The executable reads data tables from the ROM (included in `assets/gfx.dat`), but runs no Z80 code.

| `src/game/` | Routines of the original |
|---|---|
| `mainloop.c`, `frame.c` | start-up, main loop and frame of play |
| `interrupt.c`, `system.c` | video interrupt, counter, waits, protection |
| `frontend.c`, `demo.c` | high scores, initials, "push start", demonstration |
| `level.c`, `life.c` | board, levels, lives and turns |
| `player.c`, `paint.c`, `bonus.c` | movement, bridges, painting, points, holes |
| `enemy.c`, `pursuer.c`, `collision.c` | enemies, pursuer, squashing and catching |
| `screen.c`, `decor.c` | text, tiles and animated decorations |
| `sound.c` | sound engine |
| `boards.c`, `powers.c` | boards and powerups of the extra mode (not part of the original) |

## What is verified

- `crush.asm` rebuilds the 16,384 bytes identically.
- The whole program except the start-up memory check (236 of 6,741 instructions) is translated. Of
  the instructions the C program replaces, 158 are not executed in the tests: protections that
  cannot be reached on this board, carries and cases the data never produces.
- Routine by routine with random states, and during games played by the original: memory and
  hardware registers identical.
- Whole program, C alone against the original, frame by frame:
  - 100,000 frames without touching anything (title and demonstration);
  - 150 power-ons with random inputs (450,000 frames);
  - 720,000 frames of games up to level 20. Here the end of a board, of a level, an extra life or
    the loss of a life are sometimes forced, because random play does not get there on its own.
- The random numbers of the original (the Z80's R register) are replaced by a generator of our own;
  the tests give both sides the same sequence. The sequence of enemies will not be identical to that
  of the real machine.
- The dissolve between levels lasts as long as in the original (about 240 frames, 4 s), while its
  tune plays. It has no timer: it is simply what the Z80 takes, so `cr_dissolve` adds up the cycles
  of each path and lets a frame go by every 42,374 (50,688 minus the interrupt, 8,314 on average).
  The tests count the original's cycles and get the same frames.
- Limitation: in the tests the interrupt always arrives at the waiting points. If on the real
  machine a step lasted more than one frame, the order might differ.
- Options, saved high scores, four way joystick and menu: tests of their own in `tests/ui_test.c`
  (they have no equivalent in the original).
- Extra mode (`tests/board_test.c`): a player who cannot be caught completes 14 levels in a row; two
  players alternate 120 turns, each keeping their walls and their paint; on 12 levels the enemies
  and the third character walk the corridors. The difficulty and the behaviour of the enemies on the
  new boards have not been judged by playing.
- Powerups and bonuses (same file): where they appear and how long they last, the effect of each
  one, and 14 levels completed using the bomb and another 14 receiving everything non-stop. Also the
  copies of the enemies, the inverted joystick, the dry roller, the blackout and the PAINT
  indicator. On every board it is checked that no cell can be left half painted for ever. The game
  balance has not been judged.
- Tile and sprite colours: compared by eye with a reference screenshot of a game. In each pixel, the
  first bit of the ROM is the high one.
- Not checked against a real machine or MAME: the rest of the video drawing and the audio synthesis
  of `src/platform/`.
- Not tried by hand: keyboard, physical gamepad and full screen on a real display.

## Ideas for going on

- Play thoroughly in the window and compare picture and sound with MAME.
- Name the RAM fields still used as addresses, and name each tune and effect.
- About 2 KB of the disassembly remain unclassified (leftovers and data), plus an overlap at `108C`,
  which is a jump into the middle of an instruction.
