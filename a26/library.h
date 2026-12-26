/*
 * library.h - ready-made sprites, sound effects and songs (a26 library, the
 * Library buttons of VCS Studio and the game maker).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_LIBRARY_H
#define A26_LIBRARY_H

enum { LIB_HERO, LIB_ENEMY, LIB_ITEM, LIB_OTHER, LIB_BAT, LIB_GROUPS };

typedef struct {
    const char *name;
    int group;                 /* LIB_* */
    int height, frames;
    const char *art;           /* rows of 8 cells, frame after frame */
    unsigned char color[2];    /* top and bottom half */
} lib_sprite;

typedef struct { const char *name, *data, *desc; } lib_sound;   /* data: "c,f,v c,f,v ..." */
typedef struct { const char *name, *json, *desc; } lib_song;

int lib_sprites(void);
const lib_sprite *lib_sprite_get(int i);
int lib_sprite_find(const char *name);
int lib_sprite_bit(const lib_sprite *s, int frame, int x, int y);
int lib_sounds(void);
const lib_sound *lib_sound_get(int i);
int lib_songs(void);
const lib_song *lib_song_get(int i);

/* Writes dir/assets/<as>.json. kind: sprite, sfx or song. color 0 keeps the
 * colors of the sprite. Returns 0, or -1 when the name is not in the library. */
int lib_write(const char *kind, const char *name, const char *as, int color, const char *dir);

#endif
