# VCS Studio manual

New to the SDK? [Make a game without code](no-code.md) or follow the
[quick start](quickstart.md), then the
[scene guide](rad.md) and the [cookbook](cookbook.md).

1. [Installing](#1-installing)
2. [A project](#2-a-project)
3. [The build pipeline](#3-the-build-pipeline)
4. [Memory map](#4-memory-map)
5. [How a frame runs](#5-how-a-frame-runs)
6. [The kernel](#6-the-kernel)
7. [Runtime API](#7-runtime-api)
8. [AtariVox and SaveKey](#8-atarivox-and-savekey)
9. [Tools](#9-tools)
10. [VCS Studio](#10-vcs-studio)
11. [Limits and how to work with them](#11-limits)
12. [Debugging](#12-debugging)

---

## 1. Installing

See the README for the package list. `a26 doctor` prints what it found:

```
VCS Studio 3.1.0 (c) 2026 JCV Games
  SDK      /usr/local/share/vcs-studio/sdk
  headers  /usr/local/share/vcs-studio/cc2600/headers
  cc2600             ok       C compiler and assembler for the 6507 (cruzjomx fork, 0.5 or later)
  arm-none-eabi-gcc  ok       ARM compiler
  stella             ok       emulator (optional, a26 run --emu works without it)
  make               ok       build tool
```

Environment overrides: `A26_SDK` (sdk directory), `A26_TEMPLATES`,
`CC2600_HEADERS`, `CC2600` (compiler binary), `A26_VERBOSE=1` (print every
command).

## 2. A project

```
mygame/
  project.toml      settings
  src/*.c           your game (ARM side); optional when the game is made of scenes
  assets/*.json     sprites, playfields, sounds, songs, phrases, logos, scenes
  build/            generated: a26_config.h, assets.c/.h, cart.a, arm.bin, mygame.bin
  kernel/           optional, after `a26 kernel eject`
```

`project.toml`:

```toml
[project]
name = "mygame"
version = "0.1"

[video]
standard = "NTSC"        # NTSC (262 lines) or PAL (312)
kernel_lines = 192       # 228 is usual for PAL

[kernel]
missiles = true          # missiles and ball streams (3 more per line)
max_sprites = 16         # sprites per frame before flicker (up to 48)
user_display = 256       # display RAM bytes for a26_user_ram()
line_colors = false      # COLUBK and COLUPF on every line
playfield = "symmetric"  # or "asymmetric": 40 columns, a register per half

[input]
controllers = "joystick" # joystick, paddles or keypad (left port)
paddles = 2              # with controllers = "paddles": 1 or 2

[cartridge]
driver = "original"      # or "open" (Open CDFJ, see drivers.md)
# driver_file = "drivers/mine.bin"   # any other 2 KB CDFJ driver

[atarivox]
enabled = true
save_base = 0x3000       # first EEPROM byte of your game
```

Every option can also be changed in VCS Studio, *Project settings*.

## 3. The build pipeline

`a26 build` does, in this order:

1. `build/a26_config.h` from `project.toml`: lines, timers, feature flags.
   Rewritten only when it changes, so `make` does not rebuild for nothing.
2. `build/assets.c` and `build/assets.h` from `assets/*.json`
   ([formats](assets.md)). `assets.h` defines `SPR_*`, `SFX_*`, `SONG_*`,
   `PHRASE_*` and `PF_*`.
3. **cc2600** compiles `sdk/6507/a26_kernel.c` (or `kernel/a26_kernel.c`).
   Besides `build/cart.a` it writes `build/cart_cdfj_layout.h` with the
   offset of every `display` variable. That header is the contract between
   the two processors.
4. **arm-none-eabi-gcc** compiles the runtime (`sdk/arm`), your `src/*.c` and
   `build/assets.c` for the ARM7TDMI in Thumb mode, linked at `0x800` with
   the Harmony booter, into `build/arm.bin`.
5. **cc2600** assembles `build/cart.a`, which `INCBIN`s the CDFJ driver and
   `arm.bin`, into the 32 KB ROM with its built-in assembler. It also writes
   `cart.lst` (address, bytes, source) and `cart.sym` (used by `a26 debug`).
   `A26_ASM=dasm a26 build` assembles with dasm instead; the ROM is the same,
   byte by byte (`tests/run.sh` checks it when dasm is installed).

Order matters: the ARM code needs the layout that only exists after step 3.
`sdk/mk/a26.mk` holds the rules; you can call it directly with `make -f`.

## 4. Memory map

ROM (32 KB, as the Harmony sees it):

| Offset | Content |
|---|---|
| `$0000-$07FF` | CDFJ driver |
| `$0800-...` | ARM code and data (booter at `$0800`, C from `$0880`) |
| `$6000-$6FFF` | 6507 bank 1 (cc2600 `bank1`), only if used |
| `$7000-$7FFF` | 6507 bank 0: the kernel (CDFJ bank 6, power-up bank) |

Banks without 6507 code belong to the ARM; the build stops if the ARM code grows
into a 6507 bank.

Harmony RAM (8 KB at `0x40000000`):

| Address | Content |
|---|---|
| `+0x000` | driver state, datastream registers at `+0x098` |
| `+0x800` | display data (4 KB): `a26_comm`, bands, line streams, `a26_user` |
| `+0x1800` | ARM variables (`.data`, `.bss`), then the stack down from `+0x1FDC` |

The display data layout is decided by cc2600 from the `display` variables of
the kernel, in declaration order. `a26_comm` must stay first.

## 5. How a frame runs

```
VSYNC     3 lines
VBLANK    6507: inputs -> ARM call (FN_VBLANK) -> outputs, missiles/ball positioning
          ARM:  on_vblank(), sound and speech, display build (bands and streams)
KERNEL    one blank line, then bands:
            normal: setup + [missile/ball line] + P0 line + P1 line + body lines
            text:   setup + position line + HMOVE line + text lines + trailer
          or, in a frame with an EEPROM transfer: blank screen + I2C transfer
OVERSCAN  6507: one SpeakJet byte if requested -> ARM call (FN_OVERSCAN)
          ARM:  on_overscan(), frame counter
```

VBLANK and OVERSCAN are timed with `TIM64T`, so the frame length does not
depend on how long the ARM takes, as long as it finishes in time. The timer
values come from `a26 build` and were matched against Stella's scanline
counter for NTSC and PAL.

The 6507 is stalled while the ARM runs. On a Harmony that time is real:
see [section 11](#11-limits) and the [ARM budget tutorial](tutorials/06-arm-budget.md).

## 6. The kernel

`sdk/6507/a26_kernel.c` (C, cc2600) and `a26_kernel.asm` (cycle-counted
band loop). The visible screen is a list of **bands** read from datastream 9,
the generalization of Space Hive's display list. A normal band is a strip
of the screen with its own P0 and P1 position, NUSIZ and REFP:

```
setup line   read the band record (DS9), NUSIZ0/1, REFP0/1
M line       optional: move M0, M1 or the ball to a new x (Space Hive BAND3)
P0 line      HMP0, coarse loop, RESP0
P1 line      HMP1, coarse loop, RESP1
body lines   HMOVE, GRP0, GRP1, COLUP0, [COLUBK], PF1, COLUP1, PF2, [COLUPF],
             [ENAM0, ENAM1, ENABL], HMCLR, AUDV0 <- AMPLITUDE, [INPT0/1 -> DSWRITE]
```

The bracketed writes come from the project options. The cycle on which each
write ends:

| Option | Body line | Cycles |
|---|---|---|
| none | HMOVE 3, GRP0 8, GRP1 13, COLUP0 18, PF1 23, COLUP1 28, PF2 33 | 46 |
| `missiles` | + ENAM0 38, ENAM1 43, ENABL 48 | 61 |
| `line_colors` | COLUBK 23 (before PF1), COLUPF 43 | +10 |
| paddles | + `LDA INPT0 / STA DSWRITE` per paddle | +7 each |
| `asymmetric` | GRP0 8, GRP1 13, PF0 18, PF1 23, COLUP0 28, COLUP1 33, PF2 38, PF0 43, PF1 48, PF2 53 | 66 |

`a26 build` drops what does not fit in 76 cycles and says so: the
asymmetric playfield turns missiles and line colors off and reads one paddle; with
missiles and line colors there are no paddles; with missiles, one paddle.
The pixel each late write reaches: COLUPF from pixel 61 (the playfield left
of it keeps the previous line's color), COLUP1 from pixel 16 (31 in the
asymmetric kernel, where COLUP0 comes from pixel 16). Columns 0-1 of the asymmetric playfield, like PF0 of
the symmetric one, sit under the HMOVE bar.

Every band record is read at the start of a fresh line: the body loop ends
its last line with `WSYNC`. A band therefore costs the same number of lines
whatever the body line before it, which keeps the frame at 262/312 lines
for every combination of options (Stella and the built-in emulator agree on
all of them; `tests/kernel` holds two of these projects). After the last
band the kernel waits 26 cycles before starting the overscan timer, so the
timer expires in the middle of a line, away from the edge where a few
cycles of difference would add a line.

A **text band** (Space Hive TEXT) draws a 48-pixel line: P0 and P1 with
three close copies and vertical delay, six bytes per line from datastream
10. It costs a setup, a position and an HMOVE line before the text and a
trailer line after it. A **logo band** (Space Hive LOGO) is the same with a
color byte before the six graphics bytes of each line, written to COLUP0
and COLUP1 in the time the text line spends in `NOP`s.

**Paddles**: VBLANK holds the paddle capacitors grounded (`$82`) and the
kernel releases them on its first line; every body line stores INPT0 (and
INPT1) through DSWRITE into a buffer in display data. In OVERSCAN the ARM
finds the first sample with bit 7 set and maps it back, through the bands
of that frame, to a screen row: `paddle(n)` is that row. **Keypad**: in
OVERSCAN the kernel drives the four rows of a keyboard controller through
SWCHA bits 4-7 and reads the columns from INPT0, INPT1 and INPT4 (8 lines);
the 12 bits reach the ARM in the input block.

Every body line copies the CDFJ AMPLITUDE to AUDV0 (as do the timer waits),
which plays digital speech; between phrases the ARM points the sample at a
constant block that holds the music volume of channel 0.

Every body line fetches one byte per register from its datastream with fast
fetch (`LDA #n` reads stream n): no table lookups, no branches. HMOVE is
issued on every body line, so the left 8 pixels are always blank (the
Activision "comb" is not visible).

The runtime packs everything into bands, in y order: two sprites per band,
a new band 4 lines below the lowest sprite of the previous one; a text line
in a band of its own; a missile or ball draw at a new x moves its object in
the header of a band (one object per band, about 5 lines between draws of
the same object at different x). A sprite with no free slot is dropped for
one frame, and comes first in the next one, so crowded rows
flicker evenly instead of losing objects. This is the Space Hive formation
kernel, made general.

**Positioning** is computed on the ARM: a pixel becomes a coarse loop count
`n` and an HM value. Both player lines have the same shape, so one formula
serves both players (`RESPx` ends on cycle `11 + 5n`, pixel `15n - 30`); the
M line ends on `10 + 5n` (pixel `15n - 34`). `a26 kernel eject` copies the kernel into your project if you
need a different one; see [tutorial 2](tutorials/02-kernel-in-c.md).

## 7. Runtime API

Every declaration is in the [reference](reference.md); `make docs` makes a Doxygen
version. Overview (`sdk/arm/a26.h`):

**Callbacks**: `on_init()`, `on_vblank()`, `on_overscan()`. Define the ones
you need; missing ones are empty.

**Scenes** (RAD): `scene_start()`, `scene_run()`, `scene_play()`,
`scene_score()`, `scene_lives()`, `scene_win()`, `scene_lose()`, actors
(`actor_get()`, `actor_of()`, `actor_spawn()`, `actor_kill()`) and the
`on_scene_event()` callback. See the [scene guide](rad.md).

**Playfield hit tests**: `pf_hit(x, y)`, `pf_hit_box(x, y, w, h)` in
screen pixels, in any playfield mode.

**Driver**: `a26_driver_version()`, `a26_extra_ram(&size)`
([drivers](drivers.md)).

**Frame and states**: `a26_frame`, `state_go()`, `state_now()`,
`state_frames()`, states `STATE_SPLASH`, `STATE_MENU`, `STATE_GAME`,
`STATE_GAME_OVER`, `STATE_USER`.

**Input**: `joy_left/right/up/down(p)`, `fire(p)`, `fire_pressed(p)`,
`switch_reset()`, `switch_select()`, `switch_bw()`, `difficulty(p)`.

**Colors and playfield**: `COLOR(hue, lum)`, `set_background()`,
`set_pf_color()`, `pf_mode(PF_REPEAT|PF_REFLECT [| PF_SCORE | PF_PRIORITY], ball_size)`,
`pf0_set()`, `pf_clear()`, `pf_set/pf_reset/pf_get(col, row)`,
`pf_rows(row, n, mask)`, `pf_load(map, rows, row_height, y)`, `pf_scroll(dy)`.
The playfield grid is 16 columns (PF1 and PF2 of the left half) by
`kernel_lines` rows; the right half repeats or mirrors it. With
`playfield = "asymmetric"` the grid is 40 columns (PF0, PF1, PF2 of each
half) in rows of two lines: `pf_set/pf_get` take columns 0-39,
`pf_rows40(row, n, bits[5])` and `pf_load40(map, rows, row_height, y)` take
40-bit rows, and the 16-column calls draw their pattern on both halves.

**Line colors** (`line_colors = true`): `line_bg(row, c)`,
`line_pf_color(row, c)`, `line_colors_fill(row, n, bg, pf)`. Without the
option they set the whole-screen colors. Band header lines keep the last
color.

**Sprites**: `sprite_draw(id, x, y, frame)` returns a handle for this frame;
`sprite_flip()`, `sprite_nusiz()`, `sprite_color()`. Missiles and ball:
`missile_draw(m, x, y, h)` (up to 8 per frame, each at its own x),
`missile_color(m, c)`.

**Text**: `number48_draw(y, value, digits, color, scale)` and
`text48_draw(y, "SCORE0", color, scale)`, a 48-pixel line of 6
characters across the middle; `logo_draw(a26_logos[LOGO_NAME], y)`, a
48-pixel image with a color per line. Text and logos share 336 bytes per
frame (6 per text scanline, 7 per logo line, three bands at most).
`text_print(col, y, "TEXT", scale)`
and `score_print(col, y, value, digits, scale)`, 3x5 font in the playfield,
4 characters per half.

**Paddles and keypad**: `paddle(n)` (0 to `A26_ROWS - 1`, the row where
the capacitor charged in the last frame), `paddle_fire(n)`; `keypad(k)`,
`keypad_pressed(k)` and `keypad_get()` with keys 0-11 in the order
1 2 3 4 5 6 7 8 9 \* 0 #.

**Sound**: `sfx_play()`, `sfx_busy()`, `music_play()`, `music_stop()`,
`audio_set()` for direct register control.

**Speech**: `speak(id)` uses the AtariVox when present and the phrase's
digital sample otherwise; `voice_play()`, `voice_busy()`, `voice_stop()`.
AtariVox only: `avox_present()`, `avox_say()`, `avox_phonemes()`,
`avox_busy()`, `avox_stop()`, `avox_volume/speed/pitch()`.

**EEPROM**: `save_write()`, `save_read()`, `save_busy()`, `save_ok()`,
`hiscore_load/save/insert()`.

**Utilities**: `rand8()`, `rand16()`, fixed point `fx`, `FX()`, `FX_INT()`,
`fx_mul()`, `fx_div8()`, `collide()`, `mem_set32()`, `mem_copy32()`,
`a26_user_ram()`.

## 8. AtariVox and SaveKey

The AtariVox sits in the right joystick port: bit 0 is the SpeakJet serial
input, bit 1 its READY line, bits 2 and 3 the I2C bus of the 24LC256 EEPROM
(the same EEPROM a SaveKey has). The ARM has no access to the console's
ports, so the runtime turns your calls into requests that the 6507 carries
out:

- **Speech**: the queue sends one byte per frame in OVERSCAN, only when
  READY is high. A byte at 19200 baud takes about 8.6 scanlines of the
  overscan. One byte per frame (60 per second) is several times what the
  SpeakJet speaks.
- **EEPROM**: one transfer of up to 16 bytes per frame. That frame keeps the
  screen blank and runs the I2C transfer during the kernel time, so the frame
  length never changes. Writes are split at 64-byte page boundaries and the
  next transfer waits one frame for the write cycle.

`save_base` in `project.toml` is the first EEPROM byte of your game. The
EEPROM is shared by every AtariVox/SaveKey game: use the address range
allocated to your game (AtariAge keeps the list) and keep the default only
for testing. `a26 check` reminds you while it is the default.

`a26 run` starts Stella with `-rc AtariVox` when the project uses it. The
built-in player emulates the EEPROM and shows the SpeakJet bytes it receives.

**Digital speech without an AtariVox.** A phrase with a `"wav"` also carries
a 4-bit sample (`"rate"`, 6000 Hz by default, about 3 KB per second of
speech). `speak()` plays it through the CDFJ sample mode when no AtariVox
answered: the driver's counter walks the sample, the kernel copies AMPLITUDE
to AUDV0 on every body line and in the timer waits, and the ARM moves the
pointer every frame because the counter only covers 2 KB (Space Hive v5).
Channel 0 is taken from the music while a sample plays. Speech is silent
while the ARM runs (the 6507 is stalled), which is why the music stays on
the TIA oscillators. `a26 voice file.wav` writes `file_4bit.wav` to hear the
result before building.

## 9. Tools

In short; every option is in [commands and options](commands.md).

| Command | Purpose |
|---|---|
| `a26 new <name> [--template t] [--pal] [--no-avox]` | new project from `rad`, `collect`, `shooter`, `platformer`, `pong`, `breakout`, `racer` or `blank` |
| `a26 make <name> [--game g] ...` | a complete game without code, up to the `.bin` ([no code](no-code.md)); `a26 make list` |
| `a26 export [file.bin]` | build and copy the ROM where you want it |
| `a26 library list / add sprite\|sfx\|song n [--as m]` | ready-made sprites, sounds and songs |
| `a26 build [--scene s]` | build `build/<name>.bin`; errors keep file:line and get a hint; warns about `float` and divisions; `--scene` starts the game at scene s |
| `a26 playfield list / preview t [f.png] / new name --from t` | ready-made playfields ([templates](playfields.md)); `--seed n`, `--wide` |
| `a26 driver list / install f / info rom / swap rom --to open\|original` | CDFJ drivers ([drivers](drivers.md)) |
| `a26 play [file.bin]` | build and play in the [built-in emulator](player.md), or play a ROM |
| `a26 run [--emu]` | build and play in Stella, or in the built-in emulator without it |
| `a26 check [--frames n] [-v]` | scanlines, ARM time against the Harmony budget, ROM/RAM map, misaligned accesses; `-v` lists bad frames |
| `a26 profile [--from n] [--frames n] [--html f]` | ARM instructions per function and frame |
| `a26 shot [f.png] [--frames n] [--joy UDLRFS]` | screenshot after n frames with the given input (S presses RESET once) |
| `a26 flash [dir]` | copy the ROM to a Harmony or PlusCart SD card |
| `a26 watch` | rebuild whenever `src/`, `assets/` or `project.toml` change |
| `a26 assets` | regenerate `build/assets.*` only |
| `a26 kernel eject` | copy the 6507 kernel into `kernel/` |
| `a26 voice f.wav [--rate n]` | encode a WAV as 4-bit speech and write `f_4bit.wav` to listen to |
| `a26 debug` | interactive debugger, see [section 12](#12-debugging) |
| `a26 import sprite f.png [--frame-width w]` | PNG strip of frames to a sprite asset |
| `a26 import playfield f.png [--row-height h] [--wide]` | PNG 16 cells wide (or a multiple, or 40) to a playfield asset; `--wide` keeps 40 columns |
| `a26 import logo f.png` | PNG 48 pixels wide (or a multiple), up to 48 lines, to a logo |
| `a26 import song f.mid [--melody ch] [--bass ch]` | MIDI file to a song: highest voice as melody, lowest as bass |
| `a26 docs [page]`, `a26 docs video` | open the [guide](guide.md), a page of it or the [video](video.md) |
| `a26 doctor [--install]` | check and install the toolchain |

`check` and `profile` drive the game with a bot (directions, fire, RESET
every 5 seconds). For a specific situation, add a debug key to your game or
start in the state you want to measure.

## 10. VCS Studio

`vcs-studio [project-dir]` opens the editor. Without a project it shows
the start menu: the [kind of cartridge](cartridges.md), and then the [game maker](no-code.md), the examples, or a project
to open (with the recent ones). The left panel lists
the project's assets and sources and has the build buttons and *Project
settings* (every option of `project.toml`, including the driver); the
editor area changes with the selected asset:

- **Scene**: the screen with its playfield and actors; drag actors to move
  them, set their behavior and role, the rules, music and sounds; *Play
  from this scene*. See the [scene guide](rad.md).

- **Sprite**: paint on the grid (click and drag), per-line colors from the
  NTSC palette, frames, NUSIZ preview with copies and stretch, animation,
  import from a PNG strip.
- **Playfield**: 16 columns by n rows (40 with *40 columns*, for the
  asymmetric playfield), row height, full-screen preview in reflected or
  repeated mode, ready-made [templates](playfields.md) with a seed for the
  random ones, import from a PNG.
- **Logo**: 48 columns by up to 48 rows with a color per row, preview,
  import from a PNG.

![Logo editor](img/logo-editor.png)
- **Sound effect**: one row per frame (AUDC, AUDF, AUDV) with a graph and
  live preview.
- **Song**: patterns of melody and bass (note/length lists), the order they
  play in with transposition (`A A+2 B A-12`), transpose buttons, envelope,
  volume, loop, MIDI import and live preview with the TIA tuning of the
  project's TV standard.
- **Code**: the files of `src/` open in the built-in editor: C syntax colors
  with the runtime API and asset ids highlighted, completion of those names
  (Tab or Enter), the prototype of the name under the cursor, build errors
  marked on their lines, undo and clipboard. *Open in external editor* hands
  the file to `$VISUAL`/`$EDITOR`.
- **Phrase**: English text to SpeakJet allophones, an allophone palette,
  the length estimate, and the WAV used for digital speech with a *Play
  sample* button that plays it as the console will.
- **Run** builds and opens the built-in player, which shows scanlines and
  ARM instructions per frame and the speech bytes sent to the AtariVox.
  Colors follow the project's TV standard (NTSC or PAL palette). Paddle
  projects: the mouse X (or the arrows) turns paddle 0, A/D paddle 1,
  Space and Ctrl are the buttons. Keypad projects: the digit keys, Z or
  keypad `*` for \*, X or keypad `/` for #. `a26 run` with Stella selects
  the paddles or the keyboard controller on the left port.
- **Log** shows the build output; error lines open the file at that line in
  the code editor.
- The player has a **Debug** panel: pause, step one frame or one 6507
  instruction, registers, beam position, disassembly and console RAM.

- **Play in a window** opens the [built-in emulator](player.md); later builds
  start in it by themselves.
- **Library**: ready-made sprites, sounds and songs, in their editors and in
  the scene editor.
- **Save the .bin**: builds and writes the cartridge file, or copies it to
  the SD card of a Harmony or PlusCart.

`Ctrl+S` saves every modified asset. `Ctrl+Z` and `Ctrl+Y` undo and redo in
the asset editors (32 steps).

## 11. Limits

| Limit | Value | Notes |
|---|---|---|
| Sprites per frame | `max_sprites` (16, up to 48) | more are ignored |
| Sprites per band | 2 | a third one flickers |
| Bands | 24 | |
| Band spacing | 4 lines | lowest sprite of a band to the top of the next; 5 for a band that moves a missile |
| Missile/ball draws | 8 per frame | one object moved per band; a draw with no band takes the place of the one that has been shown for longer |
| 48-pixel text and logos | 3 bands, 336 bytes per frame | 4 extra lines each |
| Paddle resolution | one step per body line | header lines are not sampled |
| Digital speech | about 3 KB of ROM per second at 6 kHz | |
| Kernel lines | `kernel_lines` | header lines included |
| ARM RAM | 2 KB | variables and stack; `a26 check` shows the use |
| Display RAM | 4 KB | about 1.8 KB left with missiles on |
| ARM time | about 500 instructions per TIM64T unit | VBLANK budget for NTSC: 22 000 |
| EEPROM transfer | 16 bytes per frame | one blank frame each |

Two visual details of the kernel: the setup and positioning lines of a band
show the previous line's playfield, and their left 8 pixels are not blanked
by HMOVE (only visible over a non-black background or PF0 there). The color
of P1 left of pixel 16 and the missile/ball enables left of their write point
take effect one line late; the runtime starts such missiles one line earlier
to compensate.

## 12. Debugging

`a26 debug` loads the ROM of the project with its symbols and reads
commands from the terminal (or from a script on stdin):

```
s [n]            step n 6507 instructions        f [n]   run n frames
c [n]            run to a breakpoint or a watch (at most n frames)
b addr|label     6507 breakpoint                 bl, bd n
ab function      ARM breakpoint on a function of your game or the runtime
w var|$addr [n]  watch console RAM               wd name [n]  watch display data
wl, wx n         list, delete watches
r                registers, beam position, next instructions
d addr|label     disassemble                     m [addr] [n]  console RAM
dd name [n]      display data by name            ee addr [n]   EEPROM
arm              ARM instructions per call       in [UDLRF]    joystick
pad n value      paddle knob 0..255              key [keys]    keypad, e.g. key 15#
reset, shot [file], q
```

A watch stops `c` right after the instruction that changes its bytes and
prints the offset with the old and new values; `wd a26_bands 13` watches
the first band record. An ARM breakpoint stops when the function is
entered; the 6507 is shown at the instruction after the CALLFN that started
the ARM. Example:

```
$ printf 'ab on_vblank\nc\nwd a26_comm 8\nc 10\nq\n' | a26 debug
```

The Studio player has the same controls in its **Debug** panel.

---
(c) 2026 JCV Games
