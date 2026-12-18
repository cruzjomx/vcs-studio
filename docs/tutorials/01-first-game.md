# Your first game in 15 minutes

We will make a ship that dodges falling rocks, with a sound and a score.

## 1. Create the project (1 minute)

```
a26 new dodge
cd dodge
a26 run
```

The blank template opens in Stella (or the built-in player with
`a26 run --emu`): a ship you can move and fire. Close it.

## 2. Draw a rock (3 minutes)

Open `vcs-studio .`, type `rock` in *New asset* and press *Sprite*. Paint an
8 x 8 rock, click the color swatches to give the rows gray tones (hue 0)
and press *Save*. Or write `assets/rock.json` by hand:

```json
{
  "type": "sprite", "name": "rock",
  "frames": [["..XXX...", ".XXXXX..", "XXXX.XX.", "XXXXXXX.",
              "XX.XXXX.", ".XXXXX..", "..XXX...", "........"]],
  "colors": ["0x0C", "0x0A", "0x0A", "0x08", "0x08", "0x06", "0x06", "0x04"]
}
```

## 3. A sound (2 minutes)

`assets/crash.json`:

```json
{ "type": "sfx", "name": "crash",
  "frames": [[8, 4, 15], [8, 6, 13], [8, 8, 11], [8, 10, 9], [8, 12, 6], [8, 14, 3]] }
```

In Studio, select it and press *Play* to hear it.

## 4. The game (7 minutes)

Replace `src/game.c`:

```c
#include "assets.h"

#define ROCKS 4

static int x = 76, score;
static int rx[ROCKS], ry[ROCKS];

static void drop(int i)
{
    rx[i] = 16 + ((rand8() * 128) >> 8);   /* 16..143 without division */
    ry[i] = -(int)(rand8() & 63);
}

void on_init(void)
{
    set_background(COLOR(0, 0));
    set_pf_color(COLOR(2, 6));
    for (int i = 0; i < ROCKS; i++) drop(i);
}

void on_vblank(void)
{
    if (joy_left(0) && x > 8) x -= 2;
    if (joy_right(0) && x < 150) x += 2;

    for (int i = 0; i < ROCKS; i++) {
        ry[i] += 2 + (score >> 4);          /* faster as you score */
        if (ry[i] > 190) { drop(i); score++; }
        if (collide(x, 170, 8, 8, rx[i], ry[i], 7, 7)) {
            sfx_play(SFX_CRASH);
            score = 0;
            drop(i);
        }
        if (ry[i] >= 0) sprite_draw(SPR_ROCK, rx[i], ry[i], 0);
    }
    sprite_draw(SPR_SHIP, x, 170, 0);

    pf_rows(4, 10, 0);
    score_print(0, 4, score, 3, 2);
}
```

`a26 run`. Four rocks and a ship: when rocks share a band of lines with
another rock, the runtime packs them into P0 and P1; if three meet, they
take turns (you will see a light flicker only there).

## 5. Check it like real hardware would (2 minutes)

```
a26 check
```

Look at two lines: `scanlines 262..262` and `ARM VBLANK ... % of the Harmony
budget`. Both must stay green before you call it done. The score redraw is
the most expensive part here; `a26 profile` shows it under `a26_pf_apply`.
Redraw it only when the score changes, like the shooter template does, and
run `a26 check` again.

## Next

- [Sound and music](03-sound-and-music.md)
- [Fitting the ARM budget](06-arm-budget.md)

---
(c) 2026 JCV Games
