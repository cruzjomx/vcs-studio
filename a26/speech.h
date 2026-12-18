/*
 * speech.h - English text to SpeakJet allophone codes.
 *
 * A dictionary of common game words gives good results; other words go
 * through simple letter-to-sound rules and usually need a touch-up in the
 * Studio phoneme editor.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_SPEECH_H
#define A26_SPEECH_H
#include <stdint.h>

typedef struct { uint8_t code; const char *name; const char *example; } spj_allophone;

/* allophones 128..199 and the control codes used by the editor */
extern const spj_allophone spj_table[];
extern const int spj_count;

/* Converts text; returns the number of codes written (no 0xFF end mark). */
int speech_from_text(const char *text, uint8_t *out, int max);
/* Name of a code ("HE", "P1", ...) or NULL. */
const char *speech_name(uint8_t code);
/* Code of a name, or -1. */
int speech_code(const char *name);

#endif
