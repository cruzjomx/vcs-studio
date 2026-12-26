/*
 * game.c - the smallest Classic game: something to move, something to touch.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

unsigned char x, y;

/* Once, when the console is turned on. */
void on_init()
{
    set_background(COLOR(9, 1));
    x = 76;
    y = 40;
    player_draw(1, SPR_ITEM, 40, 20);
}

/* 60 times per second: read the joystick, move, decide. */
void on_vblank()
{
    if (joy_left(0) && x > 0) x--;
    if (joy_right(0) && x < 152) x++;
    if (joy_up(0) && y > 0) y--;
    if (joy_down(0) && y < 78) y++;
    player_draw(0, SPR_HERO, x, y);

    if (hit_players()) {                      /* they touched in the last picture */
        score_add(0x10);
        obj_x[1] = 8 + (rand8() & 127);
        obj_y[1] = rand8() & 63;
    }
}
