# Classic: all the functions

Everything a game for a 4K, 8K, 16K or 32K cartridge can call, as declared in
`sdk/classic/classic.h`, which `#include "assets.h"` brings in. The
[guide of Classic](classic.md) explains how they work together.

`x` goes from 0 to 159 and `y` from 0, at the top, to 87. `p` is a player, 0 or
1, and `m` a missile, 0 or 1. Names of assets come from their files: the
sprite `hero` is `SPR_HERO`, and the same goes for `PF_`, `SFX_`, `SONG_`,
`TEXT_` and `PHRASE_`. `SPR_HERO_FRAMES` and `SPR_HERO_HEIGHT` say how many
frames it has and how many rows.

What a game does not call takes no room in the cartridge.

The page is made from the header by `make reference`.

## The game

| You write | It runs |
|---|---|
| `void on_init()` | once, when the console is turned on |
| `void on_vblank()` | in every frame: the game |
| `void on_overscan()` | in every frame, after the picture; optional |

## Players, missiles and ball

Coordinates: x 0..159, y 0..87. Player 0 and missile 0 share the color, and so do player 1 and missile 1, and the ball and the playfield.

| Call | |
|---|---|
| `player_draw(p, id, x, y)` | Shows drawing `id` on player p (0 or 1): SPR_HERO, or SPR_HERO + 1 for its second frame. It stays there until the next call. |
| `player_hide(p)` | Takes player p out of the screen. |
| `player_flip(p, on)` | Looks to the left (1) or as it was drawn (0). |
| `player_size(p, s)` | Copies and width of player p: a SIZE_ value. SIZE_DOUBLE and SIZE_QUAD widen it. Missile p gets the same copies; its width is part of the value: SIZE_ONE + MISSILE_4. |
| `SIZE_ONE` | one |
| `SIZE_TWO_CLOSE` | two copies, 16 pixels apart |
| `SIZE_TWO` | two copies, 32 pixels apart |
| `SIZE_THREE_CLOSE` | three copies, 16 pixels apart |
| `SIZE_TWO_WIDE` | two copies, 64 pixels apart |
| `SIZE_DOUBLE` | one, twice as wide |
| `SIZE_THREE` | three copies, 32 pixels apart |
| `SIZE_QUAD` | one, four times as wide |
| `MISSILE_1` | missile of 1 pixel |
| `MISSILE_2` | missile of 2 pixels |
| `MISSILE_4` | missile of 4 pixels |
| `MISSILE_8` | missile of 8 pixels |
| `missile_draw(m, x, y, h)` | Shows missile m (0 or 1), h units high. |
| `missile_hide(m)` | Takes missile m out of the screen. |
| `missile_color(m, c)` | Color of missile m on the lines without its player. |
| `player_color(p, c)` | Color of player p, when there is a playfield of 32 columns: with one, the players and their missiles have one color each, instead of one per row. |
| `ball_draw(x, y, h)` | Shows the ball, h units high. pf_mode() sets its width. |
| `ball_hide()` | Takes the ball out of the screen. |

## Lanes

Seven things more at once: the screen is cut in seven lanes, from 0 at the top to 6, and each one has a drawing of its own, of up to 10 rows and three copies. Naming lane_draw() in the game chooses this picture: player 0, missile 0 and the ball go anywhere, and the lanes take the place of player 1 and missile 1.

| Call | |
|---|---|
| `lane_draw(n, id, x)` | Shows drawing `id` in lane n (0 to 6) at x. |
| `lane_size_set(n, s)` | Copies and width in lane n: a SIZE_ value. Adding LANE_LEFT it looks to the left. |
| `lane_hide(n)` | Leaves lane n empty. |
| `LANES` | how many there are |
| `LANE_HEIGHT` | units of y from a lane to the next one |
| `LANE_LEFT` | for lane_size_set(): looks to the left |
| `lane_bottom(n)` | y of the last row of the drawing in lane n. |
| `lane_at(y)` | The lane at height y, 7 in the ground below them. |

## Collisions

The console compares the objects pixel by pixel while it draws them: these say what touched in the last picture. Not zero = yes.

| Call | |
|---|---|
| `hit_players()` | player 0 and player 1 |
| `hit_missiles()` | missile 0 and missile 1 |
| `hit_player0_pf()` | player 0 and the playfield |
| `hit_player1_pf()` | player 1 and the playfield |
| `hit_player0_ball()` | player 0 and the ball |
| `hit_player1_ball()` | player 1 and the ball |
| `hit_missile0_player1()` | missile 0, the shot of player 0, and player 1 |
| `hit_missile1_player0()` | missile 1, the shot of player 1, and player 0 |
| `hit_missile0_pf()` | missile 0 and the playfield |
| `hit_missile1_pf()` | missile 1 and the playfield |
| `hit_ball_pf()` | the ball and the playfield |

## Joysticks, buttons and console switches

Not zero = yes. p is 0 for the left port, 1 for the right one.

| Call | |
|---|---|
| `joy_right(p)` | The joystick of player p is held to the right. |
| `joy_left(p)` | To the left. |
| `joy_down(p)` | Down. |
| `joy_up(p)` | Up. |
| `fire(p)` | The button is down. |
| `fire_pressed(p)` | The button was pressed in this frame. |
| `paddle(p)` | Where paddle p (0 or 1, both in the left port) points: 0 at the left end to 174 at the right end. Naming it in the game makes the picture read the paddles; paddle(1) reads both. Their buttons are also fire(0) and fire(1). |
| `paddle_fire(p)` | The button of paddle p is down. |
| `switch_reset()` | GAME RESET is pressed. |
| `switch_select()` | GAME SELECT is pressed. |
| `switch_bw()` | The TV TYPE switch is in B/W. |
| `difficulty(p)` | The difficulty switch of player p is in A. |

## Colors and playfield

| Call | |
|---|---|
| `COLOR(hue, lum)` | A color: hue 0 to 15 and brightness 0 to 7. The numbers of the hues are not the same in NTSC and PAL. |
| `set_background(c)` | The color behind everything. |
| `pf_load(id)` | Shows a playfield: PF_LEVEL. Its colors and its margins come with it. |
| `pf_mode(mode, ball)` | PF_NORMAL, or PF_PRIORITY to pass behind it, and the width of the ball: pf_mode(PF_NORMAL, BALL_4). |
| `BALL_1` | ball of 1 pixel |
| `BALL_2` | ball of 2 pixels |
| `BALL_4` | ball of 4 pixels |
| `BALL_8` | ball of 8 pixels |
| `PF_NORMAL` | the players pass in front |
| `PF_PRIORITY` | the playfield covers them |
| `pf_hit(x, y)` | Not zero if there is playfield under the point x, y. |
| `pf_copy(id)` | Copies a playfield to the Superchip and shows the copy: pf_set() and pf_reset() can change it. |
| `pf_copy(id)` |  |
| `pf_set(x, y)` | Draws the block at the point x, y (and its mirror image). |
| `pf_reset(x, y)` | Removes the block at the point x, y (and its mirror image). |

## Score

| Call | |
|---|---|
| `score_add(points)` | Points, written with 0x: score_add(0x25) adds 25. |
| `score_add_hundreds(points)` | Hundreds, written with 0x: score_add_hundreds(0x05) adds 500. |
| `score_reset()` | All zeros. |
| `set_lives(n)` | 0 to 9: shows the lives and four digits of the score. NONE: six digits. |
| `set_two_scores()` | One score per player, of two digits, on the left and on the right. |
| `score_add_to(p, points)` | Points for player p in that case: score_add_to(1, 0x01). |
| `text_show(id)` | Shows a text of six letters in the place of the score: TEXT_READY. |
| `text_hide()` | Shows the score again. |

## Sound

| Call | |
|---|---|
| `sfx_play_on(voice, id)` | The same on voice 0 or 1. With music, voice 0 is its melody. |
| `sfx_play(id)` | Plays an effect: SFX_JUMP. The music goes on with one voice meanwhile. |
| `sfx_busy()` | An effect of sfx_play() is sounding. |
| `music_play(id)` | Plays a song: SONG_THEME. It starts again at the end if its loop is on. |
| `music_stop()` | Silence. |

## AtariVox and SaveKey, on the right port

| Call | |
|---|---|
| `avox_say(id)` | Speaks a phrase: PHRASE_READY. It goes on by itself, a byte per frame. |
| `avox_busy()` | It is still speaking. |
| `best_load()` | Reads the best score into best[], in 7 frames; zero without a SaveKey. Call it in on_init(). |
| `best_save()` | Keeps the score if it is better than best[], also in the SaveKey. Call it once, when the game ends. |
| `best_show()` | Puts the best score where the score is, for the title screen. |

## Numbers

| Call | |
|---|---|
| `rand8()` | A random number from 1 to 255. rand8() & 63 is a number from 0 to 63. |
| `rand_below(n)` | A random number from 0 to n - 1: rand_below(6) is a dice. |
| `mul8(a, b)` | a times b, up to 255: the 6507 cannot multiply, this adds and shifts. |

---
(c) 2026 JCV Games
