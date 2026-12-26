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
#include "assets.h"

#define MAX_FRAMES  16
#define MAX_HEIGHT  64
#define MAX_PF_ROWS 128
#define MAX_SFX     128
#define MAX_EVENTS  256
#define MAX_CODES   256

enum { A_SPRITE, A_PLAYFIELD, A_SFX, A_SONG, A_PHRASE, A_LOGO, A_SCENE, A_TEXT, A_SOURCE, A_KINDS };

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
    int behavior, role, count, x, y, sx, sy, speed, shoot, fire_rate, points, respawn, animate, walls, hits;
    uint8_t color;
} scene_actor;

#define MAX_RULES 16
typedef struct {
    int when, n, act, value;
    char who[32], target[32], name[64], text[8];
    uint8_t color;             /* value of the color actions */
} scene_rule;

typedef struct {
    char title[8], playfield[64], next[64], music[64], sfx[6][64];
    uint8_t bg, pf_color;
    int reflect, pf0, pf_y, top, bottom, left, right, lives, win, win_score, time, hud, walls, start;
    int players, scroll, scroll_speed, save_scores;
    char screens[8][64];       /* playfields side by side, in the scenes that scroll sideways */
    int nscreens, bricks, loop, pits;
    int view;                  /* editor only: first map line (or pixel, sideways) shown, -1 = where the scene starts */
    int nactors, sel;
    scene_actor actors[MAX_ACTORS];
    int nrules;
    scene_rule rules[MAX_RULES];
} scene_def;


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
    char only[400];                     /* sprites: "playfields", see docs/assets.md */
    int rows, row_height, pf_w;
    uint64_t pf[MAX_PF_ROWS];
    int margin;                /* Classic playfields: PF_MARGINS */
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
int popup(const char *title, mu_Rect rect);        /* mu_begin_window_ex for windows that open and close */
const uint32_t *ntsc_palette_rgb(void);
void draw_atari_color(mu_Rect r, uint8_t color);
/* assets of the open project */
asset *find_asset(int kind, const char *name);
asset *scene_other(int i);                         /* i-th scene of the project, or NULL */
int asset_names(int kind, const char **names, int max);
void studio_run_scene(const char *scene);
int studio_add_asset(const char *path);           /* -1 when it cannot be read */
void studio_open_project(const char *dir);
void studio_select(const char *asset_name);
void studio_load_preview(const char *dir);        /* assets of dir, without opening it */

/* the pages of the start screen */
enum { START_MENU, START_CDFJ, START_EXAMPLES, START_OPEN, START_CLASSIC };
void start_go(int page);
void studio_docs(const char *page);
void studio_recent(int max);                      /* buttons with the last games */
void studio_templates(char *path, size_t n);

/* classic_ui.c */
void start_menu(void);
void classic_page(void);

/* maker_ui.c */
int choice(const char *const *names, int n, int w, int *sel);
int sprite_choice(const char *label, int groups, int max_rows, char *name, size_t n);
void maker_page(void);
void library_open(asset *a);                      /* sprite: replace it; scene: add an actor */
void library_window(void);
void library_row(asset *a);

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
void edit_text(asset *a);
extern const char *const pf_margins[];             /* extend, wall, empty */
void edit_scene(asset *a);
void scene_draw(const scene_def *sc, mu_Rect r);  /* 480 x 2 * lines */
void scene_add_from_library(asset *a, const char *sprite, int group);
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
