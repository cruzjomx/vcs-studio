/*
 * game.c - collect template: grab as many boxes as you can before the
 * time bar runs out. Inspired by the Collect tutorial series by Darrell
 * Spice Jr (SpiceWare), rebuilt on the VCS Studio runtime.
 *
 * What it shows: a playfield arena with PF0 borders, a time bar drawn with
 * pf_rows() in reflected mode, random placement without division, score
 * text, sound effects and a spoken start.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

#define TOP     24
#define BOTTOM  176
#define TIME    (60 * 30)          /* 30 seconds */

static int px = 76, py = 100, bx, by, timer;
static uint32_t score;

static void place_box(void)
{
    bx = 20 + ((rand8() * 116) >> 8);
    by = TOP + 8 + ((rand8() * (BOTTOM - TOP - 24)) >> 8);
}

static void draw_arena(void)
{
    pf_clear();
    pf_rows(TOP - 4, 4, 0xFFFF);
    pf_rows(BOTTOM, 4, 0xFFFF);
}

static void start(void)
{
    score = 0;
    timer = TIME;
    draw_arena();
    place_box();
    if (avox_present()) avox_say(PHRASE_GO);
    state_go(STATE_GAME);
}

void on_init(void)
{
    set_background(COLOR(12, 1));
    set_pf_color(COLOR(12, 4));
    pf_mode(PF_REFLECT, 0);
    pf0_set(0x10);                 /* one column wall on each screen edge */
    draw_arena();
    text_print(0, 60, "PUSH", 3);
    text_print(0, 90, "FIRE", 3);
    state_go(STATE_MENU);
}

static void time_bar(void)
{
    /* 16 columns mirrored: the bar shrinks from both sides */
    int cols = (timer * 17) >> 11;          /* timer * 16 / TIME, TIME = 1800 */
    uint16_t mask = cols >= 16 ? 0xFFFF : (uint16_t)~(0xFFFF >> cols);
    pf_rows(BOTTOM + 8, 6, mask);
}

void on_vblank(void)
{
    if (state_now() != STATE_GAME) {
        sprite_draw(SPR_BOX, 76, 130, 0);
        if (fire_pressed(0) || switch_reset()) start();
        return;
    }
    if (joy_left(0) && px > 12) px -= 2;
    if (joy_right(0) && px < 140) px += 2;
    if (joy_up(0) && py > TOP) py -= 2;
    if (joy_down(0) && py < BOTTOM - 8) py += 2;

    if (collide(px, py, 8, 7, bx, by, 8, 7)) {
        score++;
        sfx_play(SFX_PICKUP);
        place_box();
        pf_rows(4, 10, 0);
        score_print(4, 4, score, 2, 2);
    }
    if (--timer == 0) {
        sfx_play(SFX_TIMEUP);
        text_print(0, 60, "TIME", 3);
        state_go(STATE_GAME_OVER);
    }
    if ((timer & 15) == 0) time_bar();
    if (switch_reset()) start();

    sprite_draw(SPR_PLAYER, px, py, 0);
    sprite_draw(SPR_BOX, bx, by, 0);
}
