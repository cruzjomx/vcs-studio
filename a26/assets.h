/*
 * assets.h - asset compiler: assets/<name>.json -> build/assets.{c,h}.
 * Formats are described in docs/assets.md.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_ASSETS_H
#define A26_ASSETS_H
#include <stddef.h>
#include <stdint.h>
#include "util.h"

int assets_build(const char *dir, const a26_project *p, char *err, size_t errlen);
/* TIA (AUDC, AUDF) closest to each MIDI note; [0] is a rest. */
void tia_tuning(int pal, uint8_t notes[128][2]);
/* "C4", "F#3", "Bb5" -> MIDI note; "-" or "" -> 0 (rest); -1 if invalid. */
int note_from_name(const char *s);
/* Frequency of a TIA tone, Hz. */
double tia_freq(int pal, int audc, int audf);
/* WAV -> 4-bit CDFJ sample (high nibble first, silent tail). */
int voice_encode(const char *wav, int rate, uint8_t **out, size_t *len, char *err, size_t errlen);
/* Writes a WAV of how an encoded sample sounds. */
int voice_preview(const char *path, const uint8_t *d, size_t n, int rate);
/* Writes build/a26_config.h from the project settings. */
/* names used in scene assets, in the order of the enums of a26.h */
extern const char *const scene_behaviors[], *const scene_roles[], *const scene_wins[], *const scene_shots[],
                  *const scene_sounds[], *const scene_players[], *const scene_scrolls[], *const rule_whens[], *const rule_dos[];
/* what a rule needs besides its condition and its action */
int rule_needs_who(int when);
int rule_needs_n(int when);
int rule_needs_target(int act);
enum { SCENES_ANY = 1, SCENES_SCROLL = 2, SCENES_SAVE = 4, SCENES_SIDE = 8, SCENES_BALL = 16 };
int project_has_scenes(const char *dir);
int config_write(const char *path, const a26_project *p);

#endif
