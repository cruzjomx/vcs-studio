# Fitting the ARM budget

Every frame the ARM runs twice: in VBLANK (your `on_vblank()`, the sound,
the display build) and in OVERSCAN (`on_overscan()`). Each run must finish
before the 6507's timer for that phase expires. In Stella it always does;
on a Harmony it may not, and then the picture rolls or jumps.

## Measure

```
a26 check
  ARM VBLANK     12030 instructions, 57% of the Harmony budget
a26 profile
     4138   48.4%  build_display
     1726   20.2%  mem_set32
      975   11.4%  alloc_bands
      727    8.5%  on_vblank
```

The budget is about 500 instructions per TIM64T unit of the phase (22 000
for an NTSC VBLANK). It comes from Space Hive: 30 000 instructions in a
56-unit VBLANK, 10 % under what was proven on a Harmony Encore. Stay under
80 % to leave room for the worst frames the bot did not reach.

`a26 profile --html profile.html` writes the same table as a bar chart.

## What costs

| Work | Approximate cost |
|---|---|
| display build, base | 25 instructions per kernel line (about 4 800) |
| each band | about 100 |
| each sprite | 60 + 12 per line |
| `text_print`, per character | about 150 per scale step |
| `pf_clear()` | about 400 |
| software division (`/`, `%` on variables) | 100 to 400 each |

## What to do

1. **Do not redraw what did not change.** Text goes into the playfield and
   stays there; redraw the score when the score changes (see
   `draw_hud()` in the shooter template).
2. **No division in the frame.** `(rand8() * n) >> 8` for a random number
   below n; `v * 4370 >> 16` for `v / 15`; `fx_div8()` for fixed point;
   tables for anything else. The runtime has none.
3. **Words, not bytes.** `mem_set32()` and `mem_copy32()` move four bytes per
   instruction pair.
4. **Move work to OVERSCAN.** Enemy logic that does not need to finish before drawing
   (pathfinding, spawning) can run in `on_overscan()`; it has its own budget,
   minus the 8.6 lines the AtariVox may take.
5. **Spread work over frames.** Update half of the enemies on even frames and
   the other half on odd ones.
6. **Keep tables in ROM.** `const` arrays stay in flash and cost no RAM; copy
   only what you read on every line into display RAM.

After each change, run `a26 check` again. A game is ready for hardware when
every frame is 262 (or 312) lines and both phases stay inside the budget.

---
(c) 2026 JCV Games
