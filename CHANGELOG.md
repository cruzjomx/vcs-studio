# Changelog

## 3.1.0 - 2026-12-26

More on the screen in plain cartridges, and games that scroll sideways or have a ball in CDFJ.

Classic:

- **Seven lanes**: `lane_draw()` cuts the screen in seven and puts a different drawing, of up to three copies, in each part: up to 21 things without flicker, besides player 0, a missile and the ball. `lane_size_set()`, `lane_hide()`, `lane_at()`.
- **Playfields with two different halves**: 32 columns, drawn in the editor, imported from a PNG or made by the templates. `player_color()`.
- **Paddles**: `paddle()`, `paddle_fire()`, two in the left port; *Left port* in *Project settings*.
- **Drawings in several banks**: in 16K and 32K the build shares them among the banks when they do not fit in the last one. More than a hundred rooms in 32K, and nothing to change in the code.
- **Three games more made with clicks**: race (five lanes of traffic), dots (corridors, 42 dots and ghosts) and quest (nine rooms, gates, keys and a treasure, with a new map for each number). Duel and bricks with paddles.

CDFJ:

- **Levels that scroll sideways**, made of two to eight playfields: following the hero or by themselves, with pits, and a place to go on from after a fall. *Screens* in the scene editor. `pf_view40()`.
- **Games with a ball** in scenes: the behaviors `ball`, `follow_ball` (the computer) and `paddle_v`, bricks that break one by one, and the way to win `clear_bricks`.
- **Roads without an end**: `loop`. Shots to the right and to the left.
- **Five kinds of games more** in the maker: pong, bricks, race, run and flight. `--paddles`.
- Shots of a scene can be seen with 40 columns, where there are no missiles.
- What the scenes of a project do not use is left out of the cartridge: one or two KB more for the game.

Everything else:

- Three sprites more in the library: racer, sedan, taxi.
- Fixed: with three or more sprites at the same height in a CDFJ game, the same one could be left out for four seconds. Now they take turns, a frame each.
- Fixed: with 40 columns, the fifth column on the left showed the one of the right half.
- Fixed: mazes of the templates lost some walls in Classic, which has 22 rows.

## 3.0.0 - 2026-12-26

**VCS Studio Classic**: games for plain cartridges, without an ARM. VCS Studio starts with a menu that asks for the kind of cartridge.

- **4K, 8K (F8), 16K (F6) and 32K (F4)**, with 128 bytes of RAM or 256 with Superchip. The size is a setting of the project.
- **A kernel and a C library for the 6507** (sdk/classic): two players with a color per line, two missiles, ball, a playfield of 32 x 22 blocks with a color per row, score with lives or for two players, texts, effects, two-voice songs, collisions, AtariVox phrases and the best score in a SaveKey. What a game does not use takes no room.
- **Six games made with clicks** (catch, shooter, duel, climber, maze, bricks), with three arenas each, written in readable C; the preview is the cartridge, running. `a26 make --cart 4k`, `a26 new --cart 4k`.
- The editors, the library and the commands work with both kinds of projects. New: row colors and margins in playfields, the text asset.
- `a26 check` measures the time of the 6507, the RAM, the stack and the room in each bank.
- Messages of cc2600 give the file and the line, and VCS Studio jumps there; hints for the usual mistakes.
- **Guide of Classic**, a table to choose a cartridge, a tutorial from 4K to 8K, and a reference of every function.

Everything else:

- The emulator has the Superchip, and the reads that the 6507 does when an index crosses a page.
- New PAL projects get PAL colors.
- *Start menu* in the project panel; recent games whose folder is gone are not listed.
- A second joystick works in the built-in player although there is an AtariVox in the port.
- Two sprites more in the library: paddle, bat-wide.
- Fixed: the mouse wheel did not scroll the code past the cursor.
- Fixed: a plain cartridge loaded after a CDFJ one did not run in the built-in player.

## 2.3.1 - 2026-12-25

- **Runtime reference** (docs/reference.md): every call, type and constant, made from the header; the tests check that it is up to date.
- **Commands and options** (docs/commands.md): every option of `a26`, `a26-player` and `vcs-studio`, and the environment variables.
- Tutorial 7: a boss with three phases, scenes and C together. The scene guide lists every field of the file with its default.
- `vcs-studio --help`.

Fixes:

- Scenes with the 40-column playfield did not fit in 192 lines.
- `EV_TICK` was sent once more in the frame in which a life was lost or the scene changed.
- The programs of the package are stripped and do not carry the paths of the computer that built them.

## 2.3.0 - 2026-12-25

Games for two, long levels, best scores, and a book and a video that start from zero.

- **Two players** in scenes: `coop` (one or two together, chosen on the title screen) and `versus` (each with a score). `scene_players()`, `scene_score_of()`.
- **Levels that scroll**: a playfield taller than the screen, with a camera that climbs, goes down or follows the hero; `reach_end` as a way to win. Enemies wait for the screen, sprites are cut at the edges, walls push. The scene editor walks along the level.
- **Best scores** in scenes: five, with initials, on the title screen; kept in an AtariVox or SaveKey. `scene_best()`.
- **Game maker**: three kinds more (river, climb, duel), and boxes for two players and best scores (`--two-players`, `--save-scores`).
- **The complete guide** (docs/guide.md): 18 chapters, from what the console is to a game in C. All the documentation is installed as web pages: *Guide* in VCS Studio, `a26 docs`.
- **Video tutorial** with subtitles, inside the package: *Video* in VCS Studio, `a26 docs video`.
- A game that opens in VCS Studio shows its first level, or its code; the code editor lines up a closing brace.
- `number48_draw()`, a number in the 48-pixel line.
- `a26 profile --from n`; `a26 check` reports a game whose ARM code stops.

Fixes:

- Shots in scenes had the color of the background when it was black, so they could not be seen.
- A missile below a row of copied sprites was drawn three times.
- Guards of a maze could start on top of an item.
- PF0 disappeared below a line of text.
- Some numbers of visible lines gave a frame with one line more or less; the timers are now chosen with a margin for all of them.
- The ARM code is compiled with `-fno-ipa-ra`: with it GCC 13 could use a register that the return of a Thumb function had changed.
- PAL projects with scenes use 214 visible lines.

## 2.2.0 - 2026-12-25

- **Built-in emulator in its own window**: `a26 play`, `a26-player` and *Play in a window* in VCS Studio. Sound, keyboard, two game controllers, mouse paddles, keypad, full screen, pause, fast, pictures; it starts a new build by itself and keeps the AtariVox/SaveKey memory next to the ROM.
- `a26 run` uses it when Stella is not installed.
- The player inside VCS Studio runs at the speed of the console on monitors that are not 60 Hz, and at 50 Hz for PAL projects.

## 2.1.0 - 2026-12-25

From nothing to a `.bin` with the mouse, and one program less to install.

- **Game maker**: first page of VCS Studio and `a26 make`. Choose the kind of game (maze, invaders, platform, catch, hunt, survive, crossing), hero, enemy, item, colors, song, levels and difficulty, with a live preview of every level; it writes the project, builds the cartridge and plays it. No C file.
- **No external assembler**: cc2600 0.5 writes the cartridge itself; dasm is not needed. The ROMs are the same byte by byte. The `.deb` includes cc2600. `A26_ASM=dasm` keeps the old path. Assembler errors name the function.
- **Games without code**: a project with scenes and no `src/*.c` builds and plays. *Add C code* in VCS Studio writes a starting point.
- **Rules** in scenes: "when this, do that", 9 conditions and 17 actions, edited in the scene editor.
- **New behaviors**: `platform` (run and jump on ledges) and `march` (formation). Enemies that take several hits. `patrol_h` turns at the end of a ledge.
- **Library**: 41 sprites, 12 sounds and 4 songs, in VCS Studio and `a26 library`.
- **Save the .bin** in VCS Studio and `a26 export`.
- **Undo and redo** in the asset editors.
- Winning the last scene shows YOU WIN with the score; before, it went straight to the title.
- Rows of equal actors are drawn as copies of one sprite: less flicker.
- Faster runtime: the shooter example went from 77% to 55% of the ARM budget. Actors live in display data, which frees 400 bytes of ARM RAM.
- Asymmetric playfield with one paddle. The breakout example asked for a paddle and the kernel turned it off: it plays with the paddle now.
- Fixes: windows closed with their x open again; the player window opens in front; falling actors that respawn go to the top; projects with scenes fit in PAL.

## 2.0.0 - 2026-12-25

Made for people who know a little C and want a game on the screen fast.

- **Scenes (RAD)**: a scene asset describes a screen (playfield, colors, actors, rules, music, sounds) and the runtime's scene engine plays it: title, play, losing a life, next scene, game over, score line and lives. Eleven behaviors (player, paddle, patrol, bounce, chase, random, fall...), five roles (hero, enemy, item, goal, decor), shots, time limits, win rules, `on_scene_event()` for your own rules, actor API. Names are checked at build time with the list of valid ones.
- **Scene editor** in VCS Studio: the screen as the console shows it, drag and drop actors, every property and rule on one panel, *Play from this scene* (`a26 build --scene`).
- **Start screen** in VCS Studio: new game from an example (name, folder, PAL/NTSC) or open a recent one. **Project settings** window for every option of `project.toml`.
- **Playfield templates**: border, arena, rooms, maze (generated, seed), platforms, bricks, court, road, cave, city, hud; 16 or 40 columns. `a26 playfield list|preview|new`, and a *Template* picker in the playfield editor.
- **CDFJ driver selection**: the original driver or Open CDFJ (`[cartridge] driver = "open"`), `a26 driver list|install|info|swap`, `a26_driver_version()`, `a26_extra_ram()` for the 524 bytes Open CDFJ leaves free. Open CDFJ is installed by the user, not shipped.
- **New examples**: `rad` (maze game with no game logic in C), `pong` (two paddles), `breakout` (40-column playfield, paddle or joystick), `racer` (scrolling road, engine sound).
- **Runtime**: `pf_hit()`, `pf_hit_box()`; `pf_rows40()` and `pf_load40()` about ten times faster.
- **Plain-language help**: `a26 build` warns when the game uses `float` or divides by a variable; `a26 check` gives the frame of the ARM peak, the typical load and what to do about frames over budget.
- `a26 new` takes a path (the game is named after the folder).
- Docs: quick start, scene guide, playfield templates, cookbook, drivers.

## 1.3.0 - 2026-12-18

- Kernel options in `project.toml`: `line_colors` (COLUBK/COLUPF per line: `line_bg()`, `line_pf_color()`, `line_colors_fill()`), `playfield = "asymmetric"` (40 columns: `pf_rows40()`, `pf_load40()`, 40-column `pf_set/pf_get`), `[input] controllers = "paddles"|"keypad"` (`paddle()`, `paddle_fire()`, `keypad()`, `keypad_pressed()`, `keypad_get()`). `a26 build` turns off what does not fit in the line and says so.
- LOGO segment: logo assets (48 pixels, a color per line), `logo_draw()`, `a26 import logo`, logo editor in VCS Studio.
- Wide playfield assets (`"width": 40`), `a26 import playfield --wide`, 40-column mode in the playfield editor.
- Kernel: one band routine for every option; records read on a fresh line; the overscan timer expires mid-line. 262/312 lines in Stella and in the emulator for every combination tested.
- Missile and ball draws that do not get a band rotate with the sprites' priority instead of always losing the lowest draws.
- `max_sprites` up to 48.
- MIDI import follows tempo changes.
- PAL palette in the emulator, `a26 shot` (312 lines) and VCS Studio.
- Debugger: ARM breakpoints (`ab`), watches on console RAM and display data (`w`, `wd`, `wl`, `wx`), paddle and keypad input (`pad`, `key`).
- Emulator: paddles (VBLANK dump and charge time) and the keyboard controller; Studio player controls for both; `a26 run` selects the controller in Stella.
- Fixes: the ARM build now depends on `a26_config.h` (options changed without a layout change kept old code); the paddle pointer read.
- Tests: kernel option projects (line colors, logo, paddles; asymmetric playfield, keypad), logo and wide imports.

## 1.2.0 - 2026-12-17

- `a26 debug`: breakpoints on labels, instruction and frame stepping, registers with beam position, disassembly with symbol names, console RAM with variable names, display data by name, EEPROM, ARM statistics, input, screenshots; scriptable from stdin.
- Player debug panel in VCS Studio: pause, frame and instruction step, registers, disassembly, RAM.
- Built-in code editor in VCS Studio: syntax colors, completion of the runtime API and asset ids, prototypes in the status line, build errors on their lines, undo, clipboard.
- `a26 import sprite|playfield file.png` and `a26 import song file.mid`; Import buttons in the sprite, playfield and song editors.
- Songs with patterns, order and transposition; pattern editing and transpose buttons in the song editor.
- `make appimage` (needs linuxdeploy and appimagetool); Studio and a26 find bundled tools next to their binary.
- Tests: imports, pattern songs and a scripted debugger session.

## 1.1.0 - 2026-12-17

- Digital speech without an AtariVox: phrases take a `"wav"`, compiled to 4-bit CDFJ samples; `speak()` chooses the AtariVox or the sample; `voice_play()`, `voice_busy()`, `voice_stop()`; `a26 voice` preview; *Play sample* in the phrase editor.
- Kernel: band loop in assembly with Space Hive's BAND3 (move a missile or the ball per band) and TEXT (48-pixel line) segments; AMPLITUDE copied to AUDV0 on every body line and in the timer waits.
- `missile_draw()` accepts up to 8 draws per frame at different x; `text48_draw()`.
- Emulator: CDFJ sample mode and the driver's audio entry points.
- Shooter template: 48-pixel score, three bombs, spoken phrases with digital fallback.
- Tests: digital speech and display (text lines, moved missile and ball).
- Playfield grid and band scratch moved to display data (more ARM stack).

## 1.0.0 - 2026-12-17

First release.

- `a26` tool: new, build, run, check, profile, shot, flash, watch, assets, kernel eject, doctor.
- CDFJ band kernel in C (cc2600) with cycle-counted positioning and body loop; NTSC and PAL.
- ARM runtime: sprites with band packing and fair flicker, playfield, 3x5 text, input, state machine, TIA effects and two-voice music, AtariVox speech, AtariVox/SaveKey EEPROM, fixed point, word-wide memory helpers.
- VCS Studio editor: sprites, playfields, sound effects, songs, AtariVox phrases, build log, built-in player.
- Emulator: 6507/TIA/RIOT/CDFJ with Unicorn for the ARM, AtariVox model, misaligned access checks, scanline count matched to Stella.
- Templates: blank, collect, shooter, platformer.
- Documentation: manual, asset formats, architecture, Space Hive case study, hardware notes, six tutorials.

---
(c) 2026 JCV Games
