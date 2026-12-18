# Hardware notes

What differs between emulators and the cartridges people own, and what
`a26 check` does about it.

## Harmony and Harmony Encore

- **ARM time is real.** The 6507 waits while the ARM runs. If VBLANK or
  OVERSCAN work does not finish before its timer runs out, the frame gets
  longer and the TV rolls. Stella does not limit ARM time.
  *`a26 check`* compares the worst ARM call with about 500 instructions per
  TIM64T unit (from the Space Hive measurements on an Encore).
- **No divide instruction.** `/` and `%` on variables call a library
  routine of hundreds of cycles. Use shifts, multiply-shift
  (`v * 4370 >> 16 == v / 15`), tables, or `fx_div8()`.
- **Misaligned word accesses** write or read the wrong bytes without any
  error. *`a26 check`* reports the first one with the function name.
- **RAM is 8 KB**: 2 KB for the driver, 4 KB of display data, 2 KB for ARM
  variables and stack. *`a26 check`* prints the variables' share.
- **Flash is slower than RAM.** Tables read every line are best copied to
  display RAM once.

## PlusCart and UnoCart

Both run CDFJ with their own ARM, generally faster than a Harmony. Test on a
Harmony if you can: it is the slowest target and the one the budget is based
on.

## Stella

- Use Stella 6.x or later; `a26 run` starts it with `-rc AtariVox` for
  projects that use the AtariVox (it emulates the EEPROM; speech needs the
  real device).
- Developer settings (`-dev.settings 1 -dev.stats 1`) show the scanline count
  on screen. `a26 check` was matched against that counter.
- Stella treats misaligned ARM accesses as fatal errors, which is helpful.

## TV standards

| | NTSC | PAL |
|---|---|---|
| Lines | 262 | 312 |
| Frame rate | 60 Hz | 50 Hz |
| Typical kernel lines | 192 | 228 |
| Palette | 16 hues x 8 lumas | different hues for the same values |

`a26 new --pal` sets 228 lines; the asset compiler builds the music tuning
for the selected standard. Colors are not converted: pick PAL colors for a
PAL release.

## AtariVox and SaveKey

- Right joystick port. A game that also reads the right joystick for a
  second player cannot use both at once.
- The EEPROM is shared by every game: reserve a range for yours (AtariAge
  keeps the list) and set `save_base`.
- A 24LC256 write takes up to 5 ms; the runtime waits a frame between
  transfers and never crosses a 64-byte page in one write.
- The SpeakJet buffer can fill: the runtime only sends while READY is high.

---
(c) 2026 JCV Games
