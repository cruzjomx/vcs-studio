/*
 * maker_ui.c - making things with clicks: the game maker page of the start
 * screen (choices on the left, the first level on the right) and the
 * library of ready-made sprites, sounds and songs.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "studio.h"
#include "library.h"
#include "maker.h"

static int clicked(mu_Rect r)
{
    return (ui->mouse_pressed & MU_MOUSE_LEFT) && ui->hover_root == mu_get_current_container(ui) &&
           ui->mouse_pos.x >= r.x && ui->mouse_pos.x < r.x + r.w && ui->mouse_pos.y >= r.y && ui->mouse_pos.y < r.y + r.h;
}

static int hovered(mu_Rect r)
{
    return ui->hover_root == mu_get_current_container(ui) &&
           ui->mouse_pos.x >= r.x && ui->mouse_pos.x < r.x + r.w && ui->mouse_pos.y >= r.y && ui->mouse_pos.y < r.y + r.h;
}

/* Sprite of the library in the next layout cell; returns 1 when clicked. */
static int thumbnail(int i, int selected)
{
    const lib_sprite *s = lib_sprite_get(i);
    mu_Rect r = mu_layout_next(ui);
    int over = hovered(r);
    mu_draw_rect(ui, r, selected ? mu_color(60, 90, 130, 255) : over ? mu_color(60, 60, 70, 255) : mu_color(18, 18, 22, 255));
    if (selected) mu_draw_box(ui, r, mu_color(255, 255, 255, 255));
    int f = s->frames > 1 && over ? (int)(SDL_GetTicks() / 200) % s->frames : 0;      /* moves under the mouse */
    int px = 3, py = 2, x0 = r.x + (r.w - 8 * px) / 2, y0 = r.y + (r.h - s->height * py) / 2;
    for (int y = 0; y < s->height; y++)
        for (int x = 0; x < 8;) {
            int n = 0;
            while (x + n < 8 && lib_sprite_bit(s, f, x + n, y)) n++;
            if (n) draw_atari_color(mu_rect(x0 + x * px, y0 + y * py, n * px, py), s->color[y >= s->height / 2]);
            x += n + 1;
        }
    if (over) set_status("%s", s->name);
    return clicked(r);
}

/* One row of buttons, the selected one marked; returns 1 when it changes. */
int choice(const char *const *names, int n, int w, int *sel)
{
    int ch = 0, widths[7];
    for (int i = 0; i < 7; i++) widths[i] = w;
    mu_layout_row(ui, n < 7 ? n : 7, widths, 0);            /* seven per row */
    for (int i = 0; i < n; i++) {
        mu_push_id(ui, &names[i], sizeof names[i]);
        if (i == *sel) {
            mu_Rect r = mu_layout_next(ui);
            mu_draw_rect(ui, r, mu_color(60, 90, 130, 255));
            mu_draw_box(ui, r, mu_color(255, 255, 255, 255));
            mu_draw_control_text(ui, names[i], r, MU_COLOR_TEXT, MU_OPT_ALIGNCENTER);
        } else if (mu_button(ui, names[i])) { *sel = i; ch = 1; }
        mu_pop_id(ui);
    }
    return ch;
}

/* Sprites of the given groups (bits) of up to max_rows, 0: any; returns 1 when name changes. */
int sprite_choice(const char *label, int groups, int max_rows, char *name, size_t n)
{
    int ch = 0, k = 0, widths[16];
    for (int i = 0; i < 16; i++) widths[i] = i ? 37 : 60;
    for (int i = 0; i < lib_sprites(); i++) {
        if (!(groups >> lib_sprite_get(i)->group & 1) || (max_rows && lib_sprite_get(i)->height > max_rows)) continue;
        if (k % 15 == 0) {
            mu_layout_row(ui, 16, widths, 28);
            mu_label(ui, k ? "" : label);
        }
        k++;
        if (thumbnail(i, !strcmp(lib_sprite_get(i)->name, name))) { snprintf(name, n, "%s", lib_sprite_get(i)->name); ch = 1; }
    }
    return ch;
}

/* ---- the game maker ------------------------------------------------------------ */
static maker_options opts;
static int pal, preview_level, stale = 1;
static char preview_dir[64];

static void clear_preview(void)
{
    if (preview_dir[0]) run_cmd("rm -rf '%s'", preview_dir);
}

/* The preview is the real thing: the project the maker would write, in a
 * temporary folder, drawn by the scene editor. */
static void refresh_preview(void)
{
    char err[256];
    a26_project p;
    if (!preview_dir[0]) {
        snprintf(preview_dir, sizeof preview_dir, "/tmp/vcs-studio-XXXXXX");
        if (!mkdtemp(preview_dir)) { preview_dir[0] = 0; return; }
        atexit(clear_preview);
    }
    run_cmd("rm -rf '%s/assets'", preview_dir);
    project_defaults(&p, "preview");
    if (pal) project_set_pal(&p, 1);
    if (maker_create(preview_dir, &opts, &p, err, sizeof err)) { set_status("%s", err); return; }
    studio_load_preview(preview_dir);
    if (preview_level >= opts.levels) preview_level = opts.levels - 1;
    stale = 0;
}

void maker_page(void)
{
    static char name[48] = "mygame", folder[512];
    static int game = -1, named;
    const char *labels[24];
    if (!folder[0]) { const char *h = getenv("HOME"); snprintf(folder, sizeof folder, "%s/a26-games", h ? h : "."); }
    if (game < 0) { game = 0; maker_defaults(&opts, 0); }

    mu_layout_row(ui, 2, (int[]){ 690, -1 }, -1);
    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "1. What kind of game?");
    for (int i = 0; i < maker_games(); i++) labels[i] = maker_game_get(i)->label;
    if (choice(labels, maker_games(), 92, &game)) {
        maker_options old = opts;
        maker_defaults(&opts, game);
        opts.levels = old.levels; opts.difficulty = old.difficulty; opts.colors = old.colors; opts.seed = old.seed; opts.two = old.two; opts.save = old.save;
        if (named) memcpy(opts.title, old.title, sizeof opts.title);
        stale = 1;
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, maker_game_get(game)->desc);

    mu_label(ui, "2. Who is in it?");
    const maker_game *mg = maker_game_get(game);
    stale |= sprite_choice(mg->bats ? "Bat" : "Hero", 1 << LIB_HERO | (mg->bats ? 1 << LIB_BAT : 0), 0, opts.hero, sizeof opts.hero);
    if (maker_game_get(game)->enemy) stale |= sprite_choice(mg->bats ? "Rival" : "Enemy", mg->bats ? 1 << LIB_HERO | 1 << LIB_BAT : 1 << LIB_ENEMY, 0, opts.enemy, sizeof opts.enemy);
    if (maker_game_get(game)->item)
        stale |= sprite_choice(!strcmp(maker_game_get(game)->name, "crossing") ? "Home" : "Item", 1 << LIB_ITEM | 1 << LIB_OTHER, 0, opts.item, sizeof opts.item);

    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "3. How does it look and sound?");
    int n = 0;
    while (maker_colors[n]) n++;
    stale |= choice(maker_colors, n, 92, &opts.colors);
    labels[0] = "no music";
    int song = 0;
    for (int i = 0; i < lib_songs(); i++) {
        labels[i + 1] = lib_song_get(i)->name;
        if (!strcmp(opts.song, labels[i + 1])) song = i + 1;
    }
    if (choice(labels, lib_songs() + 1, 92, &song)) { snprintf(opts.song, sizeof opts.song, "%s", song ? labels[song] : ""); stale = 1; }

    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "4. How long and how hard?");
    static const char *const counts[] = { "1 level", "2 levels", "3 levels", "4 levels", "5 levels" };
    int lv = opts.levels - 1;
    if (choice(counts, 5, 92, &lv)) { opts.levels = lv + 1; stale = 1; }
    stale |= choice(maker_difficulties, 3, 92, &opts.difficulty);
    if (strcmp(maker_game_get(game)->name, "duel")) {
        mu_layout_row(ui, 2, (int[]){ 240, 330 }, 0);
        int pong = !strcmp(mg->name, "pong");
        if (mu_checkbox(ui, pong ? "Against a friend" : "One or two players together", &opts.two)) stale = 1;
        if (pong) mu_label(ui, "");
        else if (mu_checkbox(ui, "Keep the best scores (AtariVox, SaveKey)", &opts.save)) stale = 1;
        if (mg->paddles && mu_checkbox(ui, "With paddles", &opts.paddles)) stale = 1;
    }

    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "5. Its name");
    mu_layout_row(ui, 5, (int[]){ 60, 160, 110, 100, -1 }, 0);
    mu_label(ui, "Name");
    if (mu_textbox(ui, name, sizeof name) & MU_RES_CHANGE) {
        memset(opts.title, 0, sizeof opts.title);
        for (int i = 0; i < 6 && name[i]; i++) opts.title[i] = (char)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i] == '_' ? ' ' : name[i]);
        named = 1;
    }
    mu_label(ui, "On the title");
    if (mu_textbox(ui, opts.title, 7) & MU_RES_CHANGE) {
        for (char *q = opts.title; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        named = 1;
    }
    if (mu_checkbox(ui, "PAL TV (Europe)", &pal)) stale = 1;
    mu_layout_row(ui, 2, (int[]){ 60, 480 }, 0);
    mu_label(ui, "Folder");
    mu_textbox(ui, folder, sizeof folder);

    mu_layout_row(ui, 3, (int[]){ 200, 150, -1 }, 34);
    if (mu_button(ui, "Make the game and play")) {
        char dir[700], err[300];
        a26_project p;
        int ok = name[0] != 0;
        for (char *q = name; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')) ok = 0;
        snprintf(dir, sizeof dir, "%s/%s", folder, name);
        if (!ok) set_status("use letters, digits and _ in the name");
        else if (file_exists(dir)) set_status("there is already a game called %s: choose another name", name);
        else {
            project_defaults(&p, name);
            if (pal) project_set_pal(&p, 1);
            if (maker_create(dir, &opts, &p, err, sizeof err)) set_status("%s", err);
            else { studio_open_project(dir); studio_select("level1"); studio_run_scene(""); }
        }
    }
    if (mu_button(ui, "Surprise me")) {
        srand((unsigned)time(NULL) ^ SDL_GetTicks());
        game = rand() % maker_games();
        int levels = opts.levels, diff = opts.difficulty, two = opts.two, save = opts.save;
        maker_defaults(&opts, game);
        opts.levels = levels; opts.difficulty = diff; opts.two = two; opts.save = save;
        opts.colors = rand() % n;
        opts.seed = (unsigned)(rand() % 9999) + 1;
        char *dst[3] = { opts.hero, opts.enemy, opts.item };
        for (int g = 0; g < 3; g++) {
            int i;
            if (!dst[g][0] || maker_game_get(game)->bats) continue;
            do i = rand() % lib_sprites(); while (lib_sprite_get(i)->group != g);
            snprintf(dst[g], sizeof opts.hero, "%s", lib_sprite_get(i)->name);
        }
        stale = 1;
    }
    mu_label(ui, status_line);
    mu_layout_end_column(ui);

    mu_layout_begin_column(ui);
    if (stale) refresh_preview();
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "This is what you get. Everything can be changed later.");
    char lname[24];
    snprintf(lname, sizeof lname, "level%d", preview_level + 1);
    const asset *lev = find_asset(A_SCENE, lname);
    mu_layout_row(ui, 1, (int[]){ 160 * 3 }, (project.lines - 1) * 2);
    mu_Rect r = mu_layout_next(ui);
    if (lev) scene_draw(&lev->sc, r);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Look at:");
    static const char *const ln[] = { "Level 1", "Level 2", "Level 3", "Level 4", "Level 5" };
    choice(ln, opts.levels, 80, &preview_level);
    mu_layout_row(ui, 1, (int[]){ 200 }, 0);
    if (mu_button(ui, "Another arrangement")) { opts.seed++; stale = 1; }
    mu_layout_end_column(ui);
}

/* ---- the library ---------------------------------------------------------------- */
static asset *lib_target;
static int lib_open;

void library_open(asset *a) { lib_target = a; lib_open = 1; }

/* Sprite name of the library as an asset of the project, created if needed. */
static int need_sprite(const char *name)
{
    char path[1300];
    if (find_asset(A_SPRITE, name)) return 0;
    if (lib_write("sprite", name, name, 0, project_dir)) return -1;
    snprintf(path, sizeof path, "%s/assets/%s.json", project_dir, name);
    return studio_add_asset(path);
}

void library_window(void)
{
    static const char *const groups[] = { "Heroes", "Enemies", "Items", "Others", "Bats" };
    if (!lib_open || !lib_target) return;
    if (!popup("Library", mu_rect(748, 300, 520, 330))) { lib_open = 0; return; }
    if (!mu_get_current_container(ui)->open) { lib_open = 0; mu_end_window(ui); return; }
    int scene = lib_target->kind == A_SCENE, picked = -1;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, scene ? "Click a sprite to put it in the scene." : "Click a sprite to use it here (replaces the drawing).");
    for (int g = 0; g < LIB_GROUPS; g++) {
        int k = 0, w[12];
        for (int i = 0; i < 12; i++) w[i] = 37;
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, groups[g]);
        for (int i = 0; i < lib_sprites(); i++) {
            if (lib_sprite_get(i)->group != g) continue;
            if (k++ % 12 == 0) mu_layout_row(ui, 12, w, 30);
            if (thumbnail(i, 0)) picked = i;
        }
    }
    mu_end_window(ui);
    if (picked < 0) return;
    const lib_sprite *s = lib_sprite_get(picked);
    if (scene) {
        /* appending an asset does not move the others: lib_target stays valid */
        if (need_sprite(s->name)) { set_status("cannot add %s", s->name); return; }
        scene_add_from_library(lib_target, s->name, s->group);
    } else {
        lib_target->height = s->height;
        lib_target->frames = s->frames;
        lib_target->frame_sel = 0;
        memset(lib_target->gfx, 0, sizeof lib_target->gfx);
        for (int f = 0; f < s->frames; f++)
            for (int y = 0; y < s->height; y++)
                for (int x = 0; x < 8; x++)
                    if (lib_sprite_bit(s, f, x, y)) lib_target->gfx[f][y] |= (uint8_t)(0x80 >> x);
        for (int y = 0; y < s->height; y++) lib_target->color[y] = s->color[y >= s->height / 2];
        lib_target->dirty = 1;
        lib_open = 0;
    }
}

/* A row of buttons with the ready-made sounds or songs. */
void library_row(asset *a)
{
    int song = a->kind == A_SONG, n = song ? lib_songs() : lib_sounds(), w[9];
    for (int i = 0; i < 9; i++) w[i] = i ? 92 : 70;
    for (int i = 0; i < n; i++) {
        if (i % 8 == 0) { mu_layout_row(ui, 9, w, 0); mu_label(ui, i ? "" : "Library"); }
        const char *name = song ? lib_song_get(i)->name : lib_sound_get(i)->name;
        if (!mu_button(ui, name)) continue;
        char path[1300], keep[1200];
        snprintf(keep, sizeof keep, "%s", a->path);
        if (lib_write(song ? "song" : "sfx", name, a->name, 0, project_dir)) { set_status("cannot write %s", a->name); continue; }
        snprintf(path, sizeof path, "%s/assets/%s.json", project_dir, a->name);
        if (!asset_load(a, path) && song) snd_play_song(a);
        else if (!song) snd_play_sfx((const uint8_t (*)[3])a->sfx, a->nsfx);
        snprintf(a->path, sizeof a->path, "%s", keep);
        set_status("%s: %s", name, song ? lib_song_get(i)->desc : lib_sound_get(i)->desc);
    }
}
