# Design decisions

One line per decision, with the reason.

- The 6507 kernel is written in C for cc2600, with cycle-counted helpers in an included `.asm` (band header and body loop, AtariVox): cc2600 cannot guarantee exact cycle placement of a 13-iteration positioning loop followed by `WSYNC`.
- One kernel segment type (band) instead of Space Hive's list of segment types: covers sprites, playfield and missiles for most games; `a26 kernel eject` is the path to more.
- Three header lines per band (setup, P0, P1): the stream reads and NUSIZ/REFP writes do not fit after a body line, and moving RESP later than cycle 71 would push the next `WSYNC` past the line end.
- HMOVE on every body line: hides the HMOVE comb on drawn lines; header lines keep it to leave the full coarse range for positioning.
- Positions are computed on the ARM (coarse count and HM) with `n = (x - base + 6) * 4370 >> 16`: no division on either CPU.
- Sprites over the per-band limit take turns (fair flicker), as in Space Hive v5.4.
- Playfield columns are PF1/PF2 of the left half (16 columns); PF0 is per frame. PF0 per line does not fit before its display time in the body line.
- Text uses a 3x5 font in the playfield: no extra kernel segment, at the cost of the right half repeating or mirroring the left.
- Music on the TIA oscillators, effects on channel 1, registers written once per frame: Space Hive v5.2 found the CDFJ digital music hums while the ARM runs.
- Speech goes to the AtariVox when present; otherwise CDFJ 4-bit samples, as in Space Hive v5 (`speak()` picks).
- AMPLITUDE is copied to AUDV0 on every body line and in the timer waits; between phrases it carries the music volume from a constant block, so one kernel path serves speech and music.
- The CDFJ driver's audio entry points (setNote, resetWave, getWavePtr) are served by the emulator itself, as Stella does.
- Text bands (48 pixels) and missile lines reuse Space Hive's TEXT and BAND3 timings; the setup line of a band reads the whole record and must fit in one line, hence the band loop in assembly and one blank line before the first band.
- A missile/ball draw at a new x moves its object in a band header, one object per band; draws that cannot be placed are skipped for the frame.
- The playfield grid and the band layout scratch live in display data to keep ARM RAM for the stack.
- One SpeakJet byte per frame in OVERSCAN: 8.6 scanlines, well above the speaking rate.
- EEPROM transfers run in a blank frame (up to 16 bytes): an I2C transfer does not fit in OVERSCAN next to the ARM call; a timed blank frame keeps the frame length exact.
- The EEPROM wait in PAL needs two TIM64T timers (more than 255 units).
- Frame timers are derived from a fixed overhead of 188 cycles, matched against Stella's scanline counter for NTSC and PAL; the emulator's line count was corrected to agree with Stella.
- The ARM budget is 500 instructions per TIM64T unit, from Space Hive's 30 000 in 56 units (10 % under the Harmony measurement), rounded down.
- `mem_set32`/`mem_copy32` handle unaligned edges: cc2600 lays out display variables byte-aligned and the ARM7TDMI silently corrupts misaligned word stores (Stella stops on them).
- The emulator reports misaligned ARM accesses and `a26 check` fails on them.
- The `.bss.*` sections are listed in the linker script so `-fdata-sections` variables are cleared by the booter.
- Asset files are JSON with one sprite row per string, so diffs stay readable.
- The editor uses microui on SDL2 with SDL_ttf: pure C, small, no toolkit to install beyond SDL.
- The built-in player and the tools share one emulator (`emu/`), so what `a26 check` measures is what the player shows.
- `a26 debug` is a line-oriented debugger reading stdin: scriptable, works over SSH, and shares the emulator with the Studio player's debug panel.
- The code editor is built into Studio (microui widget) with completion from `sdk/arm/a26.h` and `build/assets.h`; an external editor stays one click away.
- PNG decoding uses stb_image (public domain/MIT), MIDI parsing is a small in-house reader: no new runtime dependencies.
- Songs with patterns are expanded by the asset compiler; the runtime plays flat sequences as before.
- Studio finds `a26` and `cc2600` next to its own binary first (AppImage, custom prefixes).
- The camera of a scrolling level redraws the arena from the map instead of moving the playfield in place: the cost is the same in every frame that moves, and any position can be reached at once. Actors live in map lines, so a level is edited and tested in one set of coordinates.
- Frame timers are chosen by their distance to a line edge: a sum with the right length can still end a few cycles from an edge, where one branch more in a game adds a line.
- Games made only of scenes reserve 30 text lines instead of 48 (the engine draws three large words at most): that is what lets 40 columns and scrolling fit in 192 lines.
- Below a row of copies the runtime starts an empty band when a missile flies there: the copies of NUSIZ also copy the missile.
- The SDK is GPL-3.0-or-later, the license of cc2600 and of the Space Hive emulator core it builds on.

- Band records are read at the start of a fresh line (the body loop ends with WSYNC). Reading them in the tail of the last body line made the line count depend on the body length, which the options now vary from 46 to 71 cycles.
- The overscan timer starts 26 cycles after the last band and is one unit shorter, so it expires mid-line: Stella and the built-in emulator differ by a few cycles on timer expiry, and a timer that expires near the line edge gave 263 lines in one and 262 in the other. EEPROM frames call the same delay.
- Kernel options are resolved by `a26 build` against the 76-cycle line (asymmetric playfield first, then line colors, then paddles) instead of letting a project produce a kernel that overruns.
- Paddles are sampled with one `STA DSWRITE` per body line and decoded on the ARM through the band list, rather than counted on the 6507: the kernel stays branch-free.
- The keypad is scanned in OVERSCAN (8 lines), the logo reuses the text band with the color write in the cycles the text spends in NOPs.
- The DSPTR bytes are fetched before the first write: DSPTR moves the pointer that DSCOMM reads from.

- Scenes are data (assets compiled to const tables) run by a runtime engine, not generated C: a beginner edits a scene in the editor or in JSON, an experienced programmer reads one engine and overrides it in `on_scene_event()`. Generated code would have to be regenerated on every change and is harder to mix with your own.
- The engine resolves touches by role (hero against the others, shots against enemies) instead of every pair: ten actors cost a few hundred instructions, not thousands.
- Wall tests check only the edge an actor moves into (3 points), not the whole box.
- Open CDFJ is selected per project and installed per user (`a26 driver install`), never committed: its terms do not allow redistribution. The ROM identifies its driver through the block at 0x740, so `a26_extra_ram()` returns NULL in a ROM swapped back to the original driver.
- Playfield templates are generated in the tool (a26 and Studio share one file) rather than shipped as JSON: the random ones take a seed and every template comes out 16 or 40 columns wide.
- The lint after the build reads the symbols the linker pulled from libgcc (float emulation, division): it is exact, costs nothing and points at the two slowest things a C programmer does without knowing.
- The assembler lives in cc2600, not in the SDK: whoever uses the compiler alone loses the dependency too. It keeps dasm's syntax and was accepted when every example, template and language test gave the same bytes and symbols as dasm; `cc2600/tests/compare_dasm.py` repeats the comparison.
- The ARM compiler stays external: the build is still "layout, ARM code, cartridge", because the ARM code needs the display data layout and the cartridge needs the ARM code.
- The game maker writes an ordinary project (assets only) instead of patching a prebuilt ROM: whatever it makes can be opened and changed, and later get C code.
- The preview of the game maker is the project itself, written to a temporary folder and drawn by the scene editor, so it cannot differ from the game.
- Rules are a const table run by the scene engine. They cover what beginners ask for; anything else belongs in `on_scene_event()`, which runs first and can veto them.
- After loading a scene the engine does not draw until the next frame: loading and drawing together were the only frames over the ARM budget.
- `a26-player` is a separate program over the same emulator core, without the editor: it starts at once, can stay open next to any text editor, and a crash of a game under test does not take the editor with it. It paces itself with the clock and nudges the period to keep the sound queue between 30 and 90 ms; vsync would tie the speed to the monitor.

- Classic is a separate SDK, not a small CDFJ: 128 bytes of RAM and 76 cycles per line leave no room for an abstraction over both. What they share is what the user sees: function names, asset files, editors, commands.
- The Classic kernel draws in pairs of lines and is unrolled by the four pairs of a playfield row. The worst line takes 75 cycles with every page crossing counted, so data can move freely; the tests move it on purpose.
- In a Classic cartridge with Superchip the drawings start above $1160: an indexed read that crosses a page first reads the page below, and on this cartridge that destroys a byte of its RAM. Stella showed it; the built-in emulator now does the same and `a26 check` reports it.
- An object that is not being drawn takes the color of its missile instead of reading its color table: the read would fall outside of the table, and could switch banks.
- The Classic game maker writes C, because there is no engine in 4K; the preview is the cartridge itself, built and played for two seconds.
- Colors of new PAL projects are converted once, when the project is made: after that the files say what the TV will show.
- Classic has three pictures and not one that can do everything: 32 columns, a new player 1 in each lane, or two players with a color per row each take the whole line. The build chooses by what the game names, so nobody has to know that there are three.
- In the lanes HMOVE is written in every line. It costs 8 black pixels on the left and gives a clean place to enter and leave the screen.
- Drawings in several banks: the kernel has to be in the bank of what it draws, so each of those banks gets a copy of it, with other names for its labels. The build makes the first try with one bank and shares the playfields only when they do not fit; the estimate of the room can fall short, and then it tries again with less in each bank.
- The maps of quest are made by the game maker and not by the game: they are tables that can be edited, and the tests can solve them. The gates are only at the sides of a room because one ball closes them.
- A level that scrolls sideways is a list of ordinary playfields. The editor, the templates and the import work as they were, and 64 bits are enough for a row.
- The camera moves sideways four pixels at a time with everything on it. Moving the sprites one by one over a playfield that jumps four looks worse than all of them jumping together.
- `solid()` reads the map and not the display data in levels that scroll sideways: it knows what is outside of the screen, and takes half the time.
- In the 40-column kernel PF1 is written before COLUP0. It has to be there before pixel 16; writing it on cycle 28 left the fifth column with the value of the right half.
- The parts of the scene engine that a project does not use are left out at compile time (`A26_VSCROLL`, `A26_SIDE`, `A26_BALL`): each one takes 1 to 2 KB of the 32.
- Which sprite sits out when a band has more than two: the one that has been on the screen for longer. A priority that rotated with the frame number kept the order between neighbors for 256 frames, and the first of three was not seen until it wrapped.

---
(c) 2026 JCV Games
