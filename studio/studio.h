/*
 * studio.h - VCS Studio editor: shared types and entry points.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_H
#define STUDIO_H
#include <stdint.h>
#include <SDL.h>
#include "microui.h"
#include "util.h"

#define MAX_FRAMES  16
#define MAX_HEIGHT  64
#define MAX_PF_ROWS 64
#define MAX_SFX     128
#define MAX_EVENTS  256
#define MAX_CODES   256

enum { A_SPRITE, A_PLAYFIELD, A_SFX, A_SONG, A_PHRASE, A_LOGO, A_SCENE, A_SOURCE, A_KINDS };

typedef struct { uint8_t note, frames; } event;

#define MAX_PATTERNS 8
#define MAX_ORDER    64
typedef struct {
    char name[8];
    int nmel, nbass;
    event mel[MAX_EVENTS], bass[MAX_EVENTS];
} pattern;

/* scene actor, as in a scene asset (docs/rad.md) */
#define MAX_ACTORS 24
typedef struct {
    char name[32], sprite[64];
    int behavior, role, count, x, y, sx, sy, speed, shoot, fire_rate, points, respawn, animate, walls;
    uint8_t color;
} scene_actor;

typedef struct {
    char title[8], playfield[64], next[64], music[64], sfx[6][64];
    uint8_t bg, pf_color;
    int reflect, pf0, pf_y, top, bottom, left, right, lives, win, win_score, time, hud, walls;
    int nactors, sel;
    scene_actor actors[MAX_ACTORS];
} scene_def;

extern const char *const scene_behaviors[], *const scene_roles[], *const scene_wins[], *const scene_shots[], *const scene_sounds[];

typedef struct {
    int kind;
    char path[1200];
    char name[64];
    int dirty;
    /* sprite */
    int height, frames, nusiz, frame_sel;
    uint8_t gfx[MAX_FRAMES][MAX_HEIGHT];
    uint8_t color[MAX_HEIGHT];
    /* playfield (16 or 40 columns) and logo (48 columns, colors in color[]) */
    int rows, row_height, pf_w;
    uint64_t pf[MAX_PF_ROWS];
    /* sfx */
    int nsfx;
    uint8_t sfx[MAX_SFX][3];
    /* song */
    int volume, loop, nenv, npat, pat_sel, norder;
    pattern pat[MAX_PATTERNS];
    char order[MAX_ORDER][12];     /* pattern name with optional +n/-n */
    uint8_t env[32];
    /* phrase */
    char text[256];
    char wav[256];
    int rate;
    int ncodes;
    uint8_t codes[MAX_CODES];
    /* scene */
    scene_def sc;
} asset;

/* main.c */
extern mu_Context *ui;
extern SDL_Renderer *ren;
extern a26_project project;
extern char project_dir[1024];
extern char status_line[256];
void set_status(const char *fmt, ...);
const uint32_t *ntsc_palette_rgb(void);
void draw_atari_color(mu_Rect r, uint8_t color);
/* assets of the open project */
asset *find_asset(int kind, const char *name);
int asset_names(int kind, const char **names, int max);
void studio_run_scene(const char *scene);

/* assets_io.c */
int asset_load(asset *a, const char *path);
int asset_save(asset *a);
void asset_new(asset *a, int kind, const char *name);

/* editors.c */
void edit_sprite(asset *a);
void edit_playfield(asset *a);
void edit_sfx(asset *a);
void edit_song(asset *a);
void edit_phrase(asset *a);
void edit_logo(asset *a);
void edit_scene(asset *a);
int color_picker(const char *title, uint8_t *color);
void pick_color(asset *owner, uint8_t *target);

/* player.c */
int player_open(const char *rom_path);
void player_panel(void);
void player_event(SDL_Event *e);
void player_close(void);
int player_running(void);

/* tia_snd.c */
void snd_init(void);
void snd_play_sfx(const uint8_t (*frames)[3], int n);
void snd_play_song(const asset *song);
/* Song as played: patterns expanded in order and transposed. */
int song_flatten(const asset *s, event *mel, int *nmel, event *bass, int *nbass, int max);
void snd_stop(void);
void snd_emulator(int on);
void snd_play_pcm(const uint8_t *data, size_t n, int rate);

#endif
