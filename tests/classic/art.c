/*
 * art.c - more playfields than one bank can hold. The one that is shown comes
 * from the bank that a26 chose for it, and pf_hit() has to read the same one:
 * the background is green when it counts BLOCKS blocks, red when it does not.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

unsigned char column, row, count, phase;

void on_init()
{
#ifdef CL_PF_RAM
    pf_copy(SHOW);
#else
    pf_load(SHOW);
#endif
    pf_mode(PF_PRIORITY, BALL_1);
    music_play(SONG_THEME);
    set_background(0x24);
}

void on_vblank()
{
    unsigned char i;
    for (i = 0; i != 2; i++) {
        if (phase == 0) {
            if (pf_hit(column + 16, row)) count++;
            column = column + 4;
            if (column == 128) {
                column = 0;
                row = row + 4;
                if (row == 88) phase = 1;
            }
        }
    }
    if (phase) { if (count == BLOCKS) set_background(0xC4); else set_background(0x44); }
    player_draw(0, frame_count & 3, rand8() & 127, rand8() & 127);
    player_draw(1, rand8() & 3, rand8() & 127, rand8() & 127);
}
