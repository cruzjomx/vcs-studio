# Commands and options

Everything a26, VCS Studio and the player accept. Commands marked with a project
(P) run inside its folder, where `project.toml` is. They end with status 0 when all
went well, so they work in scripts and in a Makefile.

## Making games

### a26 make \<name\>

A complete game without code, up to the `.bin` ([no code](no-code.md)).
`a26 make list` shows the kinds of games.

| Option | Values | Without it |
|---|---|---|
| `--game g` | maze, invaders, platform, catch, hunt, survive, river, climb, duel, crossing, pong, bricks, race, run, flight | maze |
| `--hero s`, `--enemy s`, `--item s` | a sprite of the library (`a26 library list`) | the ones of that game |
| `--levels n` | 1 to 5 | 3 |
| `--difficulty d` | easy, normal, hard | normal |
| `--colors c` | night, ocean, forest, lava, dusk | night |
| `--music s` | a song of the library, or `none` | the one of that game |
| `--title TEXT` | up to six letters and digits | the name of the game kind |
| `--seed n` | any number: other mazes, other positions | 1 |
| `--two-players` | one or two players together; in pong, a friend in place of the computer | one |
| `--paddles` | paddles in place of the joystick, in pong and bricks | joystick |
| `--save-scores` | five best scores, with initials | no |
| `--pal` | a game for PAL | NTSC |
| `--out f.bin` | also writes the cartridge there | only `build/` |

For a cartridge without an ARM ([Classic](classic.md)):

| Option | Values | Without it |
|---|---|---|
| `--cart c` | 4k, 8k, 16k, 32k (or cdfj) | cdfj |
| `--superchip` | 128 more bytes of RAM, from 8k up | no |
| `--game g` | catch, shooter, duel, climber, maze, bricks, race, dots, quest | catch |
| `--paddles` | paddles, in duel and bricks | joystick |
| `--seed n` | another map, in quest | 1 |
| `--arena n` | 1, 2 or 3 | 1 |

`--hero`, `--enemy`, `--item`, `--difficulty`, `--colors`, `--music`, `--title`,
`--save-scores` (one, the best), `--pal` and `--out` are the same.

### a26 new \<name\>

A project from an example.

| Option | Meaning |
|---|---|
| `--template t` | blank (the default), collect, shooter, platformer, rad, pong, breakout, racer |
| `--pal` | for PAL |
| `--no-avox` | without speech and EEPROM |
| `--cart c`, `--superchip` | a Classic project. Its templates: blank (the default), catch, shooter, duel, climber, maze, bricks, race, dots, quest |

### a26 library

`a26 library list` shows the ready-made sprites, sounds and songs.
`a26 library add sprite|sfx|song <name>` (P) copies one into `assets/`; `--as other`
gives it another name and `--force` replaces a file that exists.

### a26 playfield

`a26 playfield list` shows the ready-made playfields and
`a26 playfield preview <t> [f.png]` draws one. `a26 playfield new <name> --from <t>`
(P) adds it to the project; `--seed n` changes the random ones, `--wide` makes it 40
columns (32 in Classic), `--force` replaces a file that exists. See [playfields](playfields.md).

### a26 import (P)

| Command | Reads | Options |
|---|---|---|
| `a26 import sprite f.png` | a strip of frames | `--frame-width n` when a frame is not 8 pixels wide |
| `a26 import playfield f.png` | 16 cells per row | `--row-height n` lines per row (8), `--wide` for 40 (32 in Classic) |
| `a26 import logo f.png` | 48 pixels wide | |
| `a26 import song f.mid` | a MIDI file | `--melody ch`, `--bass ch`: channels, when the choice is not right |

All of them take `--name n` (without it, the name of the file) and `--force`.

## Building and playing

| Command | Does | Options |
|---|---|---|
| `a26 build` (P) | builds `build/<name>.bin` | `--scene s`: the game starts at that scene, for testing |
| `a26 play [f.bin]` | builds and plays in the [built-in emulator](player.md), or plays a ROM | the ones of `a26-player`, below |
| `a26 run` (P) | builds and plays in Stella, or in the built-in emulator without it | `--emu`: never Stella; `--avox`: with an AtariVox although the project has it off |
| `a26 watch` (P) | builds again when a file changes | |
| `a26 export [f.bin]` (P) | builds and copies the cartridge | |
| `a26 flash [folder]` (P) | copies it to the SD card of a cartridge | |
| `a26 assets` (P) | only compiles `assets/*.json` | |

## Looking inside

| Command | Does | Options |
|---|---|---|
| `a26 check` (P) | a robot plays; scanlines, time of the ARM or of the 6507, memory | `--frames n` (600), `--scene s`, `-v`: lists the bad frames |
| `a26 profile` (P) | ARM instructions of each function (CDFJ) | `--from n`, `--frames n` (300), `--html f` |
| `a26 shot [f.png]` (P) | a picture of the game | `--frames n` (120), `--joy UDLRFS`: held keys, S presses RESET |
| `a26 debug` (P) | the [debugger](manual.md#12-debugging) | |
| `a26 voice f.wav` | how a recording will sound as digital speech | `--rate n` (6000) |

`check` ends with an error when the frame is not 262 (or 312) lines, when the ARM
runs out of its time, stops, or makes a misaligned access: use it in your own tests.

## The rest

| Command | Does |
|---|---|
| `a26 driver list`, `install f`, `info rom`, `swap rom --to open\|original [-o out]` | CDFJ [drivers](drivers.md) |
| `a26 kernel eject` (P) | copies the kernel into the project, to change it |
| `a26 docs [page\|video]` | opens the guide, a page (its name without `.html`) or the video |
| `a26 doctor` | says what is installed; `--install` gets what is missing with apt |
| `a26 version`, `a26 help` | |

## a26-player

```
a26-player [game.bin | project folder] [options]
```

| Option | Meaning |
|---|---|
| `--ntsc`, `--pal` | the TV standard; without it, from the project or from the picture |
| `--joystick`, `--paddles`, `--keypad` | the controllers; without it, from the project |
| `--no-avox` | nothing in the right port: no speech and no saved scores |
| `--fullscreen`, `--mute` | how it starts |
| `--frames n` | runs n frames as fast as it can, without a window, and leaves |
| `--screenshot f` | with `--frames`: the last picture, as PPM |

The keys are in [the built-in emulator](player.md).

## vcs-studio

```
vcs-studio [project folder] [options]
```

| Option | Meaning |
|---|---|
| `--select name` | opens on that asset, on `src/file.c` or on `settings`; without a project, on a page: `menu`, `classic`, `make`, `examples` or `open` |
| `--play game.bin` | plays a ROM |
| `--debug` | with the debug panel of the player open |
| `--screenshot f.bmp` | draws the window to a file and leaves |

## Environment

None of these is needed; they move things or change a tool.

| Variable | Meaning |
|---|---|
| `A26_SDK`, `A26_TEMPLATES`, `A26_DOCS` | folders of the SDK, the examples and the documentation, to work with a copy |
| `A26_DRIVERS` | one more folder to look for CDFJ drivers |
| `CC2600`, `CC2600_HEADERS` | the cc2600 to use, and its headers |
| `A26_VERBOSE=1` | shows every step of the build |
| `A26_ASM=dasm` | assembles with dasm instead of cc2600 |
| `XDG_DATA_HOME` | where installed drivers are kept, instead of `~/.local/share` |
| `VISUAL`, `EDITOR` | the editor that *Open in external editor* starts |

---
(c) 2026 JCV Games
