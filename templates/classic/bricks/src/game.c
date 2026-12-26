/*
 * game.c - bricks: the wall is a playfield copied to the Superchip, where the
 * game can change it. Breaking a brick also breaks its mirror image.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

unsigned char mode, stuck, going_left, going_up, run, part, broken, fast;

void serve()
{
    stuck = 1;
    going_up = 1;
    run = 10;
    fast = 0;
}

void new_wall()
{
    pf_copy(PF_LEVEL);
    broken = 0;
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    new_wall();
    serve();
    sfx_play(SFX_START);
}

/* Nobody plays: the title, or the end and the score by turns. */
void idle()
{
    if (mode == TITLE) SHOW_TITLE();
    else if (frame_count & 64) text_show(TEXT_OVER);
    else text_hide();
    if (fire_pressed(0)) start();
}

void on_init()
{
    GAME_INIT();
    set_background(BACKGROUND);
    score_color = COLOR(0, 7);
    new_wall();
    pf_mode(PF_NORMAL, BALL_2);
    player_draw(0, SPR_HERO, 72, 80);
    player_size(0, SIZE_DOUBLE);
    mode = TITLE;
}

void lose_ball()
{
    sfx_play(SFX_HIT);
    lives--;
    if (lives == 0) {
        mode = OVER;
        ball_hide();
        GAME_OVER();
        sfx_play(SFX_DIE);
    } else serve();
}

/* One step up or down, and whatever it finds there. */
void move_ball()
{
    unsigned char x, y;
    part = part + run;
    if (part >= 16) {
        part = part - 16;
        if (going_left) obj_x[4]--; else obj_x[4]++;
        if (obj_x[4] < 17) going_left = 0;
        if (obj_x[4] > 141) going_left = 1;
    }
    if (going_up) obj_y[4]--; else obj_y[4]++;
    if (obj_y[4] < 2) going_up = 0;
    x = obj_x[4];
    y = obj_y[4];
    if (y < 60 && pf_hit(x, y)) {
        pf_reset(x, y);
        going_up = going_up ^ 1;
        score_add(0x05);
        sfx_play(SFX_BOUNCE);
        broken++;
        if ((broken & 15) == 0) fast = 1;
        if (broken == BRICKS) { sfx_play(SFX_WIN); new_wall(); serve(); }
    }
}

void on_vblank()
{
    unsigned char d;
    if (mode != PLAY) { idle(); return; }
    if (joy_left(0) && obj_x[0] > 17) obj_x[0] = obj_x[0] - 2;
    if (joy_right(0) && obj_x[0] < 127) obj_x[0] = obj_x[0] + 2;

    if (stuck) {
        ball_draw(obj_x[0] + 7, 77, 2);
        if (fire_pressed(0)) stuck = 0;
        return;
    }
    if (hit_player0_ball() && !going_up) {            /* the angle depends on where */
        d = obj_x[4] + 1 - obj_x[0];
        if (d > 200) d = 0;
        going_up = 1;
        if (d < 8) { going_left = 1; run = 18 - d * 2; }
        else { going_left = 0; run = d * 2 - 12; }
        if (run > 24) run = 24;
        sfx_play(SFX_STEP);
        return;
    }
    if (obj_y[4] > 86) { lose_ball(); return; }
    move_ball();
    if (fast && going_up && mode == PLAY) move_ball();
}
