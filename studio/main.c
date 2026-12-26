/*
 * main.c - VCS Studio: window, UI backend (microui on SDL2 + SDL_ttf),
 * project panel and build actions.
 *
 *   vcs-studio [project-dir]          open a project (default: current dir)
 *   vcs-studio --play rom.bin         built-in player only
 *   vcs-studio --screenshot out.bmp [--select asset]   render and exit (tests)
 *
 * Source files open in $VISUAL/$EDITOR (or the desktop default); build
 * errors in the log can be clicked to jump there.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <SDL_ttf.h>
#include "studio.h"
#include "a26emu.h"

mu_Context *ui;
SDL_Renderer *ren;
a26_project project;
char project_dir[1024] = ".";
char status_line[256];

static SDL_Window *win;
static TTF_Font *font, *mono;
static asset assets[128];
static int nassets, current = -1;
static char sources[64][256];
static int nsources;
static char build_log[16384];
static char new_name[64];
static int show_log, show_about, show_settings, show_export, have_project;
void start_go(int p);
static int page;                               /* of the start screen: START_ */
SDL_Texture *player_texture(void);
int code_open(const char *rel, int line);
int code_is_open(void);
int code_save(void);
int code_dirty(void);
void code_close(void);
void code_panel(int *close);
int code_key(SDL_Event *e);
int code_focused(void);
const char *code_file(void);
void code_set_errors(const char *log);


void set_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(status_line, sizeof status_line, fmt, ap);
    va_end(ap);
}

const uint32_t *ntsc_palette_rgb(void) { return a26emu_palette(); }

void draw_atari_color(mu_Rect r, uint8_t c)
{
    uint32_t rgb = a26emu_palette()[c >> 1];
    mu_draw_rect(ui, r, mu_color((int)(rgb >> 16) & 255, (int)(rgb >> 8) & 255, (int)rgb & 255, 255));
}

/* ---- text rendering with a small texture cache ---------------------------- */
typedef struct { char s[128]; uint32_t rgba; mu_Font font; SDL_Texture *t; int w, h; unsigned used; } text_entry;
static text_entry cache[256];
static unsigned frame_no;

static TTF_Font *font_of(mu_Font f) { return f == (mu_Font)1 && mono ? mono : font; }

static text_entry *text_get(const char *s, mu_Color c, mu_Font fnt)
{
    uint32_t rgba = (uint32_t)c.r << 24 | (uint32_t)c.g << 16 | (uint32_t)c.b << 8 | c.a;
    unsigned h = 5381;
    for (const char *p = s; *p; p++) h = h * 33 + (unsigned char)*p;
    h ^= rgba;
    h ^= fnt == (mu_Font)1 ? 0x9E3779B9u : 0;
    text_entry *e = &cache[h & 255];
    if (e->t && e->rgba == rgba && e->font == fnt && !strncmp(e->s, s, sizeof e->s - 1)) { e->used = frame_no; return e; }
    if (e->t) SDL_DestroyTexture(e->t);
    snprintf(e->s, sizeof e->s, "%s", s);
    e->rgba = rgba;
    e->font = fnt;
    SDL_Surface *surf = TTF_RenderUTF8_Blended(font_of(fnt), *s ? s : " ", (SDL_Color){ c.r, c.g, c.b, c.a });
    e->t = surf ? SDL_CreateTextureFromSurface(ren, surf) : NULL;
    e->w = surf ? surf->w : 0;
    e->h = surf ? surf->h : 0;
    if (surf) SDL_FreeSurface(surf);
    e->used = frame_no;
    return e;
}

static int text_width(mu_Font f, const char *s, int len)
{
    char buf[256];
    int w = 0;
    if (len < 0) len = (int)strlen(s);
    if (len > 255) len = 255;
    memcpy(buf, s, (size_t)len);
    buf[len] = 0;
    TTF_SizeUTF8(font_of(f), buf, &w, NULL);
    return w;
}

static int text_height(mu_Font f) { return TTF_FontHeight(font_of(f)); }

static void render_ui(void)
{
    mu_Command *cmd = NULL;
    SDL_SetRenderDrawColor(ren, 34, 36, 42, 255);
    SDL_RenderClear(ren);
    while (mu_next_command(ui, &cmd)) {
        switch (cmd->type) {
        case MU_COMMAND_RECT: {
            mu_Color c = cmd->rect.color;
            SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
            SDL_RenderFillRect(ren, &(SDL_Rect){ cmd->rect.rect.x, cmd->rect.rect.y, cmd->rect.rect.w, cmd->rect.rect.h });
            break;
        }
        case MU_COMMAND_TEXT: {
            text_entry *e = text_get(cmd->text.str, cmd->text.color, cmd->text.font);
            if (e->t) SDL_RenderCopy(ren, e->t, NULL, &(SDL_Rect){ cmd->text.pos.x, cmd->text.pos.y, e->w, e->h });
            break;
        }
        case MU_COMMAND_ICON: {
            mu_Rect r = cmd->icon.rect;
            if (cmd->icon.id == -1) {
                if (player_texture()) SDL_RenderCopy(ren, player_texture(), NULL, &(SDL_Rect){ r.x, r.y, r.w, r.h });
                break;
            }
            static const char *glyph[] = { "", "x", "v", ">", "v" };
            const char *g = cmd->icon.id < 5 ? glyph[cmd->icon.id] : "?";
            text_entry *e = text_get(g, cmd->icon.color, NULL);
            if (e->t) SDL_RenderCopy(ren, e->t, NULL, &(SDL_Rect){ r.x + (r.w - e->w) / 2, r.y + (r.h - e->h) / 2, e->w, e->h });
            break;
        }
        case MU_COMMAND_CLIP:
            SDL_RenderSetClipRect(ren, &(SDL_Rect){ cmd->clip.rect.x, cmd->clip.rect.y, cmd->clip.rect.w, cmd->clip.rect.h });
            break;
        }
    }
    SDL_RenderSetClipRect(ren, NULL);
}

/* A window that comes and goes: opens again after its x was used, and in
 * front of the others. */
int popup(const char *title, mu_Rect rect)
{
    static struct { const char *title; unsigned first, last; } seen[8];
    int i = 0;
    while (i < 7 && seen[i].title && strcmp(seen[i].title, title)) i++;
    if (!seen[i].title || frame_no > seen[i].last + 1) seen[i].first = frame_no;
    seen[i].title = title;
    seen[i].last = frame_no;
    mu_Container *c = mu_get_container(ui, title);
    c->open = 1;
    if (frame_no < seen[i].first + 3) mu_bring_to_front(ui, c);
    return mu_begin_window_ex(ui, title, rect, 0);
}

/* ---- project ----------------------------------------------------------------- */
static int cmp_asset(const void *a, const void *b)
{
    const asset *x = a, *y = b;
    return x->kind != y->kind ? x->kind - y->kind : strcmp(x->name, y->name);
}

static void scan_project(void)
{
    char path[1300], err[256];
    DIR *d;
    struct dirent *e;
    snprintf(path, sizeof path, "%s/project.toml", project_dir);
    if (project_load(path, &project, err, sizeof err)) set_status("%s", err);
    nassets = 0;
    snprintf(path, sizeof path, "%s/assets", project_dir);
    if ((d = opendir(path))) {
        while ((e = readdir(d)) && nassets < 128) {
            size_t n = strlen(e->d_name);
            if (n < 6 || strcmp(e->d_name + n - 5, ".json")) continue;
            snprintf(path, sizeof path, "%s/assets/%s", project_dir, e->d_name);
            if (!asset_load(&assets[nassets], path)) nassets++;
        }
        closedir(d);
    }
    qsort(assets, (size_t)nassets, sizeof *assets, cmp_asset);
    nsources = 0;
    snprintf(path, sizeof path, "%s/src", project_dir);
    if ((d = opendir(path))) {
        while ((e = readdir(d)) && nsources < 64)
            if (e->d_name[0] != '.') snprintf(sources[nsources++], sizeof sources[0], "%s", e->d_name);
        closedir(d);
    }
    current = -1;
}

static int run_a26(const char *args)
{
    int rc = 1;
    char cmd[1600];
    snprintf(cmd, sizeof cmd, "cd '%s' && a26 %s 2>&1", project_dir, args);
    FILE *p = popen(cmd, "r");
    size_t n = 0;
    build_log[0] = 0;
    if (p) {
        n = fread(build_log, 1, sizeof build_log - 1, p);
        build_log[n] = 0;
        rc = pclose(p);
        set_status("a26 %s: %s", args, rc ? "failed (see the log)" : "ok");
        code_set_errors(build_log);
        if (rc) show_log = 1;
    }
    return rc;
}


static void save_all(void)
{
    for (int i = 0; i < nassets; i++) if (assets[i].dirty) asset_save(&assets[i]);
    if (code_dirty()) code_save();
}

static void open_source(const char *file, int line)
{
    const char *ed = getenv("VISUAL") ? getenv("VISUAL") : getenv("EDITOR");
    char cmd[1600];
    if (ed && line > 0) snprintf(cmd, sizeof cmd, "%s +%d '%s/%s' &", ed, line, project_dir, file);
    else if (ed) snprintf(cmd, sizeof cmd, "%s '%s/%s' &", ed, project_dir, file);
    else snprintf(cmd, sizeof cmd, "xdg-open '%s/%s' > /dev/null 2>&1 &", project_dir, file);
    if (system(cmd) == -1) set_status("cannot start an editor");
}

asset *find_asset(int kind, const char *name)
{
    for (int i = 0; name && *name && i < nassets; i++)
        if (assets[i].kind == kind && !strcmp(assets[i].name, name)) return &assets[i];
    return NULL;
}

int asset_names(int kind, const char **names, int max)
{
    int n = 0;
    for (int i = 0; i < nassets && n < max; i++) if (assets[i].kind == kind) names[n++] = assets[i].name;
    return n;
}

void studio_run_scene(const char *scene)
{
    char args[200], rom[1400];
    save_all();
    if (scene[0]) snprintf(args, sizeof args, "build --scene '%.150s'", scene);
    else snprintf(args, sizeof args, "build");
    int failed = run_a26(args);
    snprintf(rom, sizeof rom, "%s/build/%s.bin", project_dir, project.name);
    if (!failed) player_open(rom);
}

asset *scene_other(int i)
{
    for (int k = 0; k < nassets; k++) if (assets[k].kind == A_SCENE && i-- == 0) return &assets[k];
    return NULL;
}

int studio_add_asset(const char *path)
{
    if (nassets >= 128 || asset_load(&assets[nassets], path)) return -1;
    nassets++;
    return 0;
}

void studio_select(const char *name)
{
    for (int i = 0; i < nassets; i++) if (!strcmp(assets[i].name, name)) { current = i; code_close(); }
}

void studio_load_preview(const char *dir)
{
    char keep[sizeof status_line];
    snprintf(keep, sizeof keep, "%s", status_line);
    snprintf(project_dir, sizeof project_dir, "%s", dir);
    scan_project();
    a26emu_set_pal(!strcmp(project.standard, "PAL"));
    snprintf(status_line, sizeof status_line, "%s", keep);
}

/* ---- undo: a copy of the open asset each time an edit ends -------------------- */
#define UNDO 32
static asset undo_ring[UNDO], undo_last;
static int undo_n, undo_at, undo_for = -1;     /* entries, position (redo above it), asset */

/* selections are not edits */
static int same_asset(const asset *a, const asset *b)
{
    static asset x, y;
    x = *a; y = *b;
    x.dirty = y.dirty = x.frame_sel = y.frame_sel = x.pat_sel = y.pat_sel = x.sc.sel = y.sc.sel = 0;
    return !memcmp(&x, &y, sizeof x);
}

static void undo_track(void)
{
    if (current < 0) { undo_for = -1; return; }
    if (undo_for != current) { undo_for = current; undo_n = undo_at = 0; undo_last = assets[current]; return; }
    if (ui->mouse_down || same_asset(&assets[current], &undo_last)) return;
    undo_n = undo_at;
    if (undo_n == UNDO) { memmove(undo_ring, undo_ring + 1, sizeof undo_ring[0] * (UNDO - 1)); undo_n--; }
    undo_ring[undo_n++] = undo_last;
    undo_at = undo_n;
    undo_last = assets[current];
}

static void undo_go(int back)
{
    if (current < 0 || undo_for != current || (back ? undo_at == 0 : undo_at == undo_n)) { set_status(back ? "nothing to undo" : "nothing to redo"); return; }
    /* swap the live copy with the entry, so the way back is there too */
    static asset t;
    if (!back) undo_at++;
    asset *e = &undo_ring[undo_at - 1];
    t = assets[current];
    assets[current] = *e;
    *e = t;
    if (back) undo_at--;
    assets[current].dirty = 1;
    undo_last = assets[current];
    set_status(back ? "undone" : "done again");
}

/* ---- the cartridge file --------------------------------------------------------- */
static void export_window(void)
{
    static char path[512], made[640];
    if (!show_export) { made[0] = path[0] = 0; return; }
    if (!path[0]) { const char *h = getenv("HOME"); snprintf(path, sizeof path, "%s/%s.bin", h ? h : ".", project.name); }
    if (!popup("Save the .bin", mu_rect(380, 200, 560, 210))) return;
    if (!mu_get_current_container(ui)->open) { show_export = 0; mu_end_window(ui); return; }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "The .bin is the cartridge: it plays in Stella and in Harmony or PlusCart.");
    mu_label(ui, "Save it as");
    mu_textbox(ui, path, sizeof path);
    mu_layout_row(ui, 3, (int[]){ 150, 220, 100 }, 0);
    if (mu_button(ui, "Save .bin")) {
        if (strchr(path, '\'') || !path[0]) set_status("the file name cannot have quotes");
        else {
            char args[700];
            snprintf(args, sizeof args, "export '%s'", path);
            save_all();
            snprintf(made, sizeof made, run_a26(args) ? "It did not build: see the log." : "Saved: %s", path);
        }
    }
    if (mu_button(ui, "Copy to a cartridge SD card")) {
        save_all();
        snprintf(made, sizeof made, "%s", run_a26("flash") ? "No SD card found: see the log." : "Copied to the SD card.");
    }
    if (mu_button(ui, "Close")) show_export = 0;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, made);
    mu_end_window(ui);
}

/* The game in its own window (a26-player). One is enough: it starts again
 * by itself when a build changes the ROM. */
/* The guide in the browser, the video in the player of the desktop */
static void open_docs(const char *what)
{
    char path[2400];
    if (!docs_open(what, path, sizeof path)) set_status("opening %s", path);
    else if (file_exists(path)) set_status("cannot open it from here: the file is %s", path);
    else set_status("%s is not installed", path);
}

static void play_window(void)
{
    static pid_t pid;
    static char of[1024];
    char rom[1400];
    save_all();
    if (run_a26("build")) return;
    if (pid > 0 && !strcmp(of, project_dir) && waitpid(pid, NULL, WNOHANG) == 0) { set_status("the open player starts the new build"); return; }
    snprintf(rom, sizeof rom, "%s/build/%s.bin", project_dir, project.name);
    snprintf(of, sizeof of, "%s", project_dir);
    pid = fork();
    if (pid == 0) {
        setsid();
        execlp("a26-player", "a26-player", rom, (char *)NULL);
        _exit(127);
    }
    set_status(pid > 0 ? "playing in its own window" : "cannot start the player");
}

static void project_window(void)
{
    static const char *kinds[] = { "Sprites", "Playfields", "Sound effects", "Songs", "AtariVox phrases", "Logos", "Scenes", "Texts" };
    int classic = project_classic(&project);
    if (!mu_begin_window_ex(ui, "Project", mu_rect(10, 10, 270, 780), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    char title[160];
    if (classic) snprintf(title, sizeof title, "%.64s  (%s, %dK%s)", project.name, project.standard, classic, project.superchip ? " + Superchip" : "");
    else snprintf(title, sizeof title, "%.64s  (%s, %d lines%s)", project.name, project.standard, project.lines, project.avox ? ", AtariVox" : "");
    mu_label(ui, title);
    mu_layout_row(ui, 3, (int[]){ 78, 78, 78 }, 0);
    if (mu_button(ui, "Build")) { save_all(); run_a26("build"); }
    if (mu_button(ui, "Run")) {
        char rom[1400];
        save_all();
        run_a26("build");
        snprintf(rom, sizeof rom, "%s/build/%s.bin", project_dir, project.name);
        player_open(rom);
    }
    if (mu_button(ui, "Check")) { save_all(); run_a26("check"); show_log = 1; }
    if (classic) { if (mu_button(ui, "SD card")) { save_all(); run_a26("flash"); show_log = 1; } }
    else if (mu_button(ui, "Profile")) { save_all(); run_a26("profile"); show_log = 1; }
    if (mu_button(ui, "Stella")) { save_all(); run_a26("build"); char c[1400]; snprintf(c, sizeof c, "cd '%s' && a26 run > /dev/null 2>&1 &", project_dir); if (system(c) == -1) set_status("cannot start a26"); }
    if (mu_button(ui, "Log")) show_log = !show_log;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    if (mu_button(ui, "Play in a window")) play_window();
    if (mu_button(ui, "Save the .bin...")) show_export = 1;
    if (mu_button(ui, "Project settings")) show_settings = 1;
    mu_layout_row(ui, 2, (int[]){ 118, 118 }, 0);
    if (mu_button(ui, "Undo")) undo_go(1);
    if (mu_button(ui, "Redo")) undo_go(0);
    if (mu_button(ui, "Guide")) open_docs(classic ? "classic" : "guide");
    if (classic) { if (mu_button(ui, "Functions")) open_docs("classic-reference"); }
    else if (mu_button(ui, "Video")) open_docs("video");
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    if (mu_button(ui, "Start menu")) {
        save_all();
        code_close();
        snd_stop();
        player_close();
        have_project = 0;
        show_log = show_settings = show_export = 0;
        current = -1;
        start_go(START_MENU);
    }

    /* scenes first; kinds without assets are left out */
    for (int o = 0; o < A_SOURCE; o++) {
        int k = o == 0 ? A_SCENE : o <= A_SCENE ? o - 1 : o, any = 0;
        for (int i = 0; i < nassets; i++) any |= assets[i].kind == k;
        if (!any) continue;
        if (mu_header_ex(ui, kinds[k], MU_OPT_EXPANDED)) {
            mu_layout_row(ui, 1, (int[]){ -1 }, 0);
            for (int i = 0; i < nassets; i++) {
                if (assets[i].kind != k) continue;
                char lbl[80];
                snprintf(lbl, sizeof lbl, "%s%s%s", i == current ? "> " : "", assets[i].name, assets[i].dirty ? " *" : "");
                if (mu_button_ex(ui, lbl, 0, 0)) { current = i; snd_stop(); code_close(); }
            }
        }
    }
    if (mu_header_ex(ui, "Code", MU_OPT_EXPANDED)) {
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        for (int i = 0; i < nsources; i++)
            if (mu_button_ex(ui, sources[i], 0, 0)) {
                char f[300];
                snprintf(f, sizeof f, "src/%.250s", sources[i]);
                if (code_dirty()) code_save();
                if (!code_open(f, 0)) current = -1;
            }
        if (!nsources) {
            mu_label(ui, "None: the scenes are the game.");
            if (mu_button_ex(ui, "Add C code", 0, 0)) {
                static const char starter[] =
                    "/*\n * game.c - code for a game made of scenes.\n */\n#include \"assets.h\"\n\n"
                    "void on_vblank(void)\n{\n    scene_run();                /* the scenes play the game */\n}\n\n"
                    "/* Called when something happens in a scene. Return 1 to replace what\n * the engine does, 0 to let it go on. */\n"
                    "int on_scene_event(int event, a26_actor *a, a26_actor *b)\n{\n    (void)a;\n    (void)b;\n    if (event == EV_PICKUP) scene_add_score(5);\n    return 0;\n}\n";
                char f[1200];
                snprintf(f, sizeof f, "%s/src", project_dir);
                dir_make(f);
                snprintf(f, sizeof f, "%s/src/game.c", project_dir);
                if (!file_write(f, starter, sizeof starter - 1)) { snprintf(sources[nsources++], sizeof sources[0], "game.c"); if (!code_open("src/game.c", 0)) current = -1; }
            }
        }
        if (code_is_open() && mu_button_ex(ui, "Open in external editor", 0, 0)) {
            code_save();
            open_source(code_file(), 0);
        }
    }
    if (mu_header_ex(ui, "New asset", 0)) {
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_textbox(ui, new_name, sizeof new_name);
        mu_layout_row(ui, 3, (int[]){ 78, 78, 78 }, 0);
        static const char *btn[] = { "Sprite", "Playfield", "SFX", "Song", "Phrase", "Logo", "Scene", "Text" };
        for (int k = 0; k < A_SOURCE; k++)
            if ((classic ? k != A_LOGO && k != A_SCENE : k != A_TEXT) && mu_button(ui, btn[k]) && new_name[0] && nassets < 128) {
                asset_new(&assets[nassets], k, new_name);
                current = nassets++;
                new_name[0] = 0;
            }
    }
    mu_layout_row(ui, 2, (int[]){ 118, 118 }, 0);
    if (mu_button(ui, "Save all")) save_all();
    if (mu_button(ui, "About")) show_about = 1;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, status_line);
    mu_end_window(ui);
}

static void editor_window(void)
{
    if (current < 0) {
        int close = 0;
        code_panel(&close);
        if (close) { if (code_dirty()) code_save(); code_close(); }
        return;
    }
    asset *a = &assets[current];
    char title[128];
    static const char *kn[] = { "Sprite", "Playfield", "Sound effect", "Song", "Phrase", "Logo", "Scene", "Text" };
    snprintf(title, sizeof title, "%s: %s", kn[a->kind], a->name);
    if (!mu_begin_window_ex(ui, "Editor", mu_rect(290, 10, 980, 780), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 3, (int[]){ -180, 80, 90 }, 0);
    mu_label(ui, title);
    if (mu_button(ui, "Save")) asset_save(a);
    if (mu_button(ui, "Revert")) { asset_load(a, a->path); }
    switch (a->kind) {
    case A_SPRITE: edit_sprite(a); break;
    case A_PLAYFIELD: edit_playfield(a); break;
    case A_SFX: edit_sfx(a); break;
    case A_SONG: edit_song(a); break;
    case A_PHRASE: edit_phrase(a); break;
    case A_LOGO: edit_logo(a); break;
    case A_SCENE: edit_scene(a); break;
    case A_TEXT: edit_text(a); break;
    }
    mu_end_window(ui);
}

static void log_window(void)
{
    if (!show_log) return;
    if (popup("Build log", mu_rect(300, 520, 960, 260))) {
        if (!mu_get_current_container(ui)->open) { show_log = 0; mu_end_window(ui); return; }
        mu_layout_row(ui, 1, (int[]){ -1 }, -1);
        mu_begin_panel(ui, "log");
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        char *s = build_log;
        while (*s) {
            char line[512];
            size_t n = strcspn(s, "\n");
            snprintf(line, sizeof line, "%.*s", (int)(n < 511 ? n : 511), s);
            /* "src/game.c:42:5: error" -> clickable */
            char file[256];
            int ln;
            if (sscanf(line, "%255[^:]:%d:", file, &ln) == 2 && strstr(file, "src/")) {
                if (mu_button_ex(ui, line, 0, 0)) {
                    if (code_dirty()) code_save();
                    if (!code_open(strstr(file, "src/"), ln)) { current = -1; code_set_errors(build_log); }
                }
            } else {
                mu_label(ui, line);
            }
            s += n;
            if (*s) s++;
        }
        mu_end_panel(ui);
        mu_end_window(ui);
    }
}

/* ---- project settings: every option of project.toml ------------------------ */
static int cycle_str(const char *label, char *val, size_t n, const char *const *opts)
{
    int k = 0;
    while (opts[k] && strcmp(opts[k], val)) k++;
    if (!opts[k]) k = 0;
    char lbl[96];
    snprintf(lbl, sizeof lbl, "%s: %s", label, opts[k]);
    mu_push_id(ui, &val, sizeof val);
    int r = mu_button(ui, lbl);
    mu_pop_id(ui);
    if (r) { k = opts[k + 1] ? k + 1 : 0; snprintf(val, n, "%s", opts[k]); }
    return r;
}

static int settings_num(const char *label, int *v, int lo, int hi)
{
    mu_label(ui, label);
    mu_Real r = (mu_Real)*v;
    mu_push_id(ui, &v, sizeof v);
    int res = mu_number_ex(ui, &r, 1, "%.0f", MU_OPT_ALIGNCENTER);
    mu_pop_id(ui);
    int nv = (int)r < lo ? lo : (int)r > hi ? hi : (int)r;
    if (nv != *v) { *v = nv; return 1; }
    return res & MU_RES_CHANGE;
}

/* Classic: the cartridge, the TV and the AtariVox */
static void classic_settings(a26_project *e)
{
    static const char *const stds[] = { "NTSC", "PAL", NULL }, *const carts[] = { "4k", "8k", "16k", "32k", NULL };
    static const char *const about[] = { "4K, one bank", "8K, F8: bank0 and bank1", "16K, F6: bank0 to bank3", "32K, F4: bank0 to bank7" };
    int kb = project_classic(e);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Cartridge");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    if (cycle_str("Size", e->cart, sizeof e->cart, carts)) { kb = project_classic(e); if (kb == 4) e->superchip = 0; }
    mu_label(ui, about[kb == 4 ? 0 : kb == 8 ? 1 : kb == 16 ? 2 : 3]);
    if (kb > 4) mu_checkbox(ui, "Superchip (128 bytes of RAM)", &e->superchip); else mu_label(ui, "No Superchip in 4K");
    mu_label(ui, e->superchip ? "superchip before a variable" : "");
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "The game starts in bank0. The last bank has the kernel, drawings and sounds.");
    mu_label(ui, "Video");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    cycle_str("TV standard", e->standard, sizeof e->standard, stds);
    mu_label(ui, strcmp(e->standard, "PAL") ? "262 lines, 60 Hz (America, Japan)" : "312 lines, 50 Hz (Europe)");
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Left port");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    {
        static const char *const left[] = { "joystick", "paddles", NULL };
        cycle_str("Controllers", e->controllers, sizeof e->controllers, left);
        mu_label(ui, "for paddle(0) and paddle(1) in the code");
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Right port");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    mu_checkbox(ui, "AtariVox / SaveKey", &e->avox);
    mu_label(ui, "avox_say(), best_save()");
    settings_num("First EEPROM byte", &e->save_base, 0, 0x7FFC);
}

static void settings_window(void)
{
    static a26_project edit;
    static int loaded;
    static const char *const stds[] = { "NTSC", "PAL", NULL }, *const ctrls[] = { "joystick", "paddles", "keypad", NULL },
                      *const drivers[] = { "original", "open", NULL }, *const pfm[] = { "symmetric", "asymmetric", NULL };
    if (!show_settings) { loaded = 0; return; }
    if (!loaded) { edit = project; loaded = 1; }
    if (!popup("Project settings", mu_rect(380, 90, 520, 560))) return;
    if (!mu_get_current_container(ui)->open) { show_settings = 0; mu_end_window(ui); return; }
    if (project_classic(&edit)) classic_settings(&edit);
    else {
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Video");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    if (cycle_str("TV standard", edit.standard, sizeof edit.standard, stds)) { if (!strcmp(edit.standard, "PAL")) project_set_pal(&edit, project_has_scenes(project_dir)); else edit.lines = 192; }
    mu_label(ui, strcmp(edit.standard, "PAL") ? "262 lines, 60 Hz (America, Japan)" : "312 lines, 50 Hz (Europe)");
    settings_num("Visible lines", &edit.lines, 100, strcmp(edit.standard, "PAL") ? 200 : 240);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Kernel (what every scanline can show)");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    mu_checkbox(ui, "Missiles and ball", &edit.missiles);
    mu_checkbox(ui, "Colors on every line", &edit.line_colors);
    settings_num("Sprites per frame", &edit.max_sprites, 1, 48);
    {
        char pm[16];
        snprintf(pm, sizeof pm, "%s", edit.asym ? "asymmetric" : "symmetric");
        if (cycle_str("Playfield", pm, sizeof pm, pfm)) edit.asym = !strcmp(pm, "asymmetric");
        mu_label(ui, edit.asym ? "40 columns, no missiles" : "16 columns, mirrored");
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Controllers and extras");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    cycle_str("Left port", edit.controllers, sizeof edit.controllers, ctrls);
    if (!strcmp(edit.controllers, "paddles")) settings_num("Paddles", &edit.paddles, 1, 2); else mu_label(ui, "");
    mu_checkbox(ui, "AtariVox / SaveKey", &edit.avox);
    mu_label(ui, "");
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Cartridge");
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    cycle_str("CDFJ driver", edit.driver, sizeof edit.driver, drivers);
    {
        char path[1100], err[512];
        extern int driver_resolve(const char *, const char *, char *, size_t, char *, size_t);
        int ok = !driver_resolve(edit.driver, edit.driver_file, path, sizeof path, err, sizeof err);
        mu_label(ui, !strcmp(edit.driver, "open") ? (ok ? "Open CDFJ installed" : "not installed: a26 driver install") : "Collect/Space Hive driver");
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Missiles and line colors are turned off with the asymmetric playfield.");
    }
    mu_layout_row(ui, 2, (int[]){ 240, 240 }, 0);
    if (mu_button(ui, "Save")) {
        char path[1200];
        snprintf(path, sizeof path, "%s/project.toml", project_dir);
        if (project_save(path, &edit)) set_status("cannot write %s", path);
        else { project = edit; set_status("project settings saved"); show_settings = 0; a26emu_set_pal(!strcmp(project.standard, "PAL")); }
    }
    if (mu_button(ui, "Cancel")) show_settings = 0;
    mu_end_window(ui);
}

/* ---- start screen: make a game, start from an example, or open one ---------- */
/* A game that opens shows something at once: the first level, or the code. */
static void show_first(void)
{
    for (int i = 0; i < nassets; i++) if (assets[i].kind == A_SCENE && (current < 0 || (assets[i].sc.start && !assets[current].sc.start))) current = i;
    if (current < 0) {
        char path[1200];
        snprintf(path, sizeof path, "%s/src/game.c", project_dir);
        if (file_exists(path)) code_open("src/game.c", 0);
    }
    set_status("%s", project.name);
}

void studio_open_project(const char *dir)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/project.toml", dir);
    if (!file_exists(path)) { set_status("no project.toml in %s", dir); return; }
    snprintf(project_dir, sizeof project_dir, "%s", dir);
    have_project = 1;
    scan_project();
    a26emu_set_pal(!strcmp(project.standard, "PAL"));
    show_first();
    /* remember it */
    const char *home = getenv("HOME");
    if (home) {
        char rp[1100];
        snprintf(rp, sizeof rp, "%s/.config/vcs-studio", home);
        dir_make(rp);
        snprintf(rp, sizeof rp, "%s/.config/vcs-studio/recent", home);
        char *old = file_read(rp, NULL);
        FILE *f = fopen(rp, "w");
        if (f) {
            fprintf(f, "%s\n", dir);
            for (char *l = old ? strtok(old, "\n") : NULL; l; l = strtok(NULL, "\n")) if (strcmp(l, dir)) fprintf(f, "%s\n", l);
            fclose(f);
        }
        free(old);
    }
}

void start_go(int p) { page = p; status_line[0] = 0; }
void studio_docs(const char *what) { open_docs(what); }

void studio_templates(char *path, size_t n)
{
    const char *e = getenv("A26_TEMPLATES");
    if (e) snprintf(path, n, "%s", e); else snprintf(path, n, "%s/../templates", sdk_root());
}

void studio_recent(int max)
{
    const char *home = getenv("HOME");
    char rp[1100];
    snprintf(rp, sizeof rp, "%s/.config/vcs-studio/recent", home ? home : ".");
    char *rec = file_read(rp, NULL);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    int n = 0;
    for (char *l = rec ? strtok(rec, "\n") : NULL; l && n < max; l = strtok(NULL, "\n")) {
        char lbl[600], toml[1100];
        snprintf(toml, sizeof toml, "%s/project.toml", l);
        if (!file_exists(toml)) continue;                   /* the folder is gone */
        n++;
        snprintf(lbl, sizeof lbl, "recent: %s", l);
        if (mu_button_ex(ui, lbl, 0, 0)) { char d[512]; snprintf(d, sizeof d, "%s", l); free(rec); studio_open_project(d); return; }
    }
    free(rec);
}

static void welcome_window(void)
{
    static const struct { const char *name, *desc; } tpl[] = {
        { "rad", "Maze game made of scenes: no game code, edit it visually" },
        { "collect", "Grab the boxes before time runs out (joystick)" },
        { "shooter", "Waves of enemies, 48-pixel score, speech" },
        { "platformer", "Jumping and ledges" },
        { "pong", "Two paddles, ball, score (paddle controllers)" },
        { "breakout", "Paddle, ball and a wall of bricks" },
        { "racer", "Scrolling road, dodge the traffic" },
        { "blank", "An empty game: a sprite you can move" },
    };
    static const char *const tabs[] = { "Make a game with clicks", "Start from an example", "Open a game" };
    static int sel;
    int tab = page == START_EXAMPLES ? 1 : page == START_OPEN ? 2 : 0;
    static char name[64] = "mygame", folder[512], open_dir[512];
    static int pal;
    if (!folder[0]) { const char *h = getenv("HOME"); snprintf(folder, sizeof folder, "%s/a26-games", h ? h : "."); }
    if (!mu_begin_window_ex(ui, "Welcome to VCS Studio", mu_rect(20, 14, 1240, 772), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Make a game for the Atari 2600: with a few clicks, from an example, or in C.");
    mu_layout_row(ui, 6, (int[]){ 150, 215, 215, 215, 180, 180 }, 28);
    if (mu_button(ui, "< Start menu")) start_go(START_MENU);
    for (int i = 0; i < 3; i++) {
        char lbl[48];
        snprintf(lbl, sizeof lbl, i == tab ? "[ %s ]" : "%s", tabs[i]);
        if (mu_button(ui, lbl)) start_go(START_CDFJ + i);
    }
    if (mu_button(ui, "Read the guide")) open_docs("guide");
    if (mu_button(ui, "Watch the video")) open_docs("video");
    if (tab == 0) maker_page();
    if (tab == 1) {
        mu_layout_row(ui, 2, (int[]){ 120, -1 }, 0);
        mu_label(ui, "Name");
        mu_textbox(ui, name, sizeof name);
        mu_label(ui, "Folder");
        mu_textbox(ui, folder, sizeof folder);
        mu_label(ui, "TV");
        mu_checkbox(ui, "PAL (Europe, 50 Hz); off = NTSC (America, 60 Hz)", &pal);
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "Start from:");
        for (int i = 0; i < (int)(sizeof tpl / sizeof tpl[0]); i++) {
            char lbl[64];
            snprintf(lbl, sizeof lbl, "%s%s", i == sel ? "> " : "", tpl[i].name);
            mu_layout_row(ui, 2, (int[]){ 140, -1 }, 0);
            mu_push_id(ui, &i, sizeof i);
            if (mu_button(ui, lbl)) sel = i;
            mu_pop_id(ui);
            mu_label(ui, tpl[i].desc);
        }
        mu_layout_row(ui, 2, (int[]){ 200, -1 }, 0);
        if (mu_button(ui, "Create game")) {
            char dir[700], cmd[1600];
            int ok = 1;
            for (char *q = name; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')) ok = 0;
            if (!ok || !name[0]) set_status("use letters, digits and _ in the name");
            else {
                dir_make(folder);
                snprintf(dir, sizeof dir, "%s/%s", folder, name);
                snprintf(cmd, sizeof cmd, "a26 new '%s' --template %s %s 2>&1", dir, tpl[sel].name, pal ? "--pal" : "");
                FILE *p = popen(cmd, "r");
                char out[512] = { 0 };
                if (p) { size_t n = fread(out, 1, sizeof out - 1, p); out[n] = 0; }
                if (!p || pclose(p)) set_status("%s", out[0] ? out : "a26 new failed");
                else studio_open_project(dir);
            }
        }
        mu_label(ui, status_line);
    }
    if (tab == 2) {
        mu_layout_row(ui, 2, (int[]){ -110, 100 }, 0);
        mu_textbox(ui, open_dir, sizeof open_dir);
        if (mu_button(ui, "Open")) studio_open_project(open_dir);
        studio_recent(8);
        mu_label(ui, status_line);
    }
    mu_end_window(ui);
}

static void classic_window(void)
{
    if (!mu_begin_window_ex(ui, "VCS Studio Classic", mu_rect(20, 14, 1240, 772), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 5, (int[]){ 150, 180, 180, 180, -1 }, 28);
    if (mu_button(ui, "< Start menu")) start_go(START_MENU);
    if (mu_button(ui, "Open a game")) start_go(START_OPEN);
    if (mu_button(ui, "Read the guide")) open_docs("classic");
    if (mu_button(ui, "All the functions")) open_docs("classic-reference");
    mu_label(ui, "");
    classic_page();
    mu_end_window(ui);
}

static void start_window(void)
{
    if (page == START_MENU) start_menu();
    else if (page == START_CLASSIC) classic_window();
    else welcome_window();
}

static void about_window(void)
{
    if (!show_about) return;
    if (popup("About VCS Studio", mu_rect(420, 260, 440, 190))) {
        if (!mu_get_current_container(ui)->open) { show_about = 0; mu_end_window(ui); return; }
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "VCS Studio " A26_VERSION);
        mu_label(ui, "Atari 2600 development in C: 4K to 32K, CDFJ and AtariVox");
        mu_label(ui, A26_COPYRIGHT);
        mu_label(ui, "cc2600 by Bruno Steux, CDFJ fork by cruzjomx");
        mu_label(ui, "CDFJ driver by Darrell Spice Jr, Chris Walton, Fred Quimby");
        mu_label(ui, "microui by rxi (MIT)");
        mu_end_window(ui);
    }
}

/* ---- main ---------------------------------------------------------------------- */
static const char button_map[256] = { [SDL_BUTTON_LEFT & 0xff] = MU_MOUSE_LEFT, [SDL_BUTTON_RIGHT & 0xff] = MU_MOUSE_RIGHT, [SDL_BUTTON_MIDDLE & 0xff] = MU_MOUSE_MIDDLE };
static const char key_map[256] = {
    [SDLK_LSHIFT & 0xff] = MU_KEY_SHIFT, [SDLK_RSHIFT & 0xff] = MU_KEY_SHIFT, [SDLK_LCTRL & 0xff] = MU_KEY_CTRL,
    [SDLK_RCTRL & 0xff] = MU_KEY_CTRL, [SDLK_LALT & 0xff] = MU_KEY_ALT, [SDLK_RALT & 0xff] = MU_KEY_ALT,
    [SDLK_RETURN & 0xff] = MU_KEY_RETURN, [SDLK_BACKSPACE & 0xff] = MU_KEY_BACKSPACE };

static const char *find_font(void)
{
    static const char *candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; i++)
        if (file_exists(candidates[i])) return candidates[i];
    return NULL;
}

int main(int argc, char **argv)
{
    const char *play = NULL, *shot = NULL, *select = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--play") && i + 1 < argc) play = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--select") && i + 1 < argc) select = argv[++i];
        else if (!strcmp(argv[i], "--debug")) { void player_debug(int); player_debug(1); }
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("usage: vcs-studio [project folder] [options]\n"
                   "  --select name         opens on that asset, on src/file.c, or on \"settings\"\n"
                   "                        without a project: menu, classic, make, examples or open\n"
                   "  --play game.bin       plays a ROM\n"
                   "  --debug               with the debug panel of the player open\n"
                   "  --screenshot f.bmp    draws the window to a file and leaves\n"
                   "  --version\n");
            return 0;
        }
        else if (!strcmp(argv[i], "--version")) { printf("vcs-studio %s %s\n", A26_VERSION, A26_COPYRIGHT); return 0; }
        else snprintf(project_dir, sizeof project_dir, "%s", argv[i]);
    }
    path_prepend_self();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) || TTF_Init()) { fprintf(stderr, "vcs-studio: %s\n", SDL_GetError()); return 1; }
    const char *fp = find_font();
    if (!fp || !(font = TTF_OpenFont(fp, 14))) { fprintf(stderr, "vcs-studio: no DejaVu/Liberation font found\n"); return 1; }
    {
        static const char *monos[] = {
            "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
            "/usr/share/fonts/dejavu/DejaVuSansMono.ttf", "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf" };
        for (size_t i = 0; i < sizeof monos / sizeof monos[0] && !mono; i++)
            if (file_exists(monos[i])) mono = TTF_OpenFont(monos[i], 14);
    }
    win = SDL_CreateWindow("VCS Studio", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 800,
                           SDL_WINDOW_RESIZABLE | (shot ? SDL_WINDOW_HIDDEN : 0));
    ren = SDL_CreateRenderer(win, -1, shot ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    snd_init();

    ui = malloc(sizeof(mu_Context));
    mu_init(ui);
    ui->text_width = text_width;
    ui->text_height = text_height;
    ui->style->colors[MU_COLOR_WINDOWBG] = mu_color(44, 46, 54, 255);
    ui->style->colors[MU_COLOR_TITLEBG] = mu_color(32, 60, 90, 255);
    ui->style->colors[MU_COLOR_TITLETEXT] = mu_color(240, 240, 240, 255);

    {
        char tp[1200];
        snprintf(tp, sizeof tp, "%s/project.toml", project_dir);
        have_project = file_exists(tp);
    }
    if (play) player_open(play); else if (have_project) { scan_project(); if (!shot && !select) show_first(); }
    a26emu_set_pal(!play && !strcmp(project.standard, "PAL"));
    if (!play && shot && nassets) current = 0;
    for (int i = 0; select && i < nassets; i++) if (!strcmp(assets[i].name, select)) current = i;
    if (select && !strncmp(select, "src/", 4) && !code_open(select, 0)) current = -1;
    if (select && !strcmp(select, "settings")) show_settings = 1;
    if (select && !have_project) page = !strcmp(select, "examples") ? START_EXAMPLES : !strcmp(select, "open") ? START_OPEN :
                                        !strcmp(select, "classic") ? START_CLASSIC : !strcmp(select, "make") ? START_CDFJ : START_MENU;

    for (int running = 1; running; frame_no++) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            player_event(&e);
            if (!player_running() && (e.type == SDL_KEYDOWN || e.type == SDL_TEXTINPUT) && code_focused() &&
                !(e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_s && (e.key.keysym.mod & KMOD_CTRL)) &&
                code_key(&e)) continue;
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_MOUSEMOTION: mu_input_mousemove(ui, e.motion.x, e.motion.y); break;
            case SDL_MOUSEWHEEL: mu_input_scroll(ui, 0, e.wheel.y * -30); break;
            case SDL_TEXTINPUT: if (!player_running()) mu_input_text(ui, e.text.text); break;
            case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
                int b = button_map[e.button.button & 0xff];
                if (b && e.type == SDL_MOUSEBUTTONDOWN) mu_input_mousedown(ui, e.button.x, e.button.y, b);
                if (b && e.type == SDL_MOUSEBUTTONUP) mu_input_mouseup(ui, e.button.x, e.button.y, b);
                break;
            }
            case SDL_KEYDOWN: case SDL_KEYUP: {
                int c = key_map[e.key.keysym.sym & 0xff];
                if (e.key.keysym.sym == SDLK_s && (e.key.keysym.mod & KMOD_CTRL) && e.type == SDL_KEYDOWN) save_all();
                if (e.type == SDL_KEYDOWN && (e.key.keysym.mod & KMOD_CTRL) && !player_running() && !code_focused()) {
                    if (e.key.keysym.sym == SDLK_z) undo_go(e.key.keysym.mod & KMOD_SHIFT ? 0 : 1);
                    if (e.key.keysym.sym == SDLK_y) undo_go(0);
                }
                if (c && e.type == SDL_KEYDOWN) mu_input_keydown(ui, c);
                if (c && e.type == SDL_KEYUP) mu_input_keyup(ui, c);
                break;
            }
            }
        }
        mu_begin(ui);
        if (!play && !have_project) start_window();
        else if (!play) { project_window(); editor_window(); log_window(); settings_window(); export_window(); library_window(); about_window(); undo_track(); }
        player_panel();
        if (play && !player_running()) running = 0;
        mu_end(ui);
        render_ui();
        if (shot) {
            SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 1280, 800, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
            SDL_SaveBMP(s, shot);
            SDL_FreeSurface(s);
            if (frame_no >= 3) running = 0;
            continue;
        }
        SDL_RenderPresent(ren);
    }
    snd_stop();
    SDL_Quit();
    return 0;
}
