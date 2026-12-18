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
static int show_log, show_about;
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

static void run_a26(const char *args)
{
    char cmd[1600];
    snprintf(cmd, sizeof cmd, "cd '%s' && a26 %s 2>&1", project_dir, args);
    FILE *p = popen(cmd, "r");
    size_t n = 0;
    build_log[0] = 0;
    if (p) {
        n = fread(build_log, 1, sizeof build_log - 1, p);
        build_log[n] = 0;
        int rc = pclose(p);
        set_status("a26 %s: %s", args, rc ? "failed (see the log)" : "ok");
        code_set_errors(build_log);
        if (rc) show_log = 1;
    }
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

static void project_window(void)
{
    static const char *kinds[] = { "Sprites", "Playfields", "Sound effects", "Songs", "AtariVox phrases", "Logos" };
    if (!mu_begin_window_ex(ui, "Project", mu_rect(10, 10, 270, 780), MU_OPT_NOCLOSE)) return;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    char title[160];
    snprintf(title, sizeof title, "%.64s  (%s, %d lines%s)", project.name, project.standard, project.lines, project.avox ? ", AtariVox" : "");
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
    if (mu_button(ui, "Profile")) { save_all(); run_a26("profile"); show_log = 1; }
    if (mu_button(ui, "Stella")) { save_all(); run_a26("build"); char c[1400]; snprintf(c, sizeof c, "cd '%s' && a26 run > /dev/null 2>&1 &", project_dir); if (system(c) == -1) set_status("cannot start a26"); }
    if (mu_button(ui, "Log")) show_log = !show_log;

    for (int k = 0; k < A_SOURCE; k++) {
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
        if (code_is_open() && mu_button_ex(ui, "Open in external editor", 0, 0)) {
            code_save();
            open_source(code_file(), 0);
        }
    }
    if (mu_header_ex(ui, "New asset", 0)) {
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_textbox(ui, new_name, sizeof new_name);
        mu_layout_row(ui, 3, (int[]){ 78, 78, 78 }, 0);
        static const char *btn[] = { "Sprite", "Playfield", "SFX", "Song", "Phrase", "Logo" };
        for (int k = 0; k < A_SOURCE; k++)
            if (mu_button(ui, btn[k]) && new_name[0] && nassets < 128) {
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
    static const char *kn[] = { "Sprite", "Playfield", "Sound effect", "Song", "Phrase", "Logo" };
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
    }
    mu_end_window(ui);
}

static void log_window(void)
{
    if (!show_log) return;
    if (mu_begin_window_ex(ui, "Build log", mu_rect(300, 520, 960, 260), 0)) {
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

static void about_window(void)
{
    if (!show_about) return;
    if (mu_begin_window_ex(ui, "About VCS Studio", mu_rect(420, 260, 440, 190), 0)) {
        if (!mu_get_current_container(ui)->open) { show_about = 0; mu_end_window(ui); return; }
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "VCS Studio " A26_VERSION);
        mu_label(ui, "Atari 2600 development in C with CDFJ and AtariVox");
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

    if (play) player_open(play); else scan_project();
    a26emu_set_pal(!play && !strcmp(project.standard, "PAL"));
    if (!play && shot && nassets) current = 0;
    for (int i = 0; select && i < nassets; i++) if (!strcmp(assets[i].name, select)) current = i;
    if (select && !strncmp(select, "src/", 4) && !code_open(select, 0)) current = -1;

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
                if (c && e.type == SDL_KEYDOWN) mu_input_keydown(ui, c);
                if (c && e.type == SDL_KEYUP) mu_input_keyup(ui, c);
                break;
            }
            }
        }
        mu_begin(ui);
        if (!play) { project_window(); editor_window(); log_window(); about_window(); }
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
