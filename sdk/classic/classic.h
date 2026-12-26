/**
 * @file classic.h
 * @brief VCS Studio Classic: games for plain cartridges, without an ARM.
 *
 * For 4K, 8K, 16K and 32K cartridges, with or without Superchip. The C code
 * runs on the 6507 of the console and is compiled by cc2600, so variables are
 * `unsigned char` (0 to 255) and there are about 50 bytes for all of them.
 *
 * A game is three functions:
 *
 *     void on_init()     { ... }    once, when the console is turned on
 *     void on_vblank()   { ... }    60 times per second: the game
 *     void on_overscan() { ... }    60 times per second: optional, light work
 *
 * The screen has two players (8 pixels wide, a color per line), two missiles,
 * a ball, a playfield of 32 x 22 blocks (the right half mirrors the left one)
 * and a score. x goes from 0 to 159 and y from 0 (top) to 87: one unit of y is
 * two lines of the TV. Something at y = HIDE is not on the screen.
 *
 * X and Y, the two registers that cc2600 offers as very fast variables, do not
 * keep their value across the functions of this file: use a variable of your
 * own for a loop that calls them.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef CLASSIC_H
#define CLASSIC_H
#include "vcs.h"
#include "classic_config.h"

/* ---- variables of the SDK, 71 bytes with music. Read them, write the ones
 *      described below; cl_ names are internal. */
#ifdef CL_WIDE
unsigned char cl_t[30];
#else
unsigned char cl_t[27];
#endif
unsigned char obj_x[5], obj_y[5], obj_h[3];     /* P0 P1 M0 M1 ball */
unsigned char obj_size[2], obj_flip[2], sprite_id[2], obj_color[2];
unsigned char pf_id;
unsigned char score[3], score_color, lives;
unsigned char frame_count, cl_fire, cl_new, cl_rand;
unsigned char cl_sp[4];
#ifdef CL_MUSIC
unsigned char song_id, cl_mt[2], cl_mn[2], cl_mp[4];
#endif
#ifdef CL_PF_RAM
#ifdef CL_WIDE
superchip unsigned char pf_ram[89];           /* one unused byte, then the 88 of a wide playfield */
#else
superchip unsigned char pf_ram[45];           /* one unused byte, then the 44 of a playfield */
#endif
#endif
#ifdef CL_LANES
unsigned char lane_x[7], lane_id[7], lane_size[7];
#endif
#ifdef CL_PADDLES
unsigned char pad_y[CL_PADDLES], paddle_pos[CL_PADDLES];
#endif
#ifdef CL_TEXT
unsigned char text_id;
#endif
#ifdef CL_AVOX
unsigned char cl_say[2];
#endif
#ifdef CL_SAVE
unsigned char best[3], cl_ee;
#endif

#define HIDE 120                                /**< y of an object that is not shown */
#define NONE 255

void on_init();
void on_vblank();
void on_overscan();

/* ======================================================================== */
/** @name Players, missiles and ball
 *  Coordinates: x 0..159, y 0..87. Player 0 and missile 0 share the color,
 *  and so do player 1 and missile 1, and the ball and the playfield. */

/** Shows drawing `id` on player p (0 or 1): SPR_HERO, or SPR_HERO + 1 for its
 *  second frame. It stays there until the next call. */
#define player_draw(p, id, x, y) do { sprite_id[p] = id; obj_x[p] = x; obj_y[p] = y; } while (0)
/** Takes player p out of the screen. */
#define player_hide(p) obj_y[p] = HIDE
/** Looks to the left (1) or as it was drawn (0). */
#define player_flip(p, on) obj_flip[p] = (on) ? 8 : 0
/** Copies and width of player p: a SIZE_ value. SIZE_DOUBLE and SIZE_QUAD
 *  widen it. Missile p gets the same copies; its width is part of the value:
 *  SIZE_ONE + MISSILE_4. */
#define player_size(p, s) obj_size[p] = s
#define SIZE_ONE        0  /**< one */
#define SIZE_TWO_CLOSE  1  /**< two copies, 16 pixels apart */
#define SIZE_TWO        2  /**< two copies, 32 pixels apart */
#define SIZE_THREE_CLOSE 3  /**< three copies, 16 pixels apart */
#define SIZE_TWO_WIDE   4  /**< two copies, 64 pixels apart */
#define SIZE_DOUBLE     5  /**< one, twice as wide */
#define SIZE_THREE      6  /**< three copies, 32 pixels apart */
#define SIZE_QUAD       7  /**< one, four times as wide */
#define MISSILE_1       0  /**< missile of 1 pixel */
#define MISSILE_2       0x10  /**< missile of 2 pixels */
#define MISSILE_4       0x20  /**< missile of 4 pixels */
#define MISSILE_8       0x30  /**< missile of 8 pixels */

/** Shows missile m (0 or 1), h units high. */
#define missile_draw(m, x, y, h) do { obj_x[2 + m] = x; obj_y[2 + m] = y; obj_h[m] = h - 1; } while (0)
#define missile_hide(m) obj_y[2 + m] = HIDE  /**< Takes missile m out of the screen. */
/** Color of missile m on the lines without its player. */
#define missile_color(m, c) obj_color[m] = c
/** Color of player p, when there is a playfield of 32 columns: with one, the
 *  players and their missiles have one color each, instead of one per row. */
#define player_color(p, c) obj_color[p] = c
/** Shows the ball, h units high. pf_mode() sets its width. */
#define ball_draw(x, y, h) do { obj_x[4] = x; obj_y[4] = y; obj_h[2] = h - 1; } while (0)
#define ball_hide() obj_y[4] = HIDE  /**< Takes the ball out of the screen. */

/* ======================================================================== */
/** @name Lanes
 *  Seven things more at once: the screen is cut in seven lanes, from 0 at the
 *  top to 6, and each one has a drawing of its own, of up to 10 rows and three
 *  copies. Naming lane_draw() in the game chooses this picture: player 0,
 *  missile 0 and the ball go anywhere, and the lanes take the place of player 1
 *  and missile 1. */
#ifdef CL_LANES
/** Shows drawing `id` in lane n (0 to 6) at x. */
#define lane_draw(n, id, x) do { lane_id[n] = id; lane_x[n] = x; } while (0)
/** Copies and width in lane n: a SIZE_ value. Adding LANE_LEFT it looks to the
 *  left. */
#define lane_size_set(n, s) lane_size[n] = s
/** Leaves lane n empty. */
#define lane_hide(n) lane_id[n] = SPR_NOTHING
#endif
#define LANES       7  /**< how many there are */
#define LANE_HEIGHT 12  /**< units of y from a lane to the next one */
#define LANE_LEFT   8  /**< for lane_size_set(): looks to the left */
/** y of the last row of the drawing in lane n. */
#define lane_bottom(n) ((n) * 12 + 11)
/** The lane at height y, 7 in the ground below them. */
unsigned char lane_at(unsigned char y)
{
    unsigned char n;
    n = 0;
    while (y >= 12) { y = y - 12; n++; }
    return n;
}

/* ======================================================================== */
/** @name Collisions
 *  The console compares the objects pixel by pixel while it draws them: these
 *  say what touched in the last picture. Not zero = yes. */
/* They cost nothing: each one reads a register of the TIA. */
#define hit_players()       (*CXPPMM & 0x80)  /**< player 0 and player 1 */
#define hit_missiles()      (*CXPPMM & 0x40)  /**< missile 0 and missile 1 */
#define hit_player0_pf()    (*CXP0FB & 0x80)  /**< player 0 and the playfield */
#define hit_player1_pf()    (*CXP1FB & 0x80)  /**< player 1 and the playfield */
#define hit_player0_ball()  (*CXP0FB & 0x40)  /**< player 0 and the ball */
#define hit_player1_ball()  (*CXP1FB & 0x40)  /**< player 1 and the ball */
#define hit_missile0_player1() (*CXM0P & 0x80)  /**< missile 0, the shot of player 0, and player 1 */
#define hit_missile1_player0() (*CXM1P & 0x80)  /**< missile 1, the shot of player 1, and player 0 */
#define hit_missile0_pf()   (*CXM0FB & 0x80)  /**< missile 0 and the playfield */
#define hit_missile1_pf()   (*CXM1FB & 0x80)  /**< missile 1 and the playfield */
#define hit_ball_pf()       (*CXBLPF & 0x80)  /**< the ball and the playfield */

/* ======================================================================== */
/** @name Joysticks, buttons and console switches
 *  Not zero = yes. p is 0 for the left port, 1 for the right one. */
#define joy_right(p) (!(*SWCHA & (0x80 >> (p * 4))))  /**< The joystick of player p is held to the right. */
#define joy_left(p)  (!(*SWCHA & (0x40 >> (p * 4))))  /**< To the left. */
#define joy_down(p)  (!(*SWCHA & (0x20 >> (p * 4))))  /**< Down. */
#define joy_up(p)    (!(*SWCHA & (0x10 >> (p * 4))))  /**< Up. */
/** The button is down. */
#define fire(p)         (cl_fire & (0x40 << p))
/** The button was pressed in this frame. */
#define fire_pressed(p) (cl_new & (0x40 << p))
#ifdef CL_PADDLES
/** Where paddle p (0 or 1, both in the left port) points: 0 at the left end
 *  to 174 at the right end. Naming it in the game makes the picture read the
 *  paddles; paddle(1) reads both. Their buttons are also fire(0) and fire(1). */
#define paddle(p) paddle_pos[p]
/** The button of paddle p is down. */
#define paddle_fire(p) (!(*SWCHA & (0x80 >> p)))
#endif
#define switch_reset()  (!(*SWCHB & 1))  /**< GAME RESET is pressed. */
#define switch_select() (!(*SWCHB & 2))  /**< GAME SELECT is pressed. */
#define switch_bw()     (!(*SWCHB & 8))  /**< The TV TYPE switch is in B/W. */
#define difficulty(p)   (*SWCHB & (0x40 << p))  /**< The difficulty switch of player p is in A. */

/* ======================================================================== */
/** @name Colors and playfield */
#define COLOR(hue, lum) (((hue) << 4) | ((lum) << 1))  /**< A color: hue 0 to 15 and brightness 0 to 7. The numbers of the hues are not the same in NTSC and PAL. */
#define set_background(c) *COLUBK = c  /**< The color behind everything. */
/** Shows a playfield: PF_LEVEL. Its colors and its margins come with it. */
#define pf_load(id) pf_id = id
/** PF_NORMAL, or PF_PRIORITY to pass behind it, and the width of the ball:
 *  pf_mode(PF_NORMAL, BALL_4). */
#define pf_mode(mode, ball) *CTRLPF = 1 + mode + ball
#define BALL_1      0  /**< ball of 1 pixel */
#define BALL_2      0x10  /**< ball of 2 pixels */
#define BALL_4      0x20  /**< ball of 4 pixels */
#define BALL_8      0x30  /**< ball of 8 pixels */
#define PF_NORMAL   0  /**< the players pass in front */
#define PF_PRIORITY 4  /**< the playfield covers them */
#ifdef CL_ART
unsigned char pf_hit_(unsigned char x, unsigned char y);
#else
CL_BANK unsigned char pf_hit_(unsigned char x, unsigned char y)
{
    Y = y;
    load(x);
    asm("jsr cl_pfhit");
}
#endif
/** Not zero if there is playfield under the point x, y. */
#define pf_hit(x, y) pf_hit_(x, y)

#ifdef CL_PF_RAM
/** Copies a playfield to the Superchip and shows the copy: pf_set() and
 *  pf_reset() can change it. */
#ifdef CL_ART
void pf_copy(unsigned char id);
#else
CL_BANK void pf_copy(unsigned char id) { load(id); asm("jsr cl_pfcopy"); }
#endif
CL_BANK void pf_plot_(unsigned char x, unsigned char y, unsigned char on)
{
    cl_t[16] = on;
    Y = y;
    load(x);
    asm("jsr cl_pfplot");
}
/** Draws the block at the point x, y (and its mirror image). */
#define pf_set(x, y)   pf_plot_(x, y, 1)
#define pf_reset(x, y) pf_plot_(x, y, 0)  /**< Removes the block at the point x, y (and its mirror image). */
#endif

/* ======================================================================== */
/** @name Score */
/** Points, written with 0x: score_add(0x25) adds 25. */
void score_add(unsigned char points)
{
    load(points);
    asm("sed");
    asm("clc");
    asm("adc score+2");
    asm("sta score+2");
    asm("lda #0");
    asm("adc score+1");
    asm("sta score+1");
    asm("lda #0");
    asm("adc score");
    asm("sta score");
    asm("cld");
}
/** Hundreds, written with 0x: score_add_hundreds(0x05) adds 500. */
void score_add_hundreds(unsigned char points)
{
    load(points);
    asm("sed");
    asm("clc");
    asm("adc score+1");
    asm("sta score+1");
    asm("lda #0");
    asm("adc score");
    asm("sta score");
    asm("cld");
}
#define score_reset() do { score[0] = 0; score[1] = 0; score[2] = 0; } while (0)  /**< All zeros. */
/** 0 to 9: shows the lives and four digits of the score. NONE: six digits. */
#define set_lives(n) lives = n
/** One score per player, of two digits, on the left and on the right. */
#define set_two_scores() lives = 254
/** Points for player p in that case: score_add_to(1, 0x01). */
void score_add_to(unsigned char p, unsigned char points)
{
    p = p + p;
    X = p;
    asm("sed");
    asm("clc");
    score[X] = score[X] + points;
    asm("cld");
}
#ifdef CL_TEXT
/** Shows a text of six letters in the place of the score: TEXT_READY. */
#define text_show(id) text_id = id
/** Shows the score again. */
#define text_hide() text_id = 255
#endif

/* ======================================================================== */
/** @name Sound */
#ifdef CL_SFX
/** The same on voice 0 or 1. With music, voice 0 is its melody. */
CL_BANK void sfx_play_on(unsigned char voice, unsigned char id) { X = voice; load(id); asm("jsr cl_effect"); }
/** Plays an effect: SFX_JUMP. The music goes on with one voice meanwhile. */
#define sfx_play(id) sfx_play_on(1, id)
#endif
#define sfx_busy() (cl_sp[3])  /**< An effect of sfx_play() is sounding. */
#ifdef CL_MUSIC
CL_BANK void music_play_(unsigned char id) { load(id); asm("jsr cl_music"); }
/** Plays a song: SONG_THEME. It starts again at the end if its loop is on. */
#define music_play(id) music_play_(id)
#define music_stop() song_id = 255  /**< Silence. */
#endif

/* ======================================================================== */
/** @name AtariVox and SaveKey, on the right port */
#ifdef CL_AVOX
CL_BANK void avox_say_(unsigned char id) { load(id); asm("jsr cl_phrase"); }
/** Speaks a phrase: PHRASE_READY. It goes on by itself, a byte per frame. */
#define avox_say(id) avox_say_(id)
#define avox_busy() (cl_say[1])  /**< It is still speaking. */
#endif
#ifdef CL_SAVE
/** Reads the best score into best[], in 7 frames; zero without a SaveKey.
 *  Call it in on_init(). */
#define best_load() cl_ee = 9
/** Keeps the score if it is better than best[], also in the SaveKey. Call it
 *  once, when the game ends. */
void best_save()
{
    asm("lda best+2");
    asm("cmp score+2");
    asm("lda best+1");
    asm("sbc score+1");
    asm("lda best");
    asm("sbc score");
    asm("bcs .+18");
    asm("lda score");
    asm("sta best");
    asm("lda score+1");
    asm("sta best+1");
    asm("lda score+2");
    asm("sta best+2");
    asm("lda #1");
    asm("sta cl_ee");
}
/** Puts the best score where the score is, for the title screen. */
#define best_show() do { score[0] = best[0]; score[1] = best[1]; score[2] = best[2]; } while (0)
#endif

/* ======================================================================== */
/** @name Numbers */
unsigned char rand8_()
{
    asm("lda cl_rand");
    asm("lsr");
    asm("bcc .+4");
    asm("eor #$B4");
    asm("bne .+4");
    asm("lda #$A5");
    asm("sta cl_rand");
}
/** A random number from 1 to 255. rand8() & 63 is a number from 0 to 63. */
#define rand8() rand8_()
/** A random number from 0 to n - 1: rand_below(6) is a dice. */
unsigned char rand_below(unsigned char n)
{
    rand8_();
    asm("sta cl_t+13");
    asm("lda #0");
    asm("ldx #8");
    asm("lsr cl_t+13");
    asm("bcc .+5");
    asm("clc");
    asm("adc rand_below_n");
    asm("ror");
    asm("dex");
    asm("bne .-9");
}
/** a times b, up to 255: the 6507 cannot multiply, this adds and shifts. */
unsigned char mul8(unsigned char a, unsigned char b)
{
    unsigned char r;
    r = 0;
    while (b) {
        if (b & 1) r = r + a;
        a = a << 1;
        b = b >> 1;
    }
    return r;
}

/* ---- the picture (called from the main loop that a26 writes) */
CL_BANK void cl_sync_() { asm("jsr cl_sync"); }
#ifndef CL_ART
CL_BANK void cl_draw_() { asm("jsr cl_draw"); }
#endif

#endif
