/*
 * game.c - catch: the good things fall, and so do the bad ones.
 *
 * Player 0 is the one who catches and player 1 is what falls. The console
 * says when they touch, so there is no arithmetic of boxes here.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define HERO_Y (84 - SPR_HERO_HEIGHT)

unsigned char mode, bad, step, part, caught;

/* A new thing at the top: one of every four is bad. */
void drop()
{
    unsigned char x;
    x = rand8() & 127;
    bad = !(rand8() & 3);
    if (bad) player_draw(1, SPR_ENEMY, x + 16, 0);
    else player_draw(1, SPR_ITEM, x + 16, 0);
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    step = FALL_SPEED;
    caught = 0;
    player_draw(0, SPR_HERO, 76, HERO_Y);
    drop();
    sfx_play(SFX_START);
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        player_hide(1);
        sfx_play(SFX_DIE);
    }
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
    pf_load(PF_LEVEL);
    player_draw(0, SPR_HERO, 60, HERO_Y);
    player_draw(1, SPR_ITEM, 92, HERO_Y);
    mode = TITLE;
}

void on_vblank()
{
    if (mode != PLAY) { idle(); return; }
    if (joy_left(0) && obj_x[0] > 17) { obj_x[0] = obj_x[0] - 2; player_flip(0, 1); }
    if (joy_right(0) && obj_x[0] < 135) { obj_x[0] = obj_x[0] + 2; player_flip(0, 0); }

    /* step counts sixteenths of a unit per frame */
    part = part + step;
    obj_y[1] = obj_y[1] + (part >> 4);
    part = part & 15;

    if (hit_players()) {
        if (bad) lose_life();
        else {
            score_add(0x10);
            sfx_play(SFX_PICKUP);
            caught++;
            if ((caught & 7) == 0 && step < 60) step = step + 4;       /* faster and faster */
        }
        if (mode == PLAY) drop();
    } else if (obj_y[1] > 84) {
        if (!bad) lose_life();
        if (mode == PLAY) drop();
    }
}
