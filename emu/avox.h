/*
 * avox.h - AtariVox / SaveKey model attached to the right joystick port.
 *
 * Port A, low nibble (right controller):
 *   bit 0  SpeakJet serial input   (console drives it, open drain)
 *   bit 1  SpeakJet READY output   (1 = buffer can take more bytes)
 *   bit 2  24LC256 SDA             (open drain, both sides)
 *   bit 3  24LC256 SCL             (console drives it, open drain)
 *
 * The console pulls a line low by setting its SWACNT bit with the matching
 * SWCHA output bit at 0; releasing it (SWACNT bit 0) lets the pull-up win.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AVOX_H
#define AVOX_H
#include <stdint.h>

void avox_reset(void);
void avox_attach(int on);
void avox_port(uint8_t ddr, uint8_t out);
uint8_t avox_swcha(uint8_t value, uint8_t ddr, uint8_t out);

/* SpeakJet bytes received since the last call; returns the count. */
int avox_take_speech(uint8_t *dst, int max);
/* Raw access to the 32 KB EEPROM image. */
uint8_t *avox_eeprom(void);

#endif
