/*
 * game.c - platformer template: run and jump over a playfield level and
 * pick up the coins.
 *
 * What it shows: a level map asset loaded with pf_load(), collision against
 * the playfield (screen x -> playfield column without division), fixed
 * point physics and an animated sprite that faces where it moves.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

#define LEVEL_Y   0
#define GRAVITY   FX(0.25)
#define JUMP      FX(-4.0)

static fx hx = FX(30), hy = FX(140), vy;
static int facing, on_ground, coins_left;
static int coin_x[3] = { 120, 26, 92 }, coin_y[3] = { 30, 62, 94 }, coin_on[3];

/* Reflected playfield: columns 0..15 cover x 16..79, the right half mirrors
 * them (x 80..143). PF0 (x < 16, x >= 144) counts as wall. */
static int solid_at(int x, int y)
{
    int col;
    if (x < 16 || x >= 144) return 1;
    col = x < 80 ? (x - 16) >> 2 : (143 - x) >> 2;
    return pf_get(col, y);
}

static void reset_level(void)
{
    pf_clear();
    pf_load(pf_level, PF_LEVEL_ROWS, PF_LEVEL_HEIGHT, LEVEL_Y);
    for (int i = 0; i < 3; i++) coin_on[i] = 1;
    coins_left = 3;
    hx = FX(30);
    hy = FX(140);
    vy = 0;
}

void on_init(void)
{
    set_background(COLOR(9, 2));
    set_pf_color(COLOR(13, 3));
    pf_mode(PF_REFLECT, 0);
    pf0_set(0xF0);
    reset_level();
}

void on_vblank(void)
{
    int x = FX_INT(hx), y = FX_INT(hy), moving = 0;

    if (joy_left(0) && !solid_at(x - 1, y + 4)) { hx -= FX(1); facing = 1; moving = 1; }
    if (joy_right(0) && !solid_at(x + 8, y + 4)) { hx += FX(1); facing = 0; moving = 1; }
    if (on_ground && fire_pressed(0)) { vy = JUMP; sfx_play(SFX_JUMP); }

    vy += GRAVITY;
    if (vy > FX(4)) vy = FX(4);
    hy += vy;
    x = FX_INT(hx);
    y = FX_INT(hy);
    on_ground = 0;
    if (vy > 0 && (solid_at(x + 1, y + 8) || solid_at(x + 6, y + 8))) {
        hy = FX((y + 8) & ~15) - FX(8);     /* land on top of the 16-line row */
        vy = 0;
        on_ground = 1;
    } else if (vy < 0 && (solid_at(x + 1, y) || solid_at(x + 6, y))) {
        vy = 0;
    }
    if (y > 190) reset_level();

    for (int i = 0; i < 3; i++) {
        if (!coin_on[i]) continue;
        if (collide(x, y, 8, 8, coin_x[i], coin_y[i], 6, 6)) {
            coin_on[i] = 0;
            sfx_play(SFX_COINSFX);
            if (--coins_left == 0) reset_level();
            continue;
        }
        sprite_draw(SPR_COIN, coin_x[i], coin_y[i], (a26_frame >> 3) & 1);
    }
    int h = sprite_draw(SPR_HERO, FX_INT(hx), FX_INT(hy), moving ? (a26_frame >> 3) & 1 : 0);
    sprite_flip(h, facing);
    if (switch_reset()) reset_level();
}
