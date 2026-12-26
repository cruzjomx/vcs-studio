/*
 * lanes.c - worst case of the picture in lanes: everything moves at random.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

unsigned char i;

void on_init()
{
    music_play(SONG_THEME);
    pf_load(PF_LEVEL);
    lives = 3;
}

void on_vblank()
{
    i++;
    if (i == 7) i = 0;
    X = i;
    lane_x[X] = rand8() >> 1;
    if (rand8() & 1) lane_x[X] = lane_x[X] + 32;
    X = i;
    lane_id[X] = rand8() & 3;
    lane_size[X] = rand8() & 15;
    player_draw(0, frame_count & 3, rand8() & 127, rand8() & 127);
    missile_draw(0, rand8() & 127, rand8() & 127, 6);
    ball_draw(rand8() & 127, rand8() & 127, 6);
#ifdef CL_PADDLES
    if (paddle(0) > 100 && paddle(1) > 200) lives = 9;
#endif
}
