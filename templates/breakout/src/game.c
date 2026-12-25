/*
 * game.c - breakout template: clear the wall with the ball. Paddle 0 moves
 * the bat (or the joystick, with controllers = "joystick" in project.toml);
 * fire serves.
 *
 * What it shows: the asymmetric playfield (40 columns, every brick on its
 * own), pf_set/pf_reset/pf_hit for breakable walls, a wide sprite (NUSIZ
 * quad width) as the bat, a sprite as the ball, compile-time options
 * (A26_PADDLES) and levels that speed up.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

#define TOP       20                /* inside of the top wall */
#define BRICK_Y   36                /* first brick row */
#define BRICK_ROWS 6
#define BRICK_H   6                 /* lines of a brick; 2 more of gap */
#define BAT_Y     176
#define BAT_W     32
#define LEFT      12                /* inside of the side walls (columns 2 and 37; */
#define RIGHT     148               /* columns 0-1 sit under the HMOVE bar) */
#define PER_ROW   8                 /* bricks of 3 columns + 1 of gap, columns 4-34 */

static int bat_x = 64, bx, by, dx, dy, served, lives, level, bricks;
static uint32_t score;
static const uint8_t row_color[BRICK_ROWS] = { 0x46, 0x36, 0x26, 0x1A, 0xC8, 0x86 };

static void clear_brick(int col, int row)
{
    for (int y = 0; y < BRICK_H; y += 2)       /* the grid keeps pairs of lines */
        for (int c = col; c < col + 3; c++) pf_reset(c, BRICK_Y + row * 8 + y);
}

/* Whole rows at once with pf_rows40(): 40 bits, column 0 in bit 7 of the
 * first byte. Much faster than one pf_set() per cell. */
static void build_wall(void)
{
    static const uint8_t top[5] = { 0x3F, 0xFF, 0xFF, 0xFF, 0xFC };    /* columns 2-37 */
    static const uint8_t sides[5] = { 0x20, 0x00, 0x00, 0x00, 0x04 };  /* columns 2 and 37 */
    static const uint8_t wall[5] = { 0x2E, 0xEE, 0xEE, 0xEE, 0xE4 };   /* sides + 8 bricks */
    pf_clear();
    pf_rows40(TOP - 6, 6, top);
    pf_rows40(TOP, BAT_Y + 8 - TOP, sides);
    for (int r = 0; r < BRICK_ROWS; r++) pf_rows40(BRICK_Y + r * 8, BRICK_H, wall);
    bricks = BRICK_ROWS * PER_ROW;
    set_pf_color(row_color[level]);
}

static void new_game(void)
{
    score = 0;
    lives = 3;
    level = 0;
    build_wall();
    served = 0;
}

void on_init(void)
{
    set_background(COLOR(0, 0));
    new_game();
}

static void move_bat(void)
{
#if A26_PADDLES
    /* paddle(0) is 0..A26_ROWS-1; turning right moves the bat right */
    bat_x = RIGHT - BAT_W - ((paddle(0) * (RIGHT - LEFT - BAT_W) * (65536 / (A26_ROWS - 1))) >> 16);
#else
    if (joy_left(0)) bat_x -= 3;
    if (joy_right(0)) bat_x += 3;
#endif
    if (bat_x < LEFT) bat_x = LEFT;
    if (bat_x > RIGHT - BAT_W) bat_x = RIGHT - BAT_W;
}

static int button(void)
{
#if A26_PADDLES
    return paddle_fire(0);
#else
    return fire_pressed(0);
#endif
}

static void move_ball(void)
{
    int nx = bx + dx, ny = by + dy;
    /* bricks: the playfield pixel the ball moves into */
    if (ny >= BRICK_Y && ny < BRICK_Y + BRICK_ROWS * 8 && pf_hit(nx + 1, ny)) {
        int col = ((nx + 1) >> 2) & ~3, row = (ny - BRICK_Y) >> 3;
        clear_brick(col, row);
        dy = -dy;
        score += (uint32_t)(10 * (BRICK_ROWS - row));
        sfx_play(SFX_BRICK);
        if (--bricks == 0) {
            if (++level == BRICK_ROWS) level = 0;  /* no '%': it would divide */
            build_wall();
            served = 0;
        }
        return;
    }
    if (nx <= LEFT || nx >= RIGHT - 2) { dx = -dx; sfx_play(SFX_BOUNCE); nx = bx; }
    if (ny <= TOP) { dy = -dy; sfx_play(SFX_BOUNCE); ny = by; }
    if (dy > 0 && collide(nx, ny, 2, 2, bat_x, BAT_Y, BAT_W, 3)) {
        int off = nx + 1 - bat_x;                  /* 0..32 across the bat */
        dx = off < 8 ? -2 : off < 16 ? -1 : off < 24 ? 1 : 2;
        dy = level > 1 ? -3 : -2;
        sfx_play(SFX_BOUNCE);
    }
    if (ny > BAT_Y + 10) {
        sfx_play(SFX_LOST);
        served = 0;
        lives--;
        return;
    }
    bx = nx;
    by = ny;
}

void on_vblank(void)
{
    char hud[7];
    if (switch_reset()) new_game();
    move_bat();
    if (!served) {
        bx = bat_x + BAT_W / 2;
        by = BAT_Y - 3;
        if (lives && button()) { served = 1; dx = (rand8() & 1) ? 1 : -1; dy = -2; }
    } else move_ball();

    sprite_draw(SPR_BAT, bat_x, BAT_Y, 0);
    if (lives) sprite_draw(SPR_BALL, bx, by, 0);

    /* score (4 digits) and lives */
    uint32_t v = score;
    {
        static const uint32_t p10[4] = { 1000, 100, 10, 1 };
        for (int i = 0; i < 4; i++) { char c = '0'; while (v >= p10[i]) { v -= p10[i]; c++; } hud[i] = c; }
    }
    hud[4] = ' ';
    hud[5] = (char)('0' + lives);
    hud[6] = 0;
    text48_draw(2, hud, 0x0E, 1);
    if (!lives) text48_draw(100, "  OVER", 0x0E, 2);
}
