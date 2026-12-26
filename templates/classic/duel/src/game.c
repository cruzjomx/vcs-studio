/*
 * game.c - duel: one ball, two players. SELECT chooses the computer or a
 * friend with the second joystick; the first one to reach WIN_POINTS wins.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define TOP    4                /* below the wall of the top */
#define BOTTOM 83
#define BAT    SPR_HERO_HEIGHT

unsigned char mode, two, held, wait;
unsigned char going_left, going_up, slope, part, fast;

void serve()
{
    ball_draw(78, 42, 2);
    going_up = rand8() & 1;
    slope = 4 + (rand8() & 7);
    fast = 0;
    wait = 40;
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_two_scores();
    obj_y[0] = 38;
    obj_y[1] = 38;
    serve();
    sfx_play(SFX_START);
}

/* Nobody plays: the title and how many play, by turns; at the end, the score. */
void idle()
{
    if (mode == TITLE) {
        if (frame_count & 64) text_show(TEXT_TITLE);
        else if (two) text_show(TEXT_TWO);
        else text_show(TEXT_ONE);
    }
    if (fire_pressed(0)) start();
}

void on_init()
{
    GAME_INIT();
    set_background(BACKGROUND);
    score_color = COLOR(0, 7);
    pf_load(PF_LEVEL);
    pf_mode(PF_NORMAL, BALL_2);
    player_draw(0, SPR_HERO, 12, 38);
    player_draw(1, SPR_ENEMY, 140, 38);
    player_flip(1, 1);
    mode = TITLE;
}

void point(unsigned char p)
{
    score_add_to(p, 0x01);
    sfx_play(SFX_COIN);
    going_left = p;                                   /* to the one who missed */
    going_left = going_left ^ 1;
    serve();
    if (score[0] == WIN_POINTS || score[2] == WIN_POINTS) {
        mode = OVER;
        ball_hide();
        sfx_play(SFX_WIN);
    }
}

/* The angle depends on where the bat takes the ball. */
void bounce(unsigned char p)
{
    unsigned char d;
    Y = p;
    d = obj_y[4] + 2 - obj_y[Y];
    if (d > 128) d = 0;
    going_up = 0;
    if (d < BAT / 2) going_up = 1;
    if (going_up) slope = 3 + (BAT / 2 - d) * 4;
    else slope = 3 + (d - BAT / 2) * 4;
    going_left = p;
    if (fast < 3) fast++;
    sfx_play(SFX_BOUNCE);
}

void move_ball()
{
    unsigned char steps;
    if (wait) { wait--; return; }
    if (hit_player0_ball() && going_left) bounce(0);
    if (hit_player1_ball() && !going_left) bounce(1);
    steps = 1 + (fast >> 1) + (BALL_SPEED & frame_count & 1);
    if (going_left) {
        obj_x[4] = obj_x[4] - steps;
        if (obj_x[4] < 4) { point(1); return; }
    } else {
        obj_x[4] = obj_x[4] + steps;
        if (obj_x[4] > 154) { point(0); return; }
    }
    part = part + slope;
    while (part >= 16) {
        part = part - 16;
        if (going_up) {
            obj_y[4]--;
            if (obj_y[4] <= TOP) { going_up = 0; sfx_play(SFX_BOUNCE); }
        } else {
            obj_y[4]++;
            if (obj_y[4] >= BOTTOM - 2) { going_up = 1; sfx_play(SFX_BOUNCE); }
        }
    }
}

void on_vblank()
{
    /* SELECT: one or two players, once per press */
    if (switch_select()) {
        if (!held && mode != PLAY) {
            two = two ^ 1;
            mode = TITLE;
        }
        held = 1;
    } else held = 0;

    if (mode != PLAY) { idle(); return; }
    if (joy_up(0) && obj_y[0] > TOP) obj_y[0]--;
    if (joy_down(0) && obj_y[0] < BOTTOM - BAT) obj_y[0]++;
    if (two) {
        if (joy_up(1) && obj_y[1] > TOP) obj_y[1]--;
        if (joy_down(1) && obj_y[1] < BOTTOM - BAT) obj_y[1]++;
    } else if (!going_left && (rand8() & 15) < CPU_SKILL) {
        if (obj_y[4] < obj_y[1] + 4 && obj_y[1] > TOP) obj_y[1]--;
        if (obj_y[4] > obj_y[1] + 5 && obj_y[1] < BOTTOM - BAT) obj_y[1]++;
    }
    move_ball();
}
