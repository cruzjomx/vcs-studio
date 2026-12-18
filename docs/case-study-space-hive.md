# Case study: Space Hive

Space Hive (JCV, 2026) is a 32 KB CDFJ shooter for Harmony/Harmony Encore,
UnoCart/PlusCart and Stella 6.x: a 40-enemy formation, bosses, two
simultaneous players, a 3-voice score and digital speech. Its first version
was an F6SC game; the CDFJ version moved the whole game to the ARM and left
the 6507 a display list to follow. VCS Studio is, to a large degree, the
generalization of what had to be learned to ship it. This document walks
through those lessons and points to the SDK code that carries each one.

![The shooter template](img/shooter.png)

## 1. The 6507 follows a list, the ARM decides everything

Space Hive's 6507 bank (`asm/bank6.asm`) contains no game logic. The ARM
writes a **display list** of segments: BAND (reposition P0 and P1, then draw
N lines), BAND3 (like BAND with one more line that repositions a missile or
the ball), TEXT (48-pixel score line with an asymmetric playfield), BLANK
(N black lines), LOGO (48-pixel title with a color per line) and END. The
6507 jumps from one segment to the next through `FASTJMP` (a `JMP $0000`
whose target comes from the DSJMP1 datastream) and copies every line with
fast fetch (`LDA #DSn`, 2 cycles).

**In the SDK**: the kernel is a list of bands read from a datastream
(`a26_draw_bands` in `sdk/6507/a26_kernel.asm`). Normal bands carry Space
Hive's BAND and BAND3 (an optional line that moves a missile or the ball);
text bands are its TEXT segment (`text48_draw()`) and logo bands its LOGO
segment (`logo_draw()`). The asymmetric playfield of Space Hive's TEXT line
is a project option for the whole screen (`playfield = "asymmetric"`), at
the price of the missile writes. A game that needs other segments, BLANK for
instance, can `a26 kernel eject` and add them following the same pattern
([tutorial 2](tutorials/02-kernel-in-c.md)).

## 2. Forty enemies without flicker

A formation of 40 enemies does not fit in two hardware players unless each
row uses **NUSIZ copies**. Space Hive draws each row with one or two
players whose copy pattern (two or three copies, close or medium) and x
offset are chosen from the enemies still alive in that row. Bands of
variable height put P0 and P1 where the objects are; flicker happens only
when a diving enemy crosses a row.

v5.4 refined this: each row is split into two half-rows (even and odd
slots); if a row fits in one player with copies, the other player is left
free for a diving enemy. When three or more objects collide in one band,
the priority **alternates every frame**, which gives an even 30 Hz flicker
instead of objects disappearing for several frames.

**In the SDK**:
- the band allocator (`alloc_bands()` in `sdk/arm/a26_core.c`) packs sprites
  into bands of two slots and, when a third sprite wants a full band, keeps
  the two with the highest priority; the priority rotates every frame;
- `sprite_nusiz()` lets a game draw a row of copies with one sprite;
- the shooter template uses the copy trick: a 4 x 6 formation drawn with 8
  sprite draws, with a table that maps the alive pattern of three bees to a
  NUSIZ value and an x offset (`copies_nusiz[]`, `copies_off[]`).

## 3. Bullets without flicker

v4 added the BAND3 segment: one more line that repositions M0, M1 or the
ball in the middle of the screen, so the ARM can distribute up to 8 bullets
over three objects.

**In the SDK**: `missile_draw()` can be called up to 8 times per frame. The
allocator moves an object in the header of a band when a draw wants it at a
new x (one object per band, an extra header line), and the shooter template
drops three bombs with the ball this way.

## 4. The real ARM is slower than the emulator

The most important lesson came with v5.1. On a Harmony the screen jumped
when the player fired; in Stella it never did. **Stella does not limit the
time the ARM takes**; the Harmony runs the ARM while the 6507 waits, and if
the display build does not finish inside VBLANK the frame gets longer.
The worst case measured 66 000 instructions in VBLANK and 14 500 in
overscan. The fixes:

- bullets: a per-line flag table computed once instead of searching lists on
  every line;
- objects sorted by index instead of copying structures with a byte-wise
  `memcpy`; `memcpy`/`memset` by words;
- **no software division in the frame**: a reciprocal table for the return
  to formation, `x / 15` by multiplication, the score by subtraction, glyphs
  by table;
- the band loop rewritten with local pointers;
- VBLANK given more time (56 TIM64T units) and overscan less (22).

That brought the worst case to 33 000 and 8 400 instructions. v5.4 reached a
29 000 peak with division-free loops, and v6 measured title 24 900, play
28 600, warp 28 900, boss 28 000 against a **budget of 30 000, 10 % under
what was proven on a Harmony**.

**In the SDK**:
- `a26 check` measures ARM instructions per call and compares them with
  about 500 instructions per TIM64T unit of the phase, the figure derived from
  those measurements (30 000 / 56 = 535, rounded down);
- `a26 profile` reports instructions per function (the role of Space Hive's
  `armcount.py` and `armprof2.py`);
- the runtime follows the same rules: `fx_div8()` uses a reciprocal table
  built by the compiler, `place()` divides by 15 with a multiply-shift,
  `score_print()` subtracts, `mem_set32()`/`mem_copy32()` work by words,
  `build_display()` copies with local pointers;
- `a26 check` also flags misaligned word accesses, which the ARM7TDMI does
  not trap: it simply writes the wrong bytes (Stella stops with a fatal error).

## 5. Music on the TIA, voices on the CDFJ

v3 played a 3-voice score with the CDFJ music mode. v5 added speech with the
sample mode (4 bits, 7.5 kHz, two samples per byte; the ARM advances the
sample pointer every frame and the 6507 copies AMPLITUDE to AUDV0 on every
line). Then v5.2 found that the music hummed: the digital output stops
whenever the 6507 stops copying samples, which happens every time the ARM
runs. The music went back to the TIA oscillators (channel 0 melody, channel
1 bass when no effect plays, volume envelopes), and the digital mode was kept
for the voices only. Audio mode changes are applied in VBLANK to avoid
clicks, and each phrase ends with a silent tail.

**In the SDK**: `sdk/arm/a26_sound.c` is that model: TIA melody on channel 0,
bass on channel 1 yielding to sound effects, per-song envelopes, registers
written once per frame in VBLANK. Tuning tables (`a26_notes`) are generated
for the project's TV standard. Speech goes to the **AtariVox** when one is
connected (no ROM, no 6507 time per line) and otherwise to the CDFJ sample
mode exactly as Space Hive does it: 4-bit samples, the pointer advanced by
the ARM every frame, mode and pointer changes in VBLANK, a silent tail, and
the music volume delivered through AMPLITUDE between phrases
(`sdk/arm/a26_voice.c`; `a26 voice` replaces `voice.py`).

## 6. Tools around the game

Space Hive shipped with its own tools: `gen.py` (sprites and font to tables),
`voice.py` (trim, filter, compress and quantize speech), `musicwav.py`
(record the TIA music to WAV), `armcount.py`/`armprof2.py`/`armmax.py`
(ARM instruction counts) and `check.py` with an emulator that measures lines
per frame (6507 + TIA in C, the ARM through Unicorn).

**In the SDK** these became:

| Space Hive | VCS Studio |
|---|---|
| `gen_sprites.py`, `tools/gen.py` | Studio sprite/playfield editors and `a26 assets` |
| `tools/armcount.py`, `armprof2.py` | `a26 profile` |
| `tools/check.py`, `emu/` | `a26 check`, `emu/` (the same core, extended with the AtariVox model and misalignment checks) |
| `tools/voice.py` | `a26 voice`, phrase assets with `"wav"`, Studio phrase editor |
| `tools/musicwav.py` | Studio song preview |

One detail from v6: the Space Hive emulator counted 264 lines where the
hardware saw 262. VCS Studio's copy was corrected against Stella's scanline
counter, so `a26 check` and Stella agree for NTSC and PAL.

## 7. Space and RAM

Later versions fought for bytes: per-voice sample rates, tuning tables that
keep only the notes in use, `-mno-thumb-interwork`, `-fno-reorder-blocks`,
graphics data placed with a linker section in a free part of the 6507 bank,
and variables moved to free display RAM so the stack would not overwrite
them.

**In the SDK**: `a26 check` prints free bytes per bank, free display RAM and
the ARM RAM in use; `a26_user_ram()` gives the game the display RAM left over
(`user_display` in `project.toml`); the build already uses `-Os`,
`--gc-sections` and per-function sections.

---
(c) 2026 JCV Games
