# VCS Studio

[![ci](https://github.com/cruzjomx/vcs-studio/actions/workflows/ci.yml/badge.svg)](https://github.com/cruzjomx/vcs-studio/actions/workflows/ci.yml)
[![release](https://img.shields.io/github/v/release/cruzjomx/vcs-studio)](https://github.com/cruzjomx/vcs-studio/releases)
[![license](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)

Atari 2600 development in C, for every kind of cartridge: the plain ones of
4K, 8K, 16K and 32K, with or without Superchip, and CDFJ, with an ARM
coprocessor. Draw sprites and playfields in the editor, write your game in C
or make it with clicks, and let the SDK take care of the kernel, the banks and
the timing.

![The start menu](docs/img/start-menu.png)

```
a26 new mygame --template rad
cd mygame
a26 play
```

No C needed to begin: open VCS Studio, choose one of 24 kinds of games, the hero
and the enemies, and press *Make the game and play* ([no code](docs/no-code.md)).

## Straight to a .bin, in one step

Every kind of project compiles directly to a `.bin`, the cartridge image that
emulators and flash cartridges play. There is nothing to assemble, link or
convert afterwards.

| Project | Size of the `.bin` | Plays on |
|---|---|---|
| Classic 4K | 4,096 bytes | any emulator, flash cartridge or EPROM of that size |
| Classic 8K (F8), with or without Superchip | 8,192 bytes | any emulator or cartridge with that format |
| Classic 16K (F6), with or without Superchip | 16,384 bytes | the same |
| Classic 32K (F4), with or without Superchip | 32,768 bytes | the same |
| CDFJ | 32,768 bytes | Stella, Harmony, Melody, PlusCart |

**In VCS Studio**, the same buttons for all of them:

- *Make the game and play* creates the game, compiles it and runs it.
- *Build* compiles the open project to `build/<name>.bin`.
- *Save the .bin...* puts the cartridge where you want it, such as an SD card.

**In a terminal**, a complete game with one command:

```
a26 make caves --game maze --hero cat --enemy bat --out caves.bin       # CDFJ
a26 make bricks --cart 8k --superchip --game bricks --out bricks.bin    # Classic
a26 make sword --cart 8k --game quest --seed 7 --out sword.bin          # Classic
```

And in the folder of a project that you already have:

```
a26 build                  # build/<name>.bin
a26 export mygame.bin      # builds it and saves it there
a26 play                   # builds it and plays it
```

In a CDFJ project, `build/arm.bin` is only the ARM code, a piece of the
cartridge. The one to play has the name of the project.

![The game maker](docs/img/game-maker.png)

New to it? Watch the [video tutorial](docs/video.md) or read the
[complete guide](docs/guide.md), both also inside the package. The
[quick start](docs/quickstart.md) gets you from nothing to
a game you changed yourself in fifteen minutes; with **scenes** a whole
game is made in the editor, without writing its logic.

(c) 2026 JCV Games

![Scene editor](docs/img/scene-editor.png)

![Examples: rad, pong, breakout, racer](docs/img/examples.png)

![VCS Studio](docs/img/studio.png)

![Code editor](docs/img/code-editor.png)

## What you get

| Part | What it does |
|---|---|
| `a26` | One command for the whole workflow: `make`, `new`, `build`, `export`, `library`, `run`, `check`, `debug`, `profile`, `shot`, `flash`, `watch`, `assets`, `import`, `playfield`, `driver`, `kernel eject`, `voice`, `doctor`; plain-language hints for slow code and hardware limits |
| `sdk/classic` | VCS Studio Classic: the kernel and the C library for cartridges without an ARM. Two players with a color per line, or seven lanes of sprites, missiles, ball, playfield of 32 columns (mirrored or not) with a color per row, paddles, score or text, sound and music, AtariVox and SaveKey, Superchip, code and drawings in any bank |
| `sdk/6507` | The 6507 kernel, compiled and assembled by [cc2600](https://github.com/cruzjomx/cc2600) (no external assembler): band kernel with per-band P0/P1 and missile/ball repositioning, 48-pixel text and logo lines, symmetric or asymmetric playfield, optional per-line colors, paddles and keyboard controller, TIA audio and CDFJ digital samples, AtariVox serial and SaveKey I2C |
| `sdk/arm` | The runtime your game links with: a scene engine that plays whole games from scene assets (behaviors, roles, shots, score, lives, levels, two players, scrolling up, down and sideways, a ball that breaks bricks, best scores), sprites with automatic band packing and fair flicker, bullets at their own x per band, playfield and 48-pixel text, input, state machine, sound effects and two-voice music, speech on the AtariVox or as digital samples, EEPROM, fixed point, fast memory helpers |
| `studio/` | VCS Studio, the graphical editor: start menu with the kinds of cartridge, examples, project settings, game maker (a complete game with a few clicks), library of ready-made sprites, sounds and songs, visual scene editor (drag and drop actors, behaviors, "when this, do that" rules), undo, sprites, playfields (16, 32 or 40 columns, ready-made templates) and logos (PNG import), sound effects, songs with patterns (MIDI import), phrases, a code editor with completion, build log with clickable errors and a built-in player with a debug panel |
| `emu/` | Headless emulator (6507 + TIA + RIOT, F8/F6/F4 banks, Superchip and CDFJ, ARM on Unicorn, AtariVox and SaveKey model, paddles, keyboard controller, NTSC and PAL palettes) used by `check`, `profile`, `shot`, the tests and the player |
| `player/` | `a26-player`: plays the game you just built in its own window, with sound, keyboard, game controllers and paddles; starts each new build by itself |
| `templates/` | `rad` (scenes, no game logic), `collect`, `shooter`, `platformer`, `pong` (paddles), `breakout` (40-column playfield), `racer` (scrolling), `blank`; for Classic: `catch`, `shooter`, `duel`, `climber`, `maze`, `bricks`, `race`, `dots`, `quest`, `blank` |
| Drivers | the original CDFJ driver, or Open CDFJ installed with `a26 driver install` ([drivers](docs/drivers.md)) |
| `docs/` | Complete guide, video tutorial, manual, asset formats, Space Hive case study, tutorials, hardware notes |

## Why the checks matter

Stella runs the cartridge's ARM code without a time limit; a Harmony does
not. A game that looks perfect in an emulator can roll or jump on real
hardware. `a26 check` runs your ROM on the bundled emulator with a bot on the
joystick and reports:

```
VCS Studio check: shooter (NTSC, 600 frames)
  scanlines      262..262 (want 262)  ok
  ARM VBLANK     12030 instructions, 57% of the Harmony budget
  ARM OVERSCAN   85 instructions, 0% of the Harmony budget
  1831 bytes free in CDFJ display data
  18940 bytes free for ARM code
  3749 bytes free in bank 0 (C code and tables)
  ARM RAM        1212 of 2048 bytes for variables (the stack uses the rest)
```

It also catches misaligned ARM word accesses, which Stella treats as fatal
and the hardware silently gets wrong. The budget figures come from the Space
Hive measurements on a Harmony Encore ([case study](docs/case-study-space-hive.md)).

## Install

Requirements: a C compiler, `make`, SDL2, SDL2_ttf, Unicorn, the ARM
toolchain and Rust (for cc2600). On Debian/Ubuntu:

```
sudo apt install build-essential libsdl2-dev libsdl2-ttf-dev libunicorn-dev \
                 gcc-arm-none-eabi libnewlib-arm-none-eabi fonts-dejavu-core pandoc cargo stella
git clone --recursive https://github.com/cruzjomx/vcs-studio
cd vcs-studio
make && sudo make install     # also builds cc2600, the 6507 compiler and assembler
a26 doctor            # checks everything; a26 doctor --install fetches what is missing
```

The `.deb` includes cc2600, so nothing else has to be built.
Prebuilt `.deb` packages are on the
[releases page](https://github.com/cruzjomx/vcs-studio/releases).

## A first game

```c
#include "assets.h"

static int x = 76;

void on_init(void)   { set_background(COLOR(9, 0)); }
void on_vblank(void)
{
    if (joy_left(0)) x--;
    if (joy_right(0)) x++;
    if (fire_pressed(0)) sfx_play(SFX_BEEP);
    sprite_draw(SPR_SHIP, x, 150, 0);
}
```

Start with [Your first game in 15 minutes](docs/tutorials/01-first-game.md),
then read the [manual](docs/manual.md).

## Documentation

- [The complete guide](docs/guide.md) and the [video tutorial](docs/video.md)
- [Which cartridge?](docs/cartridges.md): 4K, 8K, 16K, 32K or CDFJ
- [The guide of Classic](docs/classic.md) and [all its functions](docs/classic-reference.md)
- [The built-in emulator](docs/player.md)
- [A game without code](docs/no-code.md)
- [Quick start](docs/quickstart.md)
- [Scenes (RAD)](docs/rad.md)
- [Playfield templates](docs/playfields.md)
- [Cookbook](docs/cookbook.md)
- [CDFJ drivers](docs/drivers.md)
- [Contributing](CONTRIBUTING.md)
- [Manual](docs/manual.md): pipeline, memory map, kernel, runtime API, tools
- [Runtime reference](docs/reference.md): every call, type and constant
- [Commands and options](docs/commands.md)
- [Asset formats](docs/assets.md)
- [Architecture](docs/architecture.md)
- [Space Hive case study](docs/case-study-space-hive.md)
- [Hardware notes](docs/hardware-notes.md)
- Tutorials: [first game](docs/tutorials/01-first-game.md) ·
  [kernel in C](docs/tutorials/02-kernel-in-c.md) ·
  [sound and music](docs/tutorials/03-sound-and-music.md) ·
  [AtariVox speech](docs/tutorials/04-atarivox-speech.md) ·
  [high scores](docs/tutorials/05-high-scores.md) ·
  [ARM budget](docs/tutorials/06-arm-budget.md) ·
  [a boss with phases](docs/tutorials/07-boss.md) ·
  [a Classic game, from 4K to 8K](docs/tutorials/08-classic.md)
- API reference: `make docs` (Doxygen, output in `docs/api/`)

## Testing

`make test` builds every Classic game in every size, runs the worst case of its
kernel with several alignments of the data, and builds every template for NTSC and PAL plus AtariVox, digital
speech and display test cartridges, then checks scanlines, the ARM budget, an
EEPROM round trip across a page boundary, the SpeakJet byte stream, digital
speech output and the pixels of text lines and moved missiles. The line counts
of the emulator are matched against Stella's scanline counter.

## Credits

- cc2600 by Bruno Steux; CDFJ support and language extensions by cruzjomx (GPL-3.0)
- CDFJ driver and the Collect tutorial by Darrell Spice Jr (SpiceWare); Harmony
  C booter by Chris Walton, Fred Quimby and Darrell Spice Jr
- AtariVox and SaveKey by Richard Hutchinson (AtariAge)
- microui by rxi (MIT)
- Emulator core and the techniques in the runtime come from Space Hive by JCV

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Games you build are yours; the
runtime linked into them is GPL, like cc2600's output support code. See
[THIRD_PARTY.md](THIRD_PARTY.md) for the components and their licenses.
