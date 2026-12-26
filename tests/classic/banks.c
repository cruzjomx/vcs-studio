/*
 * banks.c - functions and tables in several banks, calls between them, and
 * variables in the Superchip. Green: every value is right; red: one is not.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

unsigned char ok;
superchip unsigned char far[32], total;

bank1 const unsigned char odd[4]  = { 1, 3, 5, 7 };
bank2 const unsigned char even[4] = { 2, 4, 6, 8 };

bank2 unsigned char get_even(unsigned char i)
{
    X = i;
    return even[X];
}

bank1 unsigned char sum_all()                  /* calls bank 2 from bank 1 */
{
    unsigned char i, s;
    s = 0;
    for (i = 0; i != 4; i++) {
        X = i;
        s = s + odd[X];
        s = s + get_even(i);
    }
    return s;
}

void on_init()
{
    unsigned char i;
    for (i = 0; i != 32; i++) { X = i; far[X] = i + 100; }
    total = sum_all();
}

void on_vblank()
{
    unsigned char i;
    ok = 1;
    if (total != 36) ok = 0;
    for (i = 0; i != 32; i++) {
        X = i;
        if (far[X] != i + 100) ok = 0;
    }
    if (ok) set_background(0xC4); else set_background(0x44);
    player_draw(0, SPR_HERO, frame_count & 127, 40);
}
