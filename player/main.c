/*
 * main.c - a26-player: a small window that plays a cartridge.
 *
 *   a26-player [game.bin | project folder] [options]
 *
 * It runs the same emulator core as the a26 tools (emu/), at the exact speed
 * of the console, with sound, keyboard, game controllers and mouse paddles.
 * The TV standard and the controllers come from the project the ROM belongs
 * to. When the ROM file changes (a new build) it starts again by itself, so
 * the window can stay open while the game is being written.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "a26emu.h"
#include "util.h"

#define EEPROM_SIZE 32768
#define MAX_LINES   312

enum { C_JOYSTICK, C_PADDLES, C_KEYPAD };

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static TTF_Font *font;
static SDL_AudioDeviceID audio;
static SDL_GameController *padc[2];

static char rom_path[1200];
static int64_t rom_time;
static int have_rom, controls, avox = 1, pal, paused, muted, volume = 8, fast, help = 1, fullscreen;
static uint32_t help_until;
static char notice[1400];
static uint32_t notice_until;
static uint8_t saved_eeprom[EEPROM_SIZE];

/* inputs: the console switches, and what the keyboard holds */
static uint8_t swchb = 0x0B, key_joy = 0xFF;       /* SWCHA layout, 0 = pressed */
static int key_fire[2], paddle_dir[2];
static double paddle_pos[2] = { 128, 128 };
static uint16_t keypad;

static void say(const char *fmt, const char *arg)
{
    snprintf(notice, sizeof notice, fmt, arg);
    notice_until = SDL_GetTicks() + 2500;
}

/* nanoseconds: two builds may fall in the same second */
static int64_t mtime(const char *path)
{
    struct stat st;
    return stat(path, &st) ? 0 : (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec;
}

/* ---- cartridge ------------------------------------------------------------------- */
static void eeprom_path(char *out, size_t n) { snprintf(out, n, "%s.eep", rom_path); }

/* The memory of the AtariVox or SaveKey lives next to the ROM, only when a
 * game wrote to it. */
static void eeprom_save(void)
{
    char p[1300];
    if (!have_rom || !avox || !memcmp(saved_eeprom, a26emu_eeprom(), EEPROM_SIZE)) return;
    eeprom_path(p, sizeof p);
    memcpy(saved_eeprom, a26emu_eeprom(), EEPROM_SIZE);
    file_write(p, saved_eeprom, EEPROM_SIZE);
}

/* Settings of the project the ROM was built from: <project>/build/<rom> */
static void read_project(void)
{
    char dir[1200], path[1300], err[256];
    a26_project p;
    snprintf(dir, sizeof dir, "%s", rom_path);
    for (int up = 0; up < 2; up++) {
        char *s = strrchr(dir, '/');
        if (s) *s = 0; else snprintf(dir, sizeof dir, up ? ".." : ".");
        snprintf(path, sizeof path, "%s/project.toml", dir);
        if (!file_exists(path) || project_load(path, &p, err, sizeof err)) continue;
        controls = !strcmp(p.controllers, "paddles") ? C_PADDLES : !strcmp(p.controllers, "keypad") ? C_KEYPAD : C_JOYSTICK;
        pal = !strcmp(p.standard, "PAL");
        return;
    }
}

static int load_rom(void)
{
    size_t n;
    unsigned char *rom = (unsigned char *)file_read(rom_path, &n);
    if (!rom) { say("cannot open %s", rom_path); return -1; }

    if (a26emu_load(rom, n)) { free(rom); say("%s is not a 2 to 32 KB cartridge", rom_path); return -1; }
    free(rom);
    rom_time = mtime(rom_path);
    a26emu_avox(avox);
    a26emu_set_pal(pal);
    char p[1300];
    eeprom_path(p, sizeof p);
    unsigned char *e = file_exists(p) ? (unsigned char *)file_read(p, &n) : NULL;
    if (e && n == EEPROM_SIZE) memcpy(a26emu_eeprom(), e, EEPROM_SIZE);
    else memset(a26emu_eeprom(), 0xFF, EEPROM_SIZE);
    free(e);
    memcpy(saved_eeprom, a26emu_eeprom(), EEPROM_SIZE);
    const char *name = strrchr(rom_path, '/');
    char title[300];
    snprintf(title, sizeof title, "%.200s - VCS Player", name ? name + 1 : rom_path);
    if (win) SDL_SetWindowTitle(win, title);
    have_rom = 1;
    paused = 0;
    return 0;
}

/* A ROM, or a project folder: its build/<name>.bin */
static int open_path(const char *path)
{
    char toml[1300], err[256];
    a26_project p;
    snprintf(toml, sizeof toml, "%s/project.toml", path);
    eeprom_save();
    if (file_exists(toml) && !project_load(toml, &p, err, sizeof err))
        snprintf(rom_path, sizeof rom_path, "%s/build/%s.bin", path, p.name);
    else snprintf(rom_path, sizeof rom_path, "%s", path);
    read_project();
    return load_rom();
}

/* ---- sound ------------------------------------------------------------------------- */
static void audio_open(void)
{
    /* two samples per scanline: the rate follows the TV standard */
    SDL_AudioSpec want = { .freq = pal ? 31200 : 31440, .format = AUDIO_S16SYS, .channels = 1, .samples = 512 };
    if (audio) SDL_CloseAudioDevice(audio);
    audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (!audio) return;
    static int16_t silence[1572];
    SDL_QueueAudio(audio, silence, sizeof silence);
    SDL_PauseAudioDevice(audio, 0);
}

/* Queues the sound of the last frame; returns the milliseconds waiting. */
static int audio_frame(void)
{
    int16_t buf[2048];
    int n = a26emu_audio(buf, 2048);
    if (!audio) return 50;
    int ms = (int)(SDL_GetQueuedAudioSize(audio) / 2 * 1000 / 31440);
    for (int i = 0; i < n; i++) buf[i] = (int16_t)(muted || fast ? 0 : buf[i] * volume / 8);
    if (ms < 150) SDL_QueueAudio(audio, buf, (Uint32)n * 2);
    return ms;
}

/* ---- input --------------------------------------------------------------------------- */
static int keypad_index(SDL_Keycode k)
{
    if (k >= SDLK_1 && k <= SDLK_9) return k - SDLK_1;
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return k - SDLK_KP_1;
    if (k == SDLK_0 || k == SDLK_KP_0) return 10;
    if (k == SDLK_z || k == SDLK_KP_MULTIPLY) return 9;
    if (k == SDLK_x || k == SDLK_KP_DIVIDE) return 11;
    return -1;
}

static void hold(uint8_t *port, uint8_t bit, int down) { *port = down ? (uint8_t)(*port & ~bit) : (uint8_t)(*port | bit); }

/* Keys of the game; returns 0 when k is not one of them. */
static int game_key(SDL_Keycode k, int down)
{
    if (controls == C_KEYPAD) {
        int i = keypad_index(k);
        if (i >= 0) { keypad = down ? (uint16_t)(keypad | 1u << i) : (uint16_t)(keypad & ~(1u << i)); return 1; }
    }
    if (controls == C_PADDLES) {
        switch (k) {
        case SDLK_LEFT: paddle_dir[0] = down; return 1;
        case SDLK_RIGHT: paddle_dir[0] = -down; return 1;
        case SDLK_a: paddle_dir[1] = down; return 1;
        case SDLK_d: paddle_dir[1] = -down; return 1;
        case SDLK_SPACE: hold(&key_joy, 0x80, down); return 1;
        case SDLK_LCTRL: case SDLK_RCTRL: hold(&key_joy, 0x40, down); return 1;
        default: break;
        }
    }
    switch (k) {
    case SDLK_RIGHT: hold(&key_joy, 0x80, down); return 1;
    case SDLK_LEFT: hold(&key_joy, 0x40, down); return 1;
    case SDLK_DOWN: hold(&key_joy, 0x20, down); return 1;
    case SDLK_UP: hold(&key_joy, 0x10, down); return 1;
    case SDLK_SPACE: case SDLK_RCTRL: key_fire[0] = down; return 1;
    case SDLK_d: hold(&key_joy, 0x08, down); return 1;            /* second player */
    case SDLK_a: hold(&key_joy, 0x04, down); return 1;
    case SDLK_s: hold(&key_joy, 0x02, down); return 1;
    case SDLK_w: hold(&key_joy, 0x01, down); return 1;
    case SDLK_LSHIFT: key_fire[1] = down; return 1;
    case SDLK_F1: hold(&swchb, 0x01, down); return 1;
    case SDLK_F2: hold(&swchb, 0x02, down); return 1;
    default: return 0;
    }
}

static void screenshot(void)
{
    char path[1300];
    int i = 1;
    do snprintf(path, sizeof path, "%.*s_%d.png", (int)strcspn(rom_path, "\n") - (strlen(rom_path) > 4 ? 4 : 0), rom_path, i++); while (file_exists(path));
    const uint8_t *fb = a26emu_framebuffer();
    const uint32_t *c = a26emu_palette();
    int first = pal ? 40 : 28, h = pal ? 256 : 216;
    unsigned char *rgb = malloc((size_t)(320 * h * 3)), *p = rgb;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t v = c[fb[(y + first) * 160 + x / 2] >> 1];
            *p++ = (unsigned char)(v >> 16); *p++ = (unsigned char)(v >> 8); *p++ = (unsigned char)v;
        }
    say(write_png(path, rgb, 320, h) ? "cannot write %s" : "saved %s", path);
    free(rgb);
}

/* Keys of the player itself */
static void player_key(SDL_Keycode k, int *running)
{
    char t[32];
    switch (k) {
    case SDLK_ESCAPE:
        if (!fullscreen) { *running = 0; break; }
        /* fall through */
    case SDLK_F11: fullscreen = !fullscreen; SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); break;
    case SDLK_p: paused = !paused; break;
    case SDLK_h: help = !help; help_until = 0; break;
    case SDLK_m: muted = !muted; say("sound %s", muted ? "off" : "on"); break;
    case SDLK_MINUS: case SDLK_KP_MINUS: if (volume > 0) volume--; snprintf(t, sizeof t, "%d", volume); say("volume %s", t); break;
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: if (volume < 8) volume++; snprintf(t, sizeof t, "%d", volume); say("volume %s", t); break;
    case SDLK_F3: swchb ^= 0x08; say("%s", swchb & 0x08 ? "color" : "black and white"); break;
    case SDLK_F5: eeprom_save(); if (have_rom) load_rom(); say("%s", "power on"); break;
    case SDLK_F7: swchb ^= 0x40; say("left difficulty %s", swchb & 0x40 ? "A" : "B"); break;
    case SDLK_F8: swchb ^= 0x80; say("right difficulty %s", swchb & 0x80 ? "A" : "B"); break;
    case SDLK_F12: if (have_rom) screenshot(); break;
    default: break;
    }
}

static void add_pad(int index)
{
    if (!SDL_IsGameController(index)) return;
    for (int i = 0; i < 2; i++)
        if (!padc[i]) { padc[i] = SDL_GameControllerOpen(index); if (padc[i]) say("controller: %s", SDL_GameControllerName(padc[i])); return; }
}

static void remove_pad(SDL_JoystickID id)
{
    for (int i = 0; i < 2; i++)
        if (padc[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(padc[i])) == id) { SDL_GameControllerClose(padc[i]); padc[i] = NULL; }
}

/* Keyboard and controllers together, into the ports of the console */
static void send_input(void)
{
    uint8_t joy = key_joy, sw = swchb;
    int fire[2] = { key_fire[0], key_fire[1] };
    for (int i = 0; i < 2; i++) {
        SDL_GameController *c = padc[i];
        if (!c) continue;
        int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        int button = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A) || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B);
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START)) sw &= (uint8_t)~1;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK)) sw &= (uint8_t)~2;
        if (controls == C_PADDLES) {
            if (abs(x) > 4000) paddle_pos[i] -= x / 32768.0 * 5;
            if (button) joy &= (uint8_t)~(i ? 0x40 : 0x80);
            continue;
        }
        uint8_t m = 0;
        if (x > 12000 || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) m |= 0x80;
        if (x < -12000 || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) m |= 0x40;
        if (y > 12000 || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) m |= 0x20;
        if (y < -12000 || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP)) m |= 0x10;
        joy &= (uint8_t)~(i ? m >> 4 : m);
        fire[i] |= button;
    }
    for (int i = 0; i < 2; i++) {
        paddle_pos[i] += paddle_dir[i] * 3;
        paddle_pos[i] = paddle_pos[i] < 0 ? 0 : paddle_pos[i] > 255 ? 255 : paddle_pos[i];
        a26emu_paddle(i, (int)paddle_pos[i]);
    }
    a26emu_keypad(controls == C_KEYPAD, keypad);
    a26emu_input(joy, fire[0], fire[1], sw);
}

/* ---- picture ----------------------------------------------------------------------------- */
static void upload_frame(void)
{
    const uint8_t *fb = a26emu_framebuffer();
    const uint32_t *c = a26emu_palette();
    void *px;
    int pitch;
    if (SDL_LockTexture(tex, NULL, &px, &pitch)) return;
    for (int y = 0; y < MAX_LINES; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)px + y * pitch);
        for (int x = 0; x < 160; x++) row[x] = 0xFF000000u | c[fb[y * 160 + x] >> 1];
    }
    SDL_UnlockTexture(tex);
}

static void text(const char *s, int x, int y)
{
    if (!font || !*s) return;
    SDL_Surface *f = TTF_RenderUTF8_Blended(font, s, (SDL_Color){ 240, 240, 240, 255 });
    if (!f) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(ren, f);
    SDL_Rect r = { x, y, f->w, f->h }, b = { x - 6, y - 2, f->w + 12, f->h + 4 };
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 190);
    SDL_RenderFillRect(ren, &b);
    SDL_RenderCopy(ren, t, NULL, &r);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(f);
}

static void draw(void)
{
    int w, h;
    SDL_GetRendererOutputSize(ren, &w, &h);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (have_rom) {
        SDL_Rect src = { 0, pal ? 40 : 28, 160, pal ? 256 : 216 };
        /* a TV picture is 4:3 */
        int pw = h * 4 / 3 <= w ? h * 4 / 3 : w, ph = pw * 3 / 4;
        SDL_RenderCopy(ren, tex, &src, &(SDL_Rect){ (w - pw) / 2, (h - ph) / 2, pw, ph });
    } else
        text("Drop a cartridge (.bin) or a project folder here", 24, h / 2 - 10);
    if (help) {
        static const char *const how[3] = { "Arrows: move    Space: fire    WASD + left Shift: second player",
                                            "Mouse or arrows: paddle    Space or click: button    A D + Ctrl: second paddle",
                                            "1-9, 0: keypad    Z: *    X: #" };
        const char *lines[] = { how[controls], "F1: RESET    F2: SELECT    F3: color    F7 F8: difficulty",
                                "P: pause    Tab: fast    F5: power on    F11: full screen    F12: picture",
                                "M: sound    + -: volume    H: this help    Esc: quit" };
        for (int i = 0; i < 4; i++) text(lines[i], 16, h - 4 * 24 - 12 + i * 24);
    }
    if (paused) text("PAUSED - P to go on", 16, 12);
    else if (SDL_GetTicks() < notice_until) text(notice, 16, 12);
}

static void open_font(void)
{
    static const char *const f[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                                     "/usr/share/fonts/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf" };
    if (TTF_Init()) return;
    for (size_t i = 0; i < sizeof f / sizeof f[0] && !font; i++) if (file_exists(f[i])) font = TTF_OpenFont(f[i], 15);
}

static int usage(void)
{
    printf("usage: a26-player [game.bin | project folder] [options]\n"
           "  --pal, --ntsc                  TV standard (from the project, or from the picture)\n"
           "  --joystick --paddles --keypad  controllers (from the project)\n"
           "  --no-avox                      nothing in the right port\n"
           "  --fullscreen   --mute          H shows the keys\n"
           "  --frames n [--screenshot f]    run n frames without waiting and leave, for scripts\n");
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = NULL, *shot = NULL;
    int frames = 0, force_pal = -1, force_ctl = -1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--pal")) force_pal = 1;
        else if (!strcmp(a, "--ntsc")) force_pal = 0;
        else if (!strcmp(a, "--joystick")) force_ctl = C_JOYSTICK;
        else if (!strcmp(a, "--paddles")) force_ctl = C_PADDLES;
        else if (!strcmp(a, "--keypad")) force_ctl = C_KEYPAD;
        else if (!strcmp(a, "--no-avox")) avox = 0;
        else if (!strcmp(a, "--fullscreen")) fullscreen = 1;
        else if (!strcmp(a, "--mute")) muted = 1;
        else if (!strcmp(a, "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(a, "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(a, "--version")) { printf("a26-player %s %s\n", A26_VERSION, A26_COPYRIGHT); return 0; }
        else if (a[0] == '-') { usage(); return strcmp(a, "--help") && strcmp(a, "-h"); }
        else path = a;
    }
    if (!path && file_exists("project.toml")) path = ".";
    if (path && open_path(path) && frames) { fprintf(stderr, "a26-player: %s\n", notice); return 1; }
    if (force_pal >= 0) { pal = force_pal; a26emu_set_pal(pal); }
    if (force_ctl >= 0) controls = force_ctl;

    if (frames) {
        int lines = 0;
        for (int f = 0; have_rom && f < frames; f++) { send_input(); lines = a26emu_frame(); }
        printf("%s: %d frames, %d lines\n", rom_path, frames, lines);
        return !have_rom || (shot && a26emu_screenshot(shot));
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) { fprintf(stderr, "a26-player: %s\n", SDL_GetError()); return 1; }
    open_font();
    win = SDL_CreateWindow("VCS Player", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720,
                           SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (win) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "a26-player: %s\n", SDL_GetError()); return 1; }
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 160, MAX_LINES);
    if (have_rom) {                                  /* the window title */
        const char *name = strrchr(rom_path, '/');
        char t[300];
        snprintf(t, sizeof t, "%.200s - VCS Player", name ? name + 1 : rom_path);
        SDL_SetWindowTitle(win, t);
    }
    audio_open();
    help_until = SDL_GetTicks() + 6000;

    const double freq = (double)SDL_GetPerformanceFrequency();
    double next = (double)SDL_GetPerformanceCounter();
    int running = 1, odd = 0;
    uint32_t check = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_KEYDOWN: case SDL_KEYUP: {
                int down = e.type == SDL_KEYDOWN;
                if (e.key.keysym.sym == SDLK_TAB) { fast = down; break; }
                if (game_key(e.key.keysym.sym, down) || !down || e.key.repeat) break;
                player_key(e.key.keysym.sym, &running);
                break;
            }
            case SDL_MOUSEMOTION:
                if (controls == C_PADDLES) {
                    int w, h;
                    SDL_GetWindowSize(win, &w, &h);
                    paddle_pos[0] = w > 0 ? 255.0 - e.motion.x * 255.0 / w : 128;
                }
                break;
            case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
                if (controls == C_PADDLES) hold(&key_joy, 0x80, e.type == SDL_MOUSEBUTTONDOWN);
                break;
            case SDL_CONTROLLERDEVICEADDED: add_pad(e.cdevice.which); break;
            case SDL_CONTROLLERDEVICEREMOVED: remove_pad(e.cdevice.which); break;
            case SDL_DROPFILE: {
                int was = pal;
                if (!open_path(e.drop.file) && was != pal) audio_open();
                SDL_free(e.drop.file);
                break;
            }
            }
        }
        if (help && help_until && SDL_GetTicks() > help_until) { help = 0; help_until = 0; }

        /* a new build: start it, once the file has stopped changing */
        if (have_rom && SDL_GetTicks() - check > 400) {
            static int64_t seen;
            int64_t t = mtime(rom_path);
            check = SDL_GetTicks();
            if (t && t != rom_time) {
                if (t == seen) {
                    int was = pal;
                    eeprom_save();
                    read_project();
                    if (force_pal >= 0) pal = force_pal;
                    if (force_ctl >= 0) controls = force_ctl;
                    if (!load_rom()) say("%s", "new build");
                    rom_time = t;
                    if (was != pal) audio_open();
                }
                seen = t;
            }
            eeprom_save();
        }

        int queued = 50;
        if (have_rom && !paused)
            for (int k = fast ? 4 : 1; k > 0; k--) {
                send_input();
                int lines = a26emu_frame();
                queued = audio_frame();
                /* a ROM without a project: the picture tells the standard */
                odd = lines > 0 && (lines > 285) != pal ? odd + 1 : 0;
                if (odd > 30 && force_pal < 0) { odd = 0; pal = !pal; a26emu_set_pal(pal); audio_open(); }
            }
        if (have_rom) upload_frame();
        draw();
        SDL_RenderPresent(ren);

        /* 262 lines at 15734 Hz or 312 at 15625, nudged so the sound neither
         * runs dry nor piles up */
        double ms = pal ? 312 / 15.625 : 262 / 15.734;
        if (queued < 30) ms -= 1; else if (queued > 90) ms += 1;
        next += ms / 1000 * freq;
        double now = (double)SDL_GetPerformanceCounter();
        if (next < now - freq / 10) next = now;          /* it was stopped: do not hurry */
        while (now < next) {
            double left = (next - now) / freq * 1000;
            if (left > 2) SDL_Delay((Uint32)(left - 1)); else SDL_Delay(0);
            now = (double)SDL_GetPerformanceCounter();
        }
    }
    eeprom_save();
    SDL_Quit();
    return 0;
}
