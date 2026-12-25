# The built-in emulator

`a26-player` plays a cartridge in a window, at the speed of the console and
with sound. It needs nothing else installed.

![The player](img/player.png)

```
a26 play                       # build the project and play it
a26 play game.bin              # play any ROM
a26-player                     # inside a project: play the last build
```

In VCS Studio, **Play in a window** does the same. You can also drop a
`.bin` or a project folder on the window.

**Leave it open while you work.** When the ROM changes (Build in VCS
Studio, `a26 build`, `a26 watch`) the player starts the new one by itself.

## Keys

| Key | Does |
|---|---|
| Arrows, Space | joystick and fire |
| W A S D, left Shift | second joystick |
| F1, F2 | RESET, SELECT |
| F3 | color / black and white |
| F7, F8 | left and right difficulty |
| P | pause |
| Tab (hold) | fast |
| F5 | turn the console off and on |
| F11 | full screen (Esc leaves it) |
| F12 | saves a picture next to the ROM |
| M, +, - | sound off, volume |
| H | shows and hides the keys |
| Esc | quit |

Projects with **paddles**: the mouse or the arrows turn the first one, Space
or a click is its button; A, D and Ctrl are the second. With the **keypad**:
the number keys, Z for \* and X for #. **Game controllers** work when
plugged in: stick or cross, A or B to fire, Start for RESET, Back for SELECT.

## What it knows by itself

- The TV standard and the controllers come from the `project.toml` of the
  ROM. For a ROM without a project the picture tells NTSC from PAL, and
  `--paddles` or `--keypad` choose the controllers.
- The memory of the AtariVox or SaveKey (high scores) is kept in
  `<rom>.eep`, next to the ROM, once a game writes to it. Delete the file to
  start clean.

`a26-player --help` lists the options. `--frames 300 --screenshot f.ppm`
runs without a window, for scripts.

## What it is not

It is made for the games of this SDK: CDFJ cartridges, and plain ROMs of 2
to 32 KB. It does not run DPC, DPC+, 3E or other cartridge types, and it
does not speak the AtariVox phrases. Use Stella (`a26 run`) for a second
opinion, and a console for the last word.

---
(c) 2026 JCV Games
