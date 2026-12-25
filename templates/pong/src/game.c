/*
 * game.c - pong template: two players with paddle controllers. First to 9
 * wins; RESET starts a new match.
 *
 * What it shows: paddle(n) and paddle_fire(n), the ball object
 * (missile_draw(2, ...)), a court made with the "court" playfield template
 * drawn in code, bounce angles from where the ball hits the bat, and a
 * 48-pixel score line.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

#define TOP      20                 /* inside of the walls */
#define BOTTOM   180
#define BAT_H    16
#define LEFT_X   16
#define RIGHT_X  142
#define WIN      9

static int bx, by, dx, dy, serve_timer, score[2], winner = -1;
static int bat_y[2];

static void court(void)
{
    pf_clear();
    pf_rows(TOP - 6, 6, 0xFFFF);                 /* top and bottom walls */
    pf_rows(BOTTOM, 6, 0xFFFF);
    for (int y = TOP + 4; y < BOTTOM - 4; y += 12)
        pf_rows(y, 6, 0x0001);                   /* column 15 + mirror: center line */
}

static void serve(int toward)
{
    bx = 78;
    by = 96;
    dx = toward ? 2 : -2;
    dy = (rand8() & 1) ? 1 : -1;
    serve_timer = 60;
}

static void new_match(void)
{
    score[0] = score[1] = 0;
    winner = -1;
    serve(rand8() & 1);
}

void on_init(void)
{
    set_background(COLOR(0, 0));
    set_pf_color(COLOR(0, 6));
    pf_mode(PF_REFLECT, 2);                      /* ball 4 pixels wide */
    court();
    new_match();
}

/* paddle(n) gives the row where its capacitor charged: 0..A26_ROWS-1.
 * Scale it to the court without dividing at run time: 65536 / (A26_ROWS - 1)
 * is worked out by the compiler, the game only multiplies and shifts. */
static int bat_from_paddle(int n)
{
    int y = TOP + ((paddle(n) * (BOTTOM - TOP - BAT_H) * (65536 / (A26_ROWS - 1))) >> 16);
    return y < TOP ? TOP : y > BOTTOM - BAT_H ? BOTTOM - BAT_H : y;
}

static void hit_bat(int side)
{
    /* where the ball meets the bat sets the angle: edges send it steeper */
    int off = by + 1 - bat_y[side] - BAT_H / 2;
    dy = off < -5 ? -2 : off < -1 ? -1 : off > 5 ? 2 : off > 1 ? 1 : (rand8() & 1 ? 1 : -1);
    dx = side ? -2 : 2;
    if (score[0] + score[1] > 6) dx += dx > 0 ? 1 : -1;   /* faster later in the match */
    sfx_play(SFX_PADDLE_HIT);
}

void on_vblank(void)
{
    char line[7];
    bat_y[0] = bat_from_paddle(0);
    bat_y[1] = bat_from_paddle(1);
    if (switch_reset()) new_match();

    if (winner < 0) {
        if (serve_timer) serve_timer--;
        else {
            bx += dx;
            by += dy;
            if (by < TOP) { by = TOP; dy = -dy; sfx_play(SFX_WALL); }
            if (by > BOTTOM - 2) { by = BOTTOM - 2; dy = -dy; sfx_play(SFX_WALL); }
            if (dx < 0 && collide(bx, by, 4, 2, LEFT_X, bat_y[0], 2, BAT_H)) hit_bat(0);
            if (dx > 0 && collide(bx, by, 4, 2, RIGHT_X, bat_y[1], 2, BAT_H)) hit_bat(1);
            if (bx < 4 || bx > 152) {
                int p = bx > 80 ? 0 : 1;          /* the other side scores */
                sfx_play(SFX_POINT);
                if (++score[p] >= WIN) winner = p;
                serve(p);
            }
        }
        if (!serve_timer || (serve_timer & 8)) missile_draw(2, bx, by, 2);
    }

    sprite_draw(SPR_LEFT, LEFT_X, bat_y[0], 0);
    sprite_draw(SPR_RIGHT, RIGHT_X, bat_y[1], 0);

    line[0] = (char)('0' + score[0]);
    line[1] = line[2] = line[3] = line[4] = ' ';
    line[5] = (char)('0' + score[1]);
    line[6] = 0;
    text48_draw(2, line, 0x0E, 1);
    if (winner >= 0) text48_draw(90, winner ? " RIGHT" : "LEFT  ", winner ? 0x86 : 0x46, 2);
}
