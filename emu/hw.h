/*
 * hw.h - Atari 2600 hardware: TIA (video/audio) and RIOT (RAM, I/O, timer).
 *
 * Originally written for Space Hive (JCV) and adapted for VCS Studio.
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef HW_H
#define HW_H
#include <stdint.h>

#define FB_W 160
#define FB_H 312

/* last complete frame: TIA color values (0..255) */
extern uint8_t frame_out[FB_H][FB_W];
extern int frame_lines;              /* scanlines of the last frame */
extern uint64_t frame_count;
extern uint8_t frame_ram[128];     /* RAM at the end of the frame */

/* inputs (active low, as on the hardware) */
extern uint8_t in_swcha;     /* joystick: b7 right, b6 left, b5 down, b4 up */
extern uint8_t in_swchb;     /* console: b0 reset, b1 select, b3 color, b6/b7 difficulty */
extern uint8_t in_fire0, in_fire1;     /* 1 = not pressed */

/* audio: samples at 31440 Hz (2 per scanline) */
#define AUDIO_RATE 31440
int audio_take(int16_t *dst, int max);

void hw_reset(void);
void tia_sync(void);
extern const uint32_t ntsc_palette[128];

#endif
