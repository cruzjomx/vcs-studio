/*
 * game.c - AtariVox test cartridge: writes 40 bytes to the EEPROM (crossing
 * a page boundary), reads them back, speaks a phrase and shows the result
 * as the background color (green = ok, red = mismatch).
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

static uint8_t data[40], back[40];

void on_init(void)
{
    for (int i = 0; i < 40; i++) data[i] = (uint8_t)(i * 7 + 3);
    save_write(50, data, 40);          /* 50..89 crosses the page at 64 */
    avox_say(PHRASE_HELLO);
}

void on_vblank(void)
{
    if (state_now() == 0 && !save_busy()) { save_read(50, back, 40); state_go(1); }
    if (state_now() == 1 && !save_busy()) {
        int ok = save_ok();
        for (int i = 0; i < 40; i++) ok &= back[i] == data[i];
        set_background(ok ? COLOR(12, 3) : COLOR(4, 3));
        state_go(2);
    }
}
