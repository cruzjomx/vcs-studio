# The guide of Classic

VCS Studio Classic makes games for plain cartridges of 4K, 8K, 16K and 32K,
with or without Superchip: the ones that work in every console and every
emulator. The game is a C program that runs on the 6507, the processor of the
Atari 2600.

If you have not chosen yet, read [Which cartridge?](cartridges.md) first. For
the list of functions there is a [reference](classic-reference.md), and a
[tutorial](tutorials/08-classic.md) writes a game from nothing.

---

## 1. A game with clicks

1. Open VCS Studio and press **4K**.
2. Choose a kind of game. The picture on the right is not a drawing: it is the
   cartridge, already built and running.
3. Choose who is in it, the colors, the song, one of three arenas and how hard
   it is.
4. Give it a name and press **Make the game and play**.

![The Classic page](img/classic-page.png)

There are six complete games and an empty one:

![Catch, shooter, duel, climber, maze and bricks](img/classic-games.png)

| Game | From | What it shows to who reads its code |
|---|---|---|
| catch | 4K | the simplest loop: move, fall, touch |
| shooter | 4K | three enemies with one player object, shots, waves |
| duel | 4K | two joysticks, the ball, two scores, SELECT |
| climber | 8K | gravity, jumping, asking where the ground is |
| maze | 8K | several rooms, walls, two things that share a player |
| bricks | 8K and Superchip | a playfield that changes |

The keys are the arrows and the space bar; F1 is RESET and F2 SELECT.

From a terminal it is the same:

```
a26 make list
a26 make mygame --cart 8k --game climber --hero cat --arena 2 --difficulty hard
a26 new mygame --cart 4k                    # the empty one
```

## 2. What is inside

```
mygame/
  project.toml      the size, the Superchip, the TV
  src/game.c        the game
  src/options.h     its numbers: lives, speeds, colors
  assets/           drawings, playfields, sounds, songs and texts
  build/            what the build writes; build/mygame.bin is the cartridge
```

Start by changing `options.h`: more lives, a faster enemy. Then the drawings,
in the list on the left. Then `game.c`, which has about a hundred lines and a
comment where something is not obvious.

A game is two functions, or three:

```c
#include "assets.h"

void on_init()                  /* once, when the console is turned on */
{
    player_draw(0, SPR_HERO, 76, 40);
}

void on_vblank()                /* 60 times per second */
{
    if (joy_left(0)) obj_x[0]--;
    if (joy_right(0)) obj_x[0]++;
}
```

`#include "assets.h"` brings the functions of the SDK and the names of your
files: `assets/hero.json` is `SPR_HERO`.

## 3. The screen

```
 x 0        16                                              143       159
   +---------------------------------------------------------------+
   |                     score, or a text                          |
   +--------+-----------------------------------------+------------+  y 0
   | margin |  16 columns     |     the same 16,      |   margin   |
   |        |  of playfield   |     mirrored          |            |
   |        |                 |                       |            |
   +--------+-----------------------------------------+------------+  y 87
```

The arena is 160 units wide and 88 high. **One unit of `y` is two lines of
the TV**, so a drawing of 8 x 8 looks a little taller than wide.

What can be on it:

| Object | Its place | Size |
|---|---|---|
| player 0, player 1 | `obj_x[0]`, `obj_y[0]`, `obj_x[1]`, `obj_y[1]` | 8 wide, up to 64 high, a color per row |
| missile 0, missile 1 | `obj_x[2]`, `obj_x[3]`... | 1 to 8 wide, any height |
| ball | `obj_x[4]`, `obj_y[4]` | 1 to 8 wide, any height |
| playfield | `pf_load(PF_LEVEL)` | 32 x 22 blocks and the margins |
| background | `set_background(COLOR(9, 1))` | one color |

**Things stay where you put them.** Draw a player once and move it by
changing `obj_x` and `obj_y`. Outside of the screen (`y` = `HIDE`) nobody sees
it.

The positions are variables of one byte: under 0 comes 255. Check the edges
*before* moving:

```c
if (joy_left(0) && obj_x[0] > 0) obj_x[0]--;
```

### Players

```c
player_draw(0, SPR_HERO, x, y);          /* drawing, x, y */
player_draw(0, SPR_HERO + 1, x, y);      /* its second frame */
player_flip(0, 1);                       /* looks to the left */
player_size(1, SIZE_DOUBLE);             /* twice as wide */
player_size(1, SIZE_THREE);              /* three copies, 32 pixels apart */
player_hide(1);
```

An animation is a frame that changes with the clock. With two frames:

```c
player_draw(0, SPR_HERO + ((frame_count >> 3) & 1), x, y);
```

`frame_count` goes up by one in every frame. `>> 3` divides it by eight, so
the drawing changes eight times slower.

### Missiles and ball

```c
missile_draw(0, obj_x[0] + 4, obj_y[0], 4);     /* x, y, height */
missile_color(0, COLOR(1, 7));
missile_hide(0);
ball_draw(80, 40, 2);
pf_mode(PF_NORMAL, BALL_2);                     /* 2 pixels wide */
```

Missile 0 has the color of player 0 on the lines where the player is, and its
own color on the rest. The ball has the color of the playfield.

A missile gets the copies of its player: with `SIZE_THREE` there are three.

### More than two at once

The console has two players. When a game needs three things, two of them take
turns: one in even frames and the other in odd ones. They flicker a little,
like in many games of the time.

```c
if (frame_count & 1) player_draw(1, SPR_ENEMY, foe_x, foe_y);
else player_draw(1, SPR_COIN, coin_x, coin_y);
```

`climber` and `maze` do this. Copies are the other way, and do not flicker:
`shooter` has three enemies with one player.

## 4. Playfields

![The playfield editor](img/classic-playfield.png)

Paint half of the screen: the other half is its mirror. Each row has a color;
click it to change it. **Margins** says what the 16 pixels of each side do:
`extend` goes on with the first column, `wall` is a wall and `empty` is
nothing.

*Template* has mazes, rooms and platforms to start from, and *Import* reads a
PNG.

To know whether there is a wall at a point:

```c
if (pf_hit(x, y + 8)) { /* there is ground below someone 8 rows high */ }
```

It takes about 150 cycles, so ask what you need and not the whole screen. For
"am I inside of a wall?" the collisions of the next chapter are free.

### Changing it: Superchip

`pf_copy(PF_LEVEL)` copies a playfield to the Superchip and shows the copy.
Then the game can draw on it:

```c
pf_copy(PF_WALL);               /* at the start of the level */
if (pf_hit(x, y)) pf_reset(x, y);        /* a brick less */
pf_set(x, y);                            /* a block more */
```

Each change also happens in the mirror image. It uses 45 of the 128 bytes.

## 5. What touches what

The console compares everything while it draws it. These say what touched in
the last picture, dot by dot, and cost nothing:

```c
if (hit_players()) ...                   /* player 0 and player 1 */
if (hit_missile0_player1()) ...          /* the shot and the enemy */
if (hit_player0_pf()) ...                /* the hero and a wall */
if (hit_ball_pf()) ...
```

They answer *whether*, not *where*. With three copies of an enemy, the
position of the shot tells which one it was: look at `hit_wave()` in
`shooter`.

A usual way of making walls is to remember the last good place and go back to
it, as `maze` does:

```c
if (hit_player0_pf()) { x = safe_x; y = safe_y; }
else { safe_x = x; safe_y = y; /* and now move */ }
```

## 6. Score, texts and sound

The score has six digits. **Points are written with `0x`**, and you read them
as they are: `0x25` is 25.

```c
score_add(0x10);                /* 10 points */
score_add_hundreds(0x05);       /* 500 */
score_reset();
score_color = COLOR(1, 7);
set_lives(3);                   /* shows "3" and four digits of the score */
lives--;                        /* it is a variable */
set_two_scores();               /* one on each side: */
score_add_to(1, 0x01);          /* a point for player 1 */
```

A **text** takes the place of the score. *New asset*, *Text*: up to six
letters.

```c
text_show(TEXT_READY);
text_hide();                    /* the score again */
```

Sounds and songs have the same editors as in CDFJ projects, and the library
has some made:

```c
sfx_play(SFX_JUMP);
music_play(SONG_THEME);
music_stop();
```

An effect takes the second voice of the song while it lasts. The envelope of a
song is not used here: every note fades as it ends.

## 7. Memory: every byte counts

The console has 128 bytes. The SDK uses about 65, plus 9 with music, and the
stack needs some 14. That leaves **about 45 for your game**, and it is enough:
the games of chapter 1 use between 5 and 20.

- Use `unsigned char` for everything: a number from 0 to 255.
- A variable inside of a function also takes its byte, but functions that do
  not call each other share them.
- Tables that do not change are `const`: they stay in the ROM.
- Variables that are never used at the same time can be the same one.

`Check` tells how many are left.

### Superchip

With it, write `superchip` before a variable and it goes to the 128 bytes of
the cartridge:

```c
superchip unsigned char enemy_x[8], enemy_y[8];
superchip unsigned char map[32];
```

They work like the others, a little slower. Keep what changes all the time in
the memory of the console, and what is big in the Superchip. At power-up it
has garbage: give values to its variables in `on_init()`.

## 8. Banks: more than 4K

A cartridge of 8K has two banks, one of 16K has four, one of 32K has eight.
The SDK puts the **kernel, the drawings and the sounds in the last one**. The
game starts in bank 0. When it fills up, put something in another one:

```c
bank1 const unsigned char level_x[4] = { 10, 40, 80, 120 };

bank1 unsigned char start_x(unsigned char n)     /* reads its own bank */
{
    X = n;
    return level_x[X];
}

bank1 void new_level() { ... }

void on_vblank()                                 /* bank 0 */
{
    if (won) { new_level(); x = start_x(level); }
}
```

Three rules:

1. **Any function can call any other one.** The compiler switches banks. It
   costs about 40 cycles.
2. **A table can only be read from its own bank.** Put it with the function
   that uses it, or write a small function that returns its values, like
   `start_x()` above.
3. `on_init()`, `on_vblank()` and `on_overscan()` stay in bank 0.

| Size | For your game |
|---|---|
| 4K | everything is together, about 2 KB free |
| 8K | bank 0; bank 1 has the kernel and what is left of it |
| 16K | banks 0, 1 and 2; bank 3 has the kernel |
| 32K | banks 0 to 6; bank 7 has the kernel |

If the bank of the kernel fills up because of the drawings, there is no other
place for them: use fewer frames, or shorter songs.

## 9. Time: the frame

The kernel draws the picture and your code runs in the two gaps around it.
`Check` measures them:

```
VCS Studio check: maze (NTSC, 8K, 600 frames)
  scanlines      262..262 (want 262)  ok
  on_vblank      530 of 2410 cycles, 21%
  on_overscan    not used, 764 cycles free
  RAM            90 of 128 bytes in variables, 12 in the stack, 26 free
  ROM bank 0     3287 bytes free  (the game)
  ROM bank 1     1817 bytes free  (kernel, drawings, sounds)
```

- **scanlines** must always be 262 (312 in PAL). If not, some frame took too
  long, and a TV shows it as a jump.
- **on_vblank** is the longest one that it found. The bot of `check` plays at
  random: play the busiest part yourself too.
- Too long? Move something to `on_overscan()`, or do it every other frame:
  `if (frame_count & 1) move_enemies(); else look_around();`

With an AtariVox that is speaking, `on_overscan()` has 700 cycles less in
those frames.

## 10. The C of the 6507

`cc2600` compiles a small C, made for this processor. What is different:

| Instead of | Write |
|---|---|
| `a * b` | `mul8(a, b)`, or shifts: `a * 2`, `a * 4` and `a * 8` work |
| `a / 3`, `a % 3` | not there. `a / 2`, `a / 4`, `a & 3` work |
| `a *= 2` | `a = a * 2` |
| `a << b` | shifts by a number: `a << 2` |
| `t[i] + t[j]` | two lines: `v = t[i]; v = v + t[j];` |
| `rand()` | `rand8()`, or `rand_below(6)` for 0 to 5 |
| `enum { A, B }` | `#define A 0` and `#define B 1` |
| `uint8_t`, `bool` | `unsigned char` |
| `float`, `printf`, `malloc` | they do not exist |

A function has to be written above the ones that call it, or declared at the
top (`void lose_life();`).

**`X` and `Y`** are the two index registers of the processor, and look like
variables. Indexing with them is the fastest way of reading a table:

```c
X = room;
player_draw(1, SPR_GEM, gem_x[X], gem_y[X]);
```

They do not keep their value when a function of the SDK is called: use a
variable of yours to count in a loop that calls something.

`short` has 16 bits, useful for positions with a fraction:

```c
short y16, speed;                   /* 256 = one unit */
speed = speed + 20;                 /* gravity */
y16 = y16 + speed;
obj_y[0] = y16 >> 8;
```

## 11. AtariVox and SaveKey

They go in the right port. A **phrase** is an asset:

```c
avox_say(PHRASE_READY);
```

The **best score** is kept with three functions:

```c
void on_init()   { best_load(); ... }     /* takes 7 frames */
void game_over() { best_save(); ... }     /* only if it is better */
void title()     { best_show(); }         /* puts it where the score is */
```

The game maker writes them if you tick *Keep the best score*. Without a
SaveKey nothing happens and the best score is 0. Ask for a range of the EEPROM
for your game before publishing it, and write it in *Project settings*.

## 12. PAL

*Project settings*, *TV standard: PAL*. The frame has 312 lines and the game
goes at 50 frames per second instead of 60, with twice the time for
`on_vblank()`. The numbers of the colors are different: the game maker and
`a26 new --pal` convert them; in a game that you had, choose them again.

In the code, `#ifdef TV_PAL` and `#ifdef TV_NTSC` tell them apart. `CART_KB` is
the size of the cartridge.

## 13. When something goes wrong

| The build says | It means |
|---|---|
| `Unknown identifier f` | a name written wrong, or a function used above the place where it is written |
| `something is missing or not allowed here` | usually a `;` or a parenthesis, in that line or in the one before |
| `the 128 bytes of RAM are full` | chapter 7. The Superchip is a click away |
| `the game does not fit in 4k` | choose 8k in *Project settings* |
| `a bank is full` | chapter 8 |
| `it needs 16k` | the code names a bank that this size does not have |
| `needs the ARM of a CDFJ project` | scenes and logos are not for Classic: take that file out of `assets/` |

| What you see | Look at |
|---|---|
| The picture jumps or rolls | `Check`: a frame is too long |
| Something appears on the other side | the position went under 0; check before moving |
| A sprite flickers | the game draws two things with one player: it is normal |
| Strange values in a table | it is in another bank |
| A loop that never ends, or skips | it counts with `X` or `Y` and calls a function |
| A short black mark on the left, below the score | the console does it when it moves objects (HMOVE). It does not show on a black background |

## 14. Under the hood

`sdk/classic/classic_kernel.asm` draws the picture. It is one program of cycles
counted one by one: the longest line uses 75 of the 76 that there are. What it
does in each pair of lines:

| Line | Work |
|---|---|
| first | shows player 0; row of playfield (one of every four pairs); ball; prepares player 1 |
| second | shows player 1; the two missiles; prepares player 0 |

`a26 kernel eject` copies it to `kernel/`, where the project takes it from.
Change it and run `a26 check`: a line that is too long makes a frame of 263
lines.

What the build does:

1. The files of `assets/` become tables in `build/classic_data.asm`, and their
   names go to `build/assets.h`.
2. `build/main.c` puts together the SDK, your `src/*.c`, in alphabetical
   order, and the loop that calls them.
3. `cc2600` compiles it all to `build/<name>.bin`, with `.lst` and `.sym` to
   see what came out. Parts of the SDK that the game does not call stay out.

`a26 debug` stops anywhere, shows the memory with the names of the variables
and runs step by step.

---
(c) 2026 JCV Games
