/*
 * game.c - racer template: drive up a three-lane road and dodge the
 * traffic. Left/right steer, up/down change speed. Three crashes and the
 * race is over; RESET starts again.
 *
 * What it shows: vertical scrolling with pf_scroll() plus drawing only the
 * new rows, an engine sound driven straight from the speed (audio_set),
 * objects recycled at the top, and difficulty that grows with distance.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

#define CAR_Y    160
#define ROAD_L   28                 /* inside of the road edges (column 2 + mirror) */
#define ROAD_R   132
#define NCARS    3

static const int lane_x[3] = { 36, 76, 116 };
static int px = 76, speed, dist_frac, crash_timer, lives;
static uint32_t distance;
static unsigned scroll_pos;
static struct { int x, y, lane; } traffic[NCARS];

/* one row of road: the edges, and a lane mark on the dashed rows */
static void road_row(int row)
{
    uint16_t bits = 0x2000;                             /* column 2: the edge */
    if (((scroll_pos - (unsigned)row) & 15) < 8) bits |= 0x0040;   /* column 9: lane mark */
    pf_rows(row, 1, bits);
}

static void draw_road(void)
{
    pf_clear();
    for (int y = 0; y < A26_ROWS; y++) road_row(y);
}

static void place_car(int i, int y)
{
    traffic[i].lane = (rand8() * 3) >> 8;
    traffic[i].x = lane_x[traffic[i].lane] - 4;
    traffic[i].y = y;
}

static void new_race(void)
{
    speed = 2;
    distance = 0;
    lives = 3;
    crash_timer = 0;
    px = 72;
    for (int i = 0; i < NCARS; i++) place_car(i, -40 - i * 60);
    draw_road();
}

void on_init(void)
{
    set_background(COLOR(12, 2));                       /* grass */
    set_pf_color(COLOR(0, 7));
    pf_mode(PF_REFLECT, 0);
    pf0_set(0);
    new_race();
}

void on_vblank(void)
{
    char hud[7];
    if (switch_reset()) new_race();

    if (lives > 0) {
        if (crash_timer) crash_timer--;
        else {
            if (joy_left(0) && px > ROAD_L) px -= 2;
            if (joy_right(0) && px < ROAD_R - 8) px += 2;
            if (joy_up(0) && speed < 6 && !(state_frames() & 7)) speed++;
            if (joy_down(0) && speed > 1 && !(state_frames() & 7)) speed--;
        }
        int s = crash_timer ? 1 : speed;
        /* scroll the road down by s lines and draw the s new rows at the top */
        scroll_pos += (unsigned)s;
        pf_scroll(s);
        for (int y = 0; y < s; y++) road_row(y);
        distance += (uint32_t)s;

        for (int i = 0; i < NCARS; i++) {
            traffic[i].y += s - 1;                      /* traffic drives too, a bit slower */
            if (traffic[i].y > A26_ROWS) place_car(i, -16 - (rand8() & 63));
            if (!crash_timer && collide(px, CAR_Y, 8, 10, traffic[i].x, traffic[i].y, 8, 8)) {
                sfx_play(SFX_CRASH);
                crash_timer = 60;
                speed = 1;
                traffic[i].y = A26_ROWS + 1;
                if (--lives == 0) audio_set(1, 0, 0, 0);
            }
        }
        /* engine: pitch follows the speed (channel 1; sfx use channel 0) */
        if (lives) audio_set(1, 3, (uint8_t)(24 - speed * 3), 4);
    }

    if (lives == 0 || !crash_timer || (crash_timer & 4)) sprite_draw(SPR_CAR, px, CAR_Y, 0);
    for (int i = 0; i < NCARS; i++)
        if (traffic[i].y > -8 && traffic[i].y < A26_ROWS - 8) sprite_draw(SPR_TRAFFIC, traffic[i].x, traffic[i].y, 0);

    /* distance in tens of lines, 5 digits, and lives */
    {
        static const uint32_t p10[5] = { 100000, 10000, 1000, 100, 10 };
        uint32_t v = distance;
        for (int i = 0; i < 5; i++) { char c = '0'; while (v >= p10[i]) { v -= p10[i]; c++; } hud[i] = c; }
        hud[5] = (char)('0' + lives);
        hud[6] = 0;
    }
    text48_draw(2, hud, 0x0E, 1);
    if (lives == 0) text48_draw(90, "  OVER", 0x0E, 2);
}
