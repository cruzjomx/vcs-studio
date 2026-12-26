/*
 * wide.c - the playfield of 32 columns with black players and missiles behind
 * it: whatever they do, every pixel of the playfield must be in its place.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

void on_init()
{
    music_play(SONG_THEME);
#ifdef CL_PF_RAM
    pf_copy(PF_LEVEL);
#else
    pf_load(PF_LEVEL);
#endif
    pf_mode(PF_PRIORITY, BALL_1);
}

void on_vblank()
{
    player_draw(0, frame_count & 3, rand8() & 127, rand8() & 127);
    player_draw(1, rand8() & 3, rand8() & 127, rand8() & 127);
    obj_size[0] = rand8() & 7;
    obj_size[1] = rand8() & 7;
    missile_draw(0, rand8() & 127, rand8() & 127, 6);
    ball_draw(0, HIDE + (rand8() & 31), 6);
}
