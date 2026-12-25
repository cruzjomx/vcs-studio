# Architecture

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

---
(c) 2026 JCV Games
