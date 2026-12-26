# Architecture

There are two kinds of projects, and `type` in `project.toml` tells them apart.
The tools, the editors, the asset files and the emulator are the same; the SDK
and the build are not. The first part of this page is about CDFJ, and
[Classic](#classic) comes at the end.

```
            project.toml          assets/*.json            src/*.c
                 |                      |                      |
           a26 build: config      a26 assets                  |
                 v                      v                      |
        build/a26_config.h     build/assets.{c,h}             |
                 |                      |                      |
   sdk/6507/a26_kernel.c --cc2600--> build/cart.a              |
                 |               \-> build/cart_cdfj_layout.h  |
                 |                          |                  |
                 |        sdk/arm/*.c + assets.c + src/*.c --arm-none-eabi-gcc--> build/arm.bin
                 |                                                                   |
                 +------------------- cc2600 (INCBIN driver + arm.bin) <-------------+
                                              |
                                       build/<name>.bin (32 KB CDFJ)
```

**Two processors, one contract.** The 6507 runs the kernel generated from
`sdk/6507`; the ARM runs the runtime and the game. They meet in the 4 KB
display RAM. `sdk/shared/a26_comm.h` fixes the protocol (input block,
output block, band record, datastream numbers) and is read by both
compilers; cc2600's `_cdfj_layout.h` gives the ARM the address of every
buffer.

**The 6507 does only what the ARM cannot**: race the beam, position objects,
write TIA registers, and drive the joystick port for the AtariVox. Every
kernel line is a run of fast fetches; every decision has been made by the
ARM beforehand.

**The ARM does everything else**: game logic, band allocation, rasterizing
sprites and playfield into the line streams, sound sequencing, the AtariVox
queue and EEPROM jobs. It runs twice per frame (VBLANK, OVERSCAN) and must
finish within the timer of each phase.

**Tools share one emulator.** `emu/` (6507, TIA, RIOT, CDFJ datastreams,
Unicorn for the ARM, AtariVox model) is linked into `a26` (check, profile,
shot), into VCS Studio (player) and into the tests. Its scanline count is
matched against Stella.

**Studio is a front end.** VCS Studio edits the same JSON files and calls the
same `a26` commands; anything it does can be done from a terminal.

## Classic

```
   project.toml        assets/*.json                    src/*.c
        |                    |                              |
   a26 build ----------------+                              |
        v                    v                              v
 build/classic_config.h  build/classic_data.asm      build/main.c  (includes the game)
        |                    |                              |
        +--- sdk/classic/classic.h, classic_kernel.asm -----+
                             |
                          cc2600
                             v
          build/<name>.bin  (4, 8, 16 or 32 KB; .lst and .sym beside it)
```

**One processor.** The frame is a loop in `build/main.c`: `cl_sync` (VSYNC,
buttons), `on_vblank()`, `cl_draw` (picture, sound, the next score),
`on_overscan()`. The timers of both gaps are in `a26/classic.c`.

**The last bank is the kernel's**: `classic_kernel.asm`, the drawings and the
sounds. Naming that bank is also what gives the cartridge its size, because
cc2600 makes it as big as the highest bank in use.

**Drawings in several banks.** The marks `;@defs`, `;@art` and `;@main` cut the
kernel file in three: constants, the part that draws and needs the drawings
beside it, and the rest. When the last bank overflows, a26 writes
`build/classic_art_1.asm`, `_2`... for the banks before it: a copy of the `art`
part with other names for its labels, tables for all the drawings and the data of
its share of the playfields. `cl_draw_()`, `pf_hit()` and `pf_copy()` are then
written in `build/main.c`, and go to the bank that has the playfield of the
moment; `cl_after` (sound, score) runs in the last one.

**Only what is used.** a26 looks for the calls in `src/` and defines `CL_MUSIC`,
`CL_SFX`, `CL_TEXT`, `CL_PF_RAM`, `CL_AVOX`, `CL_SAVE`, `CL_PADDLES`, `CL_LANES`
and `CL_WIDE`; code, tables and variables of the rest are not assembled. The last
two choose one of the other two pictures of the kernel.

---
(c) 2026 JCV Games
