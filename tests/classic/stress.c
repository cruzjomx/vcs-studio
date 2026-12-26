/*
 * stress.c - worst case of the Classic kernel: everything on the screen at
 * once, anywhere, with the longest drawings, music, effects and speech. Every
 * frame must have the same number of lines (tests/classic.sh).
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

unsigned char i;

void on_init()
{
    music_play(SONG_THEME);
    score_color = 0x0E;
    lives = 3;
    text_show(TEXT_TITLE);
}

void on_vblank()
{
    for (i = 0; i != 5; i++) {
        X = i;
        obj_x[X] = rand8() & 127;
        if (rand8() & 1) obj_x[X] = obj_x[X] + 32;
        obj_y[X] = rand8() & 127;
        if (rand8() & 1) obj_y[X] = obj_y[X] - 16;
    }
    obj_h[0] = rand8() & 31;
    obj_h[1] = rand8() & 31;
    obj_h[2] = rand8() & 31;
    sprite_id[0] = frame_count & 1;
    sprite_id[1] = rand8() & 1;
    obj_size[0] = rand8() & 7;
    obj_size[1] = rand8() & 7;
    if ((frame_count & 63) == 0) { sfx_play(SFX_HIT); sfx_play_on(0, SFX_HIT); }
    if (frame_count == 0) avox_say(PHRASE_GO);
    if (frame_count == 100) text_hide();
    if (frame_count == 200) best_save();
}
