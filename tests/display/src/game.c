/*
 * game.c - display test: two 48-pixel text lines, sprites in four bands and
 * missile/ball draws that need repositioning between bands.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

void on_init(void)
{
    missile_color(0, COLOR(4, 6));
    set_pf_color(COLOR(9, 6));
}

void on_vblank(void)
{
    text48_draw(10, "SCORE0", COLOR(1, 7), 2);
    for (int i = 0; i < 4; i++) sprite_draw(SPR_SHIP, 20 + i * 30, 40 + i * 25, 0);
    for (int i = 0; i < 6; i++) missile_draw(0, 10 + i * 25, 36 + i * 22, 6);
    for (int i = 0; i < 3; i++) missile_draw(2, 150 - i * 40, 60 + i * 40, 4);
    text48_draw(170, "123456", COLOR(12, 6), 2);
}
