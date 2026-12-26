# Pending work

- Open CDFJ has been run on a Harmony with D.J. Pac only; builds of the SDK with it have been checked in the built-in emulator and Stella (which run neither driver) and need a console test.
- Game maker games have been checked in the emulator (every kind, easiest and hardest level) and ten of the fifteen in Stella, not on a console, and their difficulty has not been tuned by players.
- Scenes: enemies do not shoot each other; chase follows one axis at a time (no path finding); sideways the playfield, and everything with it, moves four pixels at a time; a second joystick and a SaveKey need the same port.

- Classic: the cartridges have been checked in the built-in emulator and in Stella, not on a console. Lanes, playfields of 32 columns and paddles exclude each other in part, because of the 76 cycles of a line. Sounds stay in the last bank. The mark of HMOVE shows on one line below the score when the background is not black.
- The video tutorial shows how a Classic game is made with clicks, not how one is programmed: that is tutorial 8. It was recorded with version 3.0: the pages of the game makers have more kinds of games now, and the rest is in the same place.

- AppImage: `make appimage` (packaging/make-appimage.sh) needs `linuxdeploy` and `appimagetool`. Nobody has built one yet; the `.deb` is the tested package.
- Hardware run on a Harmony Encore with an AtariVox, paddles and a keyboard controller: the timings are matched against Stella and the built-in emulator, and the ARM budget against Space Hive's measurements, but this SDK has not been on a real console yet. The digital voice has been checked as data (samples, rates, AMPLITUDE) and not by ear on a console.
- Left-edge marks on band header lines: header lines have no HMOVE, so their left 8 pixels are not blanked. Blanking them needs an HMOVE at cycle 0-3 of each header line, and the HM registers may only be written 24 or more cycles after it; the P0/P1 lines would then have to start their coarse loop later, which loses the rightmost 30-45 pixels of positioning range. Games that care keep the background black or PF0 clear there.
- With 40 columns, band header lines show the left half with the pattern of the right one (there is no time to write six registers there): short marks where the two halves differ. Mirrored maps, or sprites kept away from the walls, do not show them.
- Digital speech is silent during the ARM calls and on band header lines (the 6507 does not copy AMPLITUDE there).
- Bands taller than 255 lines.
- Paddle resolution is one step per body line: header lines are not sampled, so a paddle reads in steps where bands start.
- The asymmetric playfield, line colors and the second paddle exclude each other in part (cycle budget, see the manual, section 6).

---
(c) 2026 JCV Games
