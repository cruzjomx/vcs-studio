# Tutorial 8: a Classic game, from 4K to 8K

A ship catches stars and lets the rocks go by. We write it in a 4K cartridge,
one step at a time, and make it grow to 8K when it asks for more. You need to
know what a variable and an `if` are.

The [guide of Classic](../classic.md) explains everything that appears here.

## 1. An empty game

In VCS Studio: **4K**, then **Empty**, the *ship* as hero and the *star* as
item, a name such as `stars`, and **Make the game and play**. From a
terminal:

```
a26 new stars --cart 4k
cd stars
a26 library add sprite ship --as hero --force
a26 library add sprite star --as item --force
```

Open `src/game.c`, delete everything and begin with this:

```c
#include "assets.h"

unsigned char x;

void on_init()
{
    set_background(COLOR(9, 1));
    x = 76;
}

void on_vblank()
{
    if (joy_left(0) && x > 0) x--;
    if (joy_right(0) && x < 152) x++;
    player_draw(0, SPR_HERO, x, 78);
}
```

*Run* (or `a26 play`). The ship moves. `x` is a number from 0 to 255, and the
checks stop it at the edges.

## 2. The star falls

Player 1 is the star. Add two variables, a function that puts it at the top,
and three lines at the end of `on_vblank()`:

```c
unsigned char star_x, star_y;

void new_star()
{
    star_x = rand_below(152);
    star_y = 0;
}
```

```c
    star_y++;
    if (star_y > 88) new_star();
    player_draw(1, SPR_ITEM, star_x, star_y);
```

Call `new_star();` in `on_init()` too. `new_star()` has to be above the
functions that call it.

## 3. Catch it

The console knows when the two players touch:

```c
    if (hit_players()) {
        score_add(0x10);
        sfx_play(SFX_COIN);
        new_star();
    }
```

There is no `SFX_COIN` yet: *New asset*, write `coin`, press *SFX* and take
*coin* from the library. Or `a26 library add sfx coin`.

`0x10` is ten points. Points are always written with `0x`.

## 4. Something to avoid

One of every four things is a rock. Get the drawing (`a26 library add sprite
rock`), and remember what is falling:

```c
unsigned char rock;

void new_star()
{
    star_x = rand_below(152);
    star_y = 0;
    rock = !(rand8() & 3);
}
```

`rand8() & 3` is a number from 0 to 3, so it is 0 one time in four. Now
touching it is good or bad:

```c
    if (hit_players()) {
        if (rock) lose_life();
        else {
            score_add(0x10);
            sfx_play(SFX_COIN);
        }
        new_star();
    }
```

## 5. A beginning and an end

A variable says what is going on: 0 is the title, 1 the game, 2 the end. The
titles are assets of the kind *Text*: `title`, with STARS, and `over`, with
OVER.

This is the whole game:

```c
#include "assets.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

unsigned char mode, x, star_x, star_y, rock, speed;

void new_star()
{
    star_x = rand_below(152);
    star_y = 0;
    rock = !(rand8() & 3);
}

void start()
{
    mode = PLAY;
    speed = 1;
    x = 76;
    text_hide();
    score_reset();
    set_lives(3);
    new_star();
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    if (lives == 0) mode = OVER;
}

void on_init()
{
    set_background(COLOR(9, 1));
    x = 76;
    mode = TITLE;
}

void on_vblank()
{
    player_draw(0, SPR_HERO, x, 78);
    if (mode != PLAY) {
        player_hide(1);
        if (mode == TITLE) text_show(TEXT_TITLE);
        else if (frame_count & 64) text_show(TEXT_OVER);     /* and the score, by turns */
        else text_hide();
        if (fire_pressed(0)) start();
        return;
    }

    if (joy_left(0) && x > 1) x = x - 2;
    if (joy_right(0) && x < 151) x = x + 2;

    star_y = star_y + speed;
    if (hit_players()) {
        if (rock) lose_life();
        else {
            score_add(0x10);
            sfx_play(SFX_COIN);
            if (score[1]) speed = 2;                         /* from 100 points on */
        }
        new_star();
    }
    if (star_y > 88) new_star();

    if (rock) player_draw(1, SPR_ROCK, star_x, star_y);
    else player_draw(1, SPR_ITEM, star_x, star_y);
}
```

It needs the sound `hit` as well (`a26 library add sfx hit`).

## 6. Check it

```
a26 check
```

262 lines in every frame, a quarter of the time and 6 bytes of variables. It
is a good cartridge: `build/stars.bin` plays on any Atari 2600.

## 7. It grows: 8K

Let the sky change with the score, with a table of colors, and give the game a
song. In *Project settings*, *Size: 8k*. In the code, a table and the function
that reads it go to bank 1:

```c
bank1 const unsigned char sky[8] = {
    COLOR(9, 1), COLOR(8, 1), COLOR(7, 1), COLOR(6, 1),
    COLOR(5, 1), COLOR(4, 1), COLOR(3, 1), COLOR(0, 0)
};

bank1 void new_sky()
{
    X = score[1] & 7;           /* the hundreds of the score */
    set_background(sky[X]);
}
```

Call `new_sky();` where a star gives points. A table is read from its own
bank, so both are in bank 1; and any function can call `new_sky()` from any
place.

For the song: `a26 library add song happy --as theme`, and
`music_play(SONG_THEME);` in `on_init()`.

## 8. And more memory: the Superchip

Twenty stars in the sky would need forty variables. With *Superchip* turned
on, they have a place:

```c
superchip unsigned char far_x[20], far_y[20];
```

The console cannot draw twenty more things, but a missile can be a different
star in each frame, which gives a sky that twinkles:

```c
unsigned char n;

    n++;
    if (n >= 20) n = 0;
    X = n;
    missile_draw(0, far_x[X], far_y[X], 1);
```

Give them values in `on_init()`, because the Superchip starts with garbage:

```c
    for (n = 0; n != 20; n++) {
        x = rand_below(160);
        X = n;
        far_x[X] = x;
        x = rand_below(88);
        X = n;
        far_y[X] = x;
    }
```

Why `X = n;` twice? `rand_below()` is a function, and functions do not respect
`X`. It is the mistake that everybody makes once.

And `n >= 20`, not `n == 20`, because the loop of `on_init()` leaves it at 20:
going past the end of a table is the other usual mistake. `a26 check` tells
when it happens in the Superchip, with *reads of a write address*.

---
(c) 2026 JCV Games
