/*
 * save.c - the best score goes to the EEPROM and comes back. Green: it came
 * back from the last run; blue: first run; red: something else came back.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

void on_init()
{
    set_background(0x00);
    best_load();
}

void on_vblank()
{
    if (frame_count == 40) {
        set_background(0x44);
        if (best[0] == 0 && best[1] == 0 && best[2] == 0) set_background(0x84);
        if (best[0] == 0x12 && best[1] == 0x34 && best[2] == 0x56) set_background(0xC4);
        score[0] = 0x12;
        score[1] = 0x34;
        score[2] = 0x55;
        score_add(0x01);
        best_save();
    }
    if (frame_count == 80) {               /* a worse one must not replace it */
        score_reset();
        score_add_hundreds(0x99);
        best_save();
    }
}
