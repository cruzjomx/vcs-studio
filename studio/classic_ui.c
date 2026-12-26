/*
 * classic_ui.c - the start menu, which asks for the kind of cartridge, and
 * the page that makes games for plain cartridges (VCS Studio Classic).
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
#include "a26emu.h"
#include "classic_maker.h"
#include "library.h"

static const char *const carts[] = { "4k", "8k", "16k", "32k" };
static int cart_sel, superchip;                 /* the choice of the start menu */

/* ---- start menu ------------------------------------------------------------ */
static void cell(const char *title, const char *text)
{
    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    if (title) mu_label(ui, title);
    mu_text(ui, text);
    mu_layout_end_column(ui);
}

void start_menu(void)
{
    static const struct { const char *button, *ram, *code, *why; } kinds[] = {
        { "4K", "128 bytes", "Nothing to do: there is one bank.",
          "The cartridge of the first games. Small, and the easiest one to understand: start here to learn." },
        { "8K  (F8)", "128 bytes, or 256 with Superchip", "Write bank1 before a function or a table.",
          "Room for more drawings, songs and levels." },
        { "16K  (F6)", "128 bytes, or 256 with Superchip", "bank1, bank2 or bank3 before a function or a table.",
          "Adventures of many rooms, long games." },
        { "32K  (F4)", "128 bytes, or 256 with Superchip", "bank1 to bank7 before a function or a table.",
          "The biggest one without an extra processor." },
        { "CDFJ  (32K and ARM)", "2 KB for C and 4 KB for the screen", "Ordinary C: an ARM processor in the cartridge runs it.",
          "Many sprites, a color per line, scenes without code, digital voice. For Harmony, Melody and PlusCart, and Stella." },
    };
    if (!mu_begin_window_ex(ui, "VCS Studio", mu_rect(20, 14, 1240, 772), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "What kind of cartridge are you going to make?");
    mu_layout_row(ui, 4, (int[]){ 220, 260, 330, -1 }, 0);
    mu_label(ui, "");
    mu_label(ui, "RAM");
    mu_label(ui, "In the C code");
    mu_label(ui, "Good for");
    for (int i = 0; i < 5; i++) {
        if (i == 4) {
            mu_layout_row(ui, 2, (int[]){ 480, -1 }, 0);
            mu_checkbox(ui, "With Superchip, 128 more bytes of RAM (8K, 16K and 32K)", &superchip);
            mu_label(ui, "The size and the Superchip can be changed later, in Project settings.");
        }
        if (i == 0 || i == 4) {
            mu_layout_row(ui, 1, (int[]){ -1 }, 0);
            mu_label(ui, i ? "VCS Studio CDFJ: a cartridge with an ARM inside, like the ones of today"
                           : "VCS Studio Classic: the cartridges of the time. They work in any console, flash cartridge and emulator");
        }
        mu_layout_row(ui, 4, (int[]){ 220, 260, 330, -1 }, 58);
        mu_push_id(ui, &i, sizeof i);
        if (mu_button(ui, kinds[i].button)) {
            if (i < 4) { cart_sel = i; if (!i) superchip = 0; start_go(START_CLASSIC); } else start_go(START_CDFJ);
        }
        mu_pop_id(ui);
        cell(NULL, kinds[i].ram);
        cell(NULL, kinds[i].code);
        cell(NULL, kinds[i].why);
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Or go on with a game");
    mu_layout_row(ui, 5, (int[]){ 220, 220, 220, 220, 220 }, 28);
    if (mu_button(ui, "Open a game")) start_go(START_OPEN);
    if (mu_button(ui, "Which one do I need?")) studio_docs("cartridges");
    if (mu_button(ui, "Guide of Classic")) studio_docs("classic");
    if (mu_button(ui, "Guide of CDFJ")) studio_docs("guide");
    if (mu_button(ui, "Watch the video")) studio_docs("video");
    studio_recent(4);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, status_line);
    mu_end_window(ui);
}

/* ---- the Classic page ------------------------------------------------------ */
static maker_options opts;
static int pal, stale = 1, preview_ok;
static char preview_dir[64], preview_size[160];
static uint8_t picture[A26EMU_W * 200];

static void clear_preview(void)
{
    if (preview_dir[0]) run_cmd("rm -rf '%s'", preview_dir);
}

static int setup(a26_project *p, const char *name)
{
    project_defaults(p, name);
    if (pal) project_set_pal(p, 0);
    strcpy(p->cart, carts[cart_sel]);
    p->superchip = superchip;
    return 0;
}

/* The preview is the cartridge itself: made in a temporary folder, built, and
 * played by the emulator for a couple of seconds. */
static void refresh_preview(void)
{
    char err[256], path[200];
    a26_project p;
    size_t n;
    stale = 0;
    preview_ok = 0;
    if (!preview_dir[0]) {
        snprintf(preview_dir, sizeof preview_dir, "/tmp/vcs-classic-XXXXXX");
        if (!mkdtemp(preview_dir)) { preview_dir[0] = 0; return; }
        atexit(clear_preview);
    }
    run_cmd("rm -rf '%s'/*", preview_dir);
    setup(&p, "preview");
    char tpl[2300];
    studio_templates(tpl, sizeof tpl);
    if (classic_make(preview_dir, tpl, &opts, &p, err, sizeof err)) { set_status("%s", err); return; }
    if (run_cmd("cd '%s' && a26 build > log 2>&1", preview_dir)) { set_status("the preview did not build: a26 doctor tells what is missing"); return; }
    snprintf(path, sizeof path, "%s/build/preview.bin", preview_dir);
    unsigned char *rom = (unsigned char *)file_read(path, &n);
    if (!rom || a26emu_load(rom, n)) { free(rom); return; }
    free(rom);
    a26emu_set_pal(pal);
    a26emu_avox(0);
    for (int f = 0; f < 130; f++) {
        a26emu_input(0xFF, f > 40 && f < 44, 0, 0x0B);
        a26emu_frame();
    }
    /* the picture starts where the score zone does: 200 lines after VBLANK */
    memcpy(picture, a26emu_framebuffer() + (pal ? 58 : 35) * A26EMU_W, sizeof picture);
    snprintf(path, sizeof path, "%s/build/make.log", preview_dir);
    char *log = file_read(path, NULL);
    int free_rom = 0, bank, b, ram = 0;
    for (char *l = log ? strtok(log, "\n") : NULL; l; l = strtok(NULL, "\n")) {
        if (sscanf(l, " %d bytes free in bank %d", &b, &bank) == 2) free_rom += b;
        sscanf(l, "Atari 2600 zeropage RAM usage: %d", &ram);
    }
    free(log);
    snprintf(preview_size, sizeof preview_size, "%zuK%s: %d.%d KB of ROM and %d bytes of RAM left", n / 1024,
             a26emu_superchip() ? " with Superchip" : "", free_rom / 1024, free_rom % 1024 * 10 / 1024, 128 - ram - 14);
    preview_ok = 1;
}

static void draw_picture(mu_Rect r)
{
    mu_draw_rect(ui, r, mu_color(0, 0, 0, 255));
    if (!preview_ok) return;
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < A26EMU_W;) {
            uint8_t c = picture[y * A26EMU_W + x];
            int n = 1;
            while (x + n < A26EMU_W && picture[y * A26EMU_W + x + n] == c) n++;
            if (c) draw_atari_color(mu_rect(r.x + x * 3, r.y + y * 2, n * 3, 2), c);
            x += n;
        }
}

void classic_page(void)
{
    static char name[48] = "mygame", folder[512];
    static int game = -1, named;
    static const char *const sizes[] = { "4K", "8K (F8)", "16K (F6)", "32K (F4)" }, *const arenas[] = { "Arena 1", "Arena 2", "Arena 3" };
    const char *labels[12];
    static int last_cart = -1, last_sc;
    if (!folder[0]) { const char *h = getenv("HOME"); snprintf(folder, sizeof folder, "%s/a26-games", h ? h : "."); }
    if (game < 0) { game = 1; classic_defaults(&opts, 1); }
    const classic_game *g = classic_game_get(game);

    mu_layout_row(ui, 2, (int[]){ 690, -1 }, -1);
    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "1. The cartridge");
    choice(sizes, 4, 92, &cart_sel);
    if (cart_sel) {
        mu_layout_row(ui, 1, (int[]){ 480 }, 0);
        mu_checkbox(ui, "Superchip: 128 more bytes of RAM", &superchip);
    } else {
        superchip = 0;
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "128 bytes of RAM. The Superchip needs 8K or more.");
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "2. What kind of game?");
    for (int i = 0; i < classic_games(); i++) labels[i] = classic_game_get(i)->label;
    if (choice(labels, classic_games(), 92, &game)) {
        maker_options old = opts;
        classic_defaults(&opts, game);
        opts.levels = old.levels; opts.difficulty = old.difficulty; opts.colors = old.colors; opts.save = old.save;
        if (named) memcpy(opts.title, old.title, sizeof opts.title);
        g = classic_game_get(game);
        stale = 1;
    }
    /* a game that needs more takes it */
    if (4 << cart_sel < g->min_kb) { cart_sel = 1; set_status("%s needs 8K or more", g->label); }
    if (g->superchip && !superchip) { superchip = 1; set_status("%s needs the Superchip", g->label); }
    if (cart_sel != last_cart || superchip != last_sc) { last_cart = cart_sel; last_sc = superchip; stale = 1; }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, g->desc);

    mu_label(ui, "3. Who is in it?");
    int bats = g->paddles ? 1 << LIB_BAT : 0;               /* the games with a ball */
    stale |= sprite_choice(!strcmp(g->name, "bricks") ? "Bat" : "Hero", 1 << LIB_HERO | bats, g->max_rows, opts.hero, sizeof opts.hero);
    if (g->enemy) stale |= sprite_choice(!strcmp(g->name, "duel") ? "Rival" : "Enemy", bats ? 1 << LIB_HERO | bats : 1 << LIB_ENEMY, g->max_rows, opts.enemy, sizeof opts.enemy);
    if (g->item) stale |= sprite_choice(!strcmp(g->name, "race") ? "Beside" : "Item", 1 << LIB_ITEM | (g->max_rows == 10 || !strcmp(g->name, "quest") ? 1 << LIB_OTHER : 0), g->max_rows, opts.item, sizeof opts.item);

    int n = 0;
    while (maker_colors[n]) n++;
    if (g->makes) {
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "4. How does it look, sound and play?");
        stale |= choice(maker_colors, n, 92, &opts.colors);
        labels[0] = "no music";
        int song = 0;
        for (int i = 0; i < lib_songs(); i++) {
            labels[i + 1] = lib_song_get(i)->name;
            if (!strcmp(opts.song, labels[i + 1])) song = i + 1;
        }
        if (choice(labels, lib_songs() + 1, 92, &song)) { snprintf(opts.song, sizeof opts.song, "%s", song ? labels[song] : ""); stale = 1; }
        int arena = opts.levels - 1;
        if (choice(arenas, 3, 92, &arena)) { opts.levels = arena + 1; stale = 1; }
        stale |= choice(maker_difficulties, 3, 92, &opts.difficulty);
        if (!strcmp(g->name, "quest")) {
            int map = (int)opts.seed;
            mu_layout_row(ui, 3, (int[]){ 60, 90, 300 }, 0);
            mu_label(ui, "Map");
            char lbl[24];
            snprintf(lbl, sizeof lbl, "%d", map);
            mu_label(ui, lbl);
            if (mu_button(ui, "Another map")) { opts.seed = opts.seed % 999 + 1; stale = 1; }
        }
        if (g->paddles) {
            mu_layout_row(ui, 1, (int[]){ 480 }, 0);
            if (mu_checkbox(ui, "With paddles in place of the joystick", &opts.paddles)) stale = 1;
        }
        if (strcmp(g->name, "duel")) {
            mu_layout_row(ui, 1, (int[]){ 480 }, 0);
            if (mu_checkbox(ui, "Keep the best score (AtariVox, SaveKey)", &opts.save)) stale = 1;
        }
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
    mu_label(ui, g->makes ? "On the title" : "");
    if (!g->makes) mu_label(ui, "");
    else if (mu_textbox(ui, opts.title, 7) & MU_RES_CHANGE) {
        for (char *q = opts.title; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        named = 1;
    }
    if (mu_checkbox(ui, "PAL TV (Europe)", &pal)) stale = 1;
    mu_layout_row(ui, 2, (int[]){ 60, 480 }, 0);
    mu_label(ui, "Folder");
    mu_textbox(ui, folder, sizeof folder);

    mu_layout_row(ui, 3, (int[]){ 200, 150, -1 }, 34);
    if (mu_button(ui, "Make the game and play")) {
        char dir[700], err[300], tpl[2300];
        a26_project p;
        int ok = name[0] != 0;
        for (char *q = name; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')) ok = 0;
        snprintf(dir, sizeof dir, "%s/%s", folder, name);
        studio_templates(tpl, sizeof tpl);
        setup(&p, name);
        if (!ok) set_status("use letters, digits and _ in the name");
        else if (file_exists(dir)) set_status("there is already a game called %s: choose another name", name);
        else {
            dir_make(folder);
            if (classic_make(dir, tpl, &opts, &p, err, sizeof err)) set_status("%s", err);
            else { studio_open_project(dir); studio_run_scene(""); }
        }
    }
    if (mu_button(ui, "Surprise me")) {
        srand((unsigned)time(NULL) ^ SDL_GetTicks());
        int diff = opts.difficulty, save = opts.save;
        game = 1 + rand() % (classic_games() - 1);
        classic_defaults(&opts, game);
        opts.difficulty = diff; opts.save = save;
        opts.colors = rand() % n;
        opts.levels = 1 + rand() % 3;
        opts.seed = 1 + (unsigned)rand() % 999;
        char *dst[3] = { opts.hero, opts.enemy, opts.item };
        for (int k = 0; k < 3; k++) {
            int i;
            if (!dst[k][0] || !strcmp(dst[k], "paddle") || !strcmp(dst[k], "bat-wide")) continue;
            do i = rand() % lib_sprites(); while (lib_sprite_get(i)->group != k || (classic_game_get(game)->max_rows && lib_sprite_get(i)->height > classic_game_get(game)->max_rows));
            snprintf(dst[k], sizeof opts.hero, "%s", lib_sprite_get(i)->name);
        }
        stale = 1;
    }
    mu_label(ui, status_line);
    mu_layout_end_column(ui);

    mu_layout_begin_column(ui);
    /* not while a mouse button is down: building takes a moment */
    if (stale && !ui->mouse_down) refresh_preview();
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "The real cartridge, two seconds after pressing the button:");
    mu_layout_row(ui, 1, (int[]){ A26EMU_W * 3 }, 400);
    draw_picture(mu_layout_next(ui));
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, preview_ok ? preview_size : "");
    mu_text(ui, "The game is a C program of about a hundred lines, with its drawings, sounds and playfields. "
                "Everything can be changed here afterwards: the numbers are in src/options.h.");
    mu_layout_end_column(ui);
}
