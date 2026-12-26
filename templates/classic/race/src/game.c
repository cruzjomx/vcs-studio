/*
 * game.c - race: five lanes full of traffic, and a tree by the road now and
 * then. Up and down steer, right is the accelerator and left the brake. The
 * faster, the more points for each car that stays behind.
 *
 * The screen of seven lanes does the drawing: lanes 1 to 5 are the road, 0
 * and 6 the grass. The hero is player 0 and goes anywhere.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define ROAD_TOP    12                          /* the road, in units of y */
#define ROAD_BOTTOM 72
#define SLOW        16                          /* speeds, in sixteenths of a pixel per frame */

unsigned char mode, y, speed, top, part, step, wait, passed;

/* What comes next in lane n: a car, a truck, a tree or a gap. */
void next_in(unsigned char n)
{
    unsigned char r, id;
    r = rand8() & 7;
    id = SPR_NOTHING;
    if (n == 0 || n == 6) {
        if (r < 5) id = SPR_ITEM;
    } else if (r < TRAFFIC) {
        id = SPR_ENEMY;
        if (r == 0) id = SPR_TRUCK;
        X = n - 1;                              /* never two side by side: there is always a way */
        if (X && lane_id[X] != SPR_NOTHING && lane_x[X] > 100) id = SPR_NOTHING;
        X = n + 1;
        if (X != 6 && lane_id[X] != SPR_NOTHING && lane_x[X] > 100) id = SPR_NOTHING;
    }
    X = n;
    lane_id[X] = id;
}

void clear_road()
{
    unsigned char i, x;
    x = 150;
    for (i = 0; i != LANES; i++) {
        X = i;
        lane_x[X] = x;
        lane_id[X] = SPR_NOTHING;
        x = x - 22;
    }
    speed = SLOW;
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    y = 38;
    top = TOP_SPEED;
    passed = 0;
    wait = 0;
    clear_road();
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
    pf_load(PF_LEVEL);
    pf_mode(PF_NORMAL, BALL_8);
    y = 38;
    clear_road();
    mode = TITLE;
}

void crash()
{
    sfx_play(SFX_EXPLOSION);
    lives--;
    speed = SLOW;
    wait = 90;
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        sfx_play(SFX_DIE);
    }
}

/* A car stays behind. Every 16, the engine can give a bit more. */
void overtake()
{
    if (step > 2) score_add(0x25);
    else if (step > 1) score_add(0x15);
    else score_add(0x05);
    passed++;
    if ((passed & 15) == 0 && top < 72) { top = top + 4; sfx_play(SFX_COIN); }
}

/* Everything goes to the left. Lanes 1, 3 and 5 drive a bit faster, so they
 * come slower. x = 159 is outside, on the right, and 0 outside on the left. */
void move_road()
{
    unsigned char i, m;
    part = part + (speed & 15);
    step = speed >> 4;
    if (part >= 16) { part = part - 16; step++; }
    for (i = 0; i != LANES; i++) {
        m = step;
        if ((i & 1) && step > 1) m--;
        X = i;
        if (lane_x[X] > m) lane_x[X] = lane_x[X] - m;
        else {
            lane_x[X] = 159;
            if (mode == PLAY && i != 0 && i != 6 && lane_id[X] != SPR_NOTHING) overtake();
            next_in(i);
        }
    }
    m = step + step;                            /* the line of the road */
    if (obj_x[4] > m) obj_x[4] = obj_x[4] - m;
    else obj_x[4] = 151;
}

void drive()
{
    if (joy_up(0) && y > ROAD_TOP) y--;
    if (joy_down(0) && y < ROAD_BOTTOM - SPR_HERO_HEIGHT) y++;
    if (wait) { wait--; return; }
    if (hit_players()) { crash(); return; }
    if (frame_count & 1) return;
    if (joy_right(0) && speed < top) speed++;
    if (joy_left(0) && speed > SLOW) speed--;
}

void on_vblank()
{
    if (mode == PLAY) drive(); else idle();
    move_road();
    obj_y[4] = 41;
    obj_h[2] = 0;
    player_draw(0, SPR_HERO + ((frame_count >> 3) & (SPR_HERO_FRAMES - 1)), 14 + speed, y);
    if (mode == OVER || wait & 4) player_hide(0);
}
