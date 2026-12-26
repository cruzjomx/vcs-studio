# Asset formats

Assets live in `assets/*.json`, one asset per file. VCS Studio writes them;
they are also meant to be edited by hand and kept in version control. Every
file has a `type` and a `name`; the name becomes the C identifier
(`ship` -> `SPR_SHIP`). `a26 assets` (run by `a26 build`) compiles them into
`build/assets.c` and `build/assets.h`. Numbers can be written as `"0x1E"`.

A [Classic](classic.md) project uses the same files, with these differences:

| Type | In Classic |
|---|---|
| sprite | each row is two lines of the TV. Each frame is a drawing: `SPR_BEE`, `SPR_BEE + 1`; also `SPR_BEE_FRAMES` and `SPR_BEE_HEIGHT`. `nusiz` is not used: `player_size()` |
| playfield | 22 rows of 16 columns, or of 32; another number of rows is stretched. More fields: see below. No 40 columns |
| sfx, song, phrase | the same; the `envelope` of a song and the `wav` of a phrase are not used |
| text | only here |
| scene, logo | only in CDFJ |

## sprite

```json
{
  "type": "sprite", "name": "bee", "nusiz": 0,
  "frames": [
    ["X......X", ".X.XX.X.", "..XXXX.."],
    [".X....X.", "X..XX..X", "..XXXX.."]
  ],
  "colors": ["0x1E", "0x1C", "0x1A"]
}
```

- `frames`: list of frames, each a list of rows, top row first, 8
  characters per row. `.` or space is clear, anything else is set.
- `colors`: one NTSC color per row, or a list of lists for per-frame colors,
  or `"color": "0x86"` for a single color.
- `nusiz`: default NUSIZ (0 one copy, 1/2/4 two copies close/medium/wide,
  3/6 three copies close/medium, 5 double, 7 quad width).
- `width`: width in pixels used by `collide()` helpers (default 8).
- `playfields`: only Classic, and only for [drawings in several
  banks](classic.md#drawings-in-several-banks): the ones where the sprite appears.

Generates `SPR_BEE` and an entry in `a26_sprites[]`.

## playfield

```json
{ "type": "playfield", "name": "level", "row_height": 16,
  "rows": ["................", "XXXXX...........", "XXXXXXXXXXXXXXXX"] }
```

16 columns per row (PF1 then PF2 of the left half). Generates
`const uint16_t pf_level[]`, `PF_LEVEL_ROWS` and `PF_LEVEL_HEIGHT`, for
`pf_load(pf_level, PF_LEVEL_ROWS, PF_LEVEL_HEIGHT, y)`.

With `"width": 40` the rows have 40 columns, for the asymmetric playfield:
`const uint8_t pf_level[]` (5 bytes per row, column 0 in bit 7) and
`PF_LEVEL_WIDTH`, for `pf_load40(pf_level, PF_LEVEL_ROWS, PF_LEVEL_HEIGHT, y)`.

In a Classic project a playfield has colors and margins, and its name is
`PF_LEVEL`, for `pf_load(PF_LEVEL)`:

```json
{ "type": "playfield", "name": "level", "margin": "wall",
  "row_colors": ["0x46", "0x36", "0x26"],
  "rows": ["XXXXXXXXXXXXXXXX", "................", "XXXX........XXXX"] }
```

- `row_colors`: a color per row, or `"color": "0x86"` for all of them.
- `margin`: the 16 pixels of each side. `extend` (without it) goes on with the
  first column, `wall` is a wall, `empty` is nothing.
- `width`: 16, and the right half is the mirror, or 32: see
  [two different halves](classic.md#two-different-halves).

## text

```json
{ "type": "text", "name": "ready", "text": "READY!" }
```

Classic only: up to six letters (A-Z, 0-9 and `! ? - . :`) that take the place
of the score. `TEXT_READY`, for `text_show()`.

## sfx

```json
{ "type": "sfx", "name": "shot", "frames": [[8, 2, 10], [8, 3, 8], [8, 4, 6]] }
```

One `[AUDC, AUDF, AUDV]` per frame (1/60 s on NTSC). Plays on channel 1.
Generates `SFX_SHOT`.

## song

```json
{
  "type": "song", "name": "theme", "volume": 8, "loop": true,
  "envelope": [15, 13, 11, 10, 9, 8],
  "melody": [["E5", 8], ["G5", 8], ["-", 16]],
  "bass":   [["C3", 32], ["A2", 32]]
}
```

- `melody` plays on channel 0, `bass` on channel 1 while no effect plays.
- Notes are `C4`, `F#3`, `Bb5`, or `-` for a rest; the number is the length
  in frames. Notes map to the closest TIA tone (AUDC 4, 12 or 6) for the
  project's TV standard; the TIA is not tuned like a piano, so some notes are
  off by a few cents.
- `envelope` scales the volume of each note frame by frame (0-15, the last
  value holds).

Generates `SONG_THEME`.

Longer songs are written as patterns played in an order; an entry can
transpose its pattern by semitones:

```json
{
  "type": "song", "name": "level", "volume": 8, "loop": true,
  "patterns": {
    "A": { "melody": [["C5", 8], ["E5", 8]], "bass": [["C3", 16]] },
    "B": { "melody": [["G5", 16]], "bass": [["G2", 16]] }
  },
  "order": ["A", "A+2", "B", "A-12"]
}
```

`a26 import song file.mid` writes a flat song from a MIDI file (every tempo
change is followed, highest voice as melody, lowest as bass, drums
ignored); `--melody` and `--bass` pick MIDI channels.

## Importing images

`a26 import sprite ship.png` reads a strip of frames, 8 pixels wide each
(`--frame-width`), up to 64 lines; transparent pixels, or pixels of the
top-left color, are clear, and each line gets the NTSC color nearest to its
most common color. `a26 import playfield level.png` reads 16 cells per row
(any multiple of 16 is scaled; 40-pixel images use columns 4-19); with
`--wide` it keeps 40 cells (or any multiple of 40) for the asymmetric
playfield. `a26 import logo title.png` reads 48 pixels per row (or a
multiple), up to 48 rows, with the nearest NTSC color of each row.

## logo

```json
{
  "type": "logo",
  "name": "title",
  "rows": ["XXXXXX......XXXXXX......XXXXXX......XXXXXX......", "..."],
  "colors": ["0x44", "0x46"]
}
```

48 cells per row (`X` set), up to 48 rows, one color per row (`"color"`
for a single one). The asset compiler emits `a26_logos[LOGO_TITLE]`, an
`a26_logo` (height, 6 bytes per line, colors) for `logo_draw()`.

## phrase

```json
{ "type": "phrase", "name": "warning", "text": "warning, warning" }
{ "type": "phrase", "name": "hello", "codes": ["HE", "EH", "LO", "OWWW"] }
```

SpeakJet codes for the AtariVox, and optionally a recording for consoles
without one:

```json
{ "type": "phrase", "name": "over", "text": "game over", "wav": "voice/over.wav", "rate": 6000 }
```

`wav` (a PCM WAV file, path relative to the project) is trimmed, filtered,
compressed and quantized to 4 bits at `rate` Hz (default 6000) for the CDFJ
sample mode; `speak(PHRASE_OVER)` uses it when no AtariVox is present.

With only `text`, the built-in dictionary
of game words (and letter rules for other words) produces the codes; with
`codes` (names or numbers), those are used as they are. VCS Studio's phrase
editor converts text and lets you fix the result. Generates `PHRASE_WARNING`.

Allophone names follow the SpeakJet manual (`IY`, `IH`, `EY`, ... `PO`) plus
the control codes `P0`-`P6` (pauses), `FAST`, `SLOW`, `STRESS`, `RELAX`,
`RESET`.

---
(c) 2026 JCV Games
