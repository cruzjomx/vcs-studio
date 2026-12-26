# Playfield templates

The playfield is the Atari's background graphics: big blocks for walls,
floors, mazes and courts. The SDK comes with ready-made ones you can use
as they are or as a start for your own.

![Playfield templates](img/playfield-templates.png)

| Template | What it is |
|---|---|
| `empty` | nothing: draw your own |
| `border` | a frame around the screen |
| `arena` | frame with four pillars for cover |
| `rooms` | four rooms joined by doors |
| `maze` | random maze; corridors fit 8x8 sprites (change it with the seed) |
| `platforms` | ledges with gaps for a platform game |
| `bricks` | rows of bricks for a breakout game |
| `court` | top and bottom walls, dashed center line (pong) |
| `road` | road edges and lane marks for vertical scrolling |
| `cave` | rough ceiling and floor (seed) |
| `city` | skyline along the bottom (seed) |
| `hud` | a bar for score and lives at the top |

## In VCS Studio

Open a playfield, choose a *Template*, set the *Seed* for the random ones
and press **Apply**. Then edit the cells by hand: click to paint, click
again to erase. *40 columns* switches between the two playfield kinds.

## From the command line

```
a26 playfield list
a26 playfield preview maze maze.png --seed 7      # look before you use it
a26 playfield new level --from rooms               # writes assets/level.json
```

In a project with `playfield = "asymmetric"` the templates come out 40
columns wide. In Classic they have 22 rows, and `--wide` makes them 32 columns wide.

## Using a playfield

In a scene, choose it in *Playfield* and set *Playfield y* (the first
line). In code:

```c
pf_load(pf_level, PF_LEVEL_ROWS, PF_LEVEL_HEIGHT, 16);     /* 16 columns */
pf_load40(pf_level, PF_LEVEL_ROWS, PF_LEVEL_HEIGHT, 16);   /* 40 columns */
if (pf_hit_box(x, y, 8, 8)) { /* the sprite touches a wall */ }
```

## 16 or 40 columns

The **symmetric** playfield (default) has 16 columns of 4 pixels for the
left half of the screen; the right half repeats or mirrors it
(*Mirrored right half* / `pf_mode(PF_REFLECT, 0)`). The outer 16 pixels
on each side are PF0, set for the whole screen with `pf0_set()`. Mazes,
courts and arenas look natural mirrored.

The **asymmetric** playfield (`playfield = "asymmetric"` in the project
settings) has 40 independent columns, so the two halves can differ
(breakout bricks, maps). It needs the cycles of the missiles, so a game
with it uses sprites for bullets and balls. Its columns 0 and 1 are under
the black bar that the hardware draws at the left edge when objects move,
so the templates start at column 1 or 2. On the lines where a sprite begins
the left half shows the pattern of the right one for three lines; it is only
seen where the halves differ.

Rows are scanlines. The templates use rows of 4 or 8 lines so a row of
the editor matches a sprite's size; corridors in `maze` are 12 pixels
wide and 12 lines tall.

---
(c) 2026 JCV Games
