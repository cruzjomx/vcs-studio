/*
 * import.h - PNG and MIDI import into asset files (used by `a26 import`
 * and by VCS Studio).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_IMPORT_H
#define A26_IMPORT_H
#include <stddef.h>

int import_png_sprite(const char *png, const char *name, int frame_w, const char *out, char *err, size_t errlen);
/* wide: 40 columns for the asymmetric playfield */
int import_png_playfield(const char *png, const char *name, int row_height, int wide, const char *out, char *err, size_t errlen);
int import_png_logo(const char *png, const char *name, const char *out, char *err, size_t errlen);
/* melody_ch/bass_ch: MIDI channels 1-16, 0 = choose; fps: 60 NTSC, 50 PAL */
int import_midi(const char *mid, const char *name, int melody_ch, int bass_ch, int fps, const char *out, char *err, size_t errlen);

#endif
