/*
 * game.c - digital speech test: without an AtariVox, speak() plays the
 * phrase's sample through the CDFJ sample mode, starting at frame 30.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

void on_vblank(void)
{
    if (state_frames() == 30) speak(PHRASE_TONE);
    set_background(voice_busy() ? COLOR(4, 2) : COLOR(0, 0));
}
