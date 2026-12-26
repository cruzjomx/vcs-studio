/*
 * player.c - the built-in player: runs a ROM on the a26emu core inside
 * VCS Studio (or alone with `vcs-studio --play rom.bin`) and shows what a
 * real console would care about: scanlines and ARM time per frame.
 *
 * Keys: arrows = joystick, Space/Ctrl = fire, F1 = RESET, F2 = SELECT,
 * F3 = color/BW, F5/F6 = left/right difficulty, P = pause.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "studio.h"
#include "a26emu.h"

static SDL_Texture *tex;
static int running, paused, lines;
static uint8_t swcha = 0xFF, swchb = 0x0B;
static int fire0;
static char speech_log[256];
static uint32_t arm_vb, arm_os;
static int debug_on, step_req;

int player_running(void) { return running; }

int player_open(const char *rom_path)
{
    size_t n;
    unsigned char *rom = (unsigned char *)file_read(rom_path, &n);
    if (!rom || a26emu_load(rom, n)) {
        free(rom);
        set_status("cannot load %s", rom_path);
        return -1;
    }
    free(rom);
    a26emu_avox(1);

    if (!tex) tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 160, 256);
    running = 1;
    paused = 0;
    speech_log[0] = 0;
    snd_emulator(1);
    set_status("playing %s", rom_path);
    return 0;
}

void player_close(void)
{
    running = 0;
    snd_emulator(0);
}

/* Paddles: mouse X (or arrows) turns paddle 0, A/D paddle 1; space and
 * Ctrl are the buttons. Keypad: digits, Z or keypad * for "*", X or
 * keypad / for "#". */
static int pad[2] = { 128, 128 }, pad_dir[2];
static uint16_t keys;

static int keypad_index(SDL_Keycode k)
{
    if (k >= SDLK_1 && k <= SDLK_9) return k - SDLK_1;
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return k - SDLK_KP_1;
    if (k == SDLK_0 || k == SDLK_KP_0) return 10;
    if (k == SDLK_z || k == SDLK_KP_MULTIPLY) return 9;
    if (k == SDLK_x || k == SDLK_KP_DIVIDE) return 11;
    return -1;
}

void player_event(SDL_Event *e)
{
    if (!running) return;
    int paddles = !strcmp(project.controllers, "paddles"), keypad = !strcmp(project.controllers, "keypad");
    if (paddles && e->type == SDL_MOUSEMOTION) {
        int w, h;
        SDL_GetWindowSize(SDL_GetWindowFromID(e->motion.windowID), &w, &h);
        pad[0] = w > 0 ? 255 - e->motion.x * 255 / w : 128;
        return;
    }
    if (e->type != SDL_KEYDOWN && e->type != SDL_KEYUP) return;
    int down = e->type == SDL_KEYDOWN;
    uint8_t bit = 0;
    if (keypad) {
        int k = keypad_index(e->key.keysym.sym);
        if (k >= 0) { keys = down ? (uint16_t)(keys | 1u << k) : (uint16_t)(keys & ~(1u << k)); return; }
    }
    if (paddles) {
        switch (e->key.keysym.sym) {
        case SDLK_LEFT: pad_dir[0] = down ? 1 : 0; return;
        case SDLK_RIGHT: pad_dir[0] = down ? -1 : 0; return;
        case SDLK_a: pad_dir[1] = down ? 1 : 0; return;
        case SDLK_d: pad_dir[1] = down ? -1 : 0; return;
        case SDLK_SPACE: swcha = down ? (uint8_t)(swcha & ~0x80) : (uint8_t)(swcha | 0x80); return;
        case SDLK_LCTRL: case SDLK_RCTRL: swcha = down ? (uint8_t)(swcha & ~0x40) : (uint8_t)(swcha | 0x40); return;
        default: break;
        }
    }
    switch (e->key.keysym.sym) {
    case SDLK_RIGHT: bit = 0x80; break;
    case SDLK_LEFT:  bit = 0x40; break;
    case SDLK_DOWN:  bit = 0x20; break;
    case SDLK_UP:    bit = 0x10; break;
    case SDLK_SPACE: case SDLK_LCTRL: case SDLK_RCTRL: fire0 = down; return;
    case SDLK_F1: swchb = down ? (swchb & ~1) : (swchb | 1); return;
    case SDLK_F2: swchb = down ? (swchb & ~2) : (swchb | 2); return;
    case SDLK_F3: if (down) swchb ^= 0x08; return;
    case SDLK_F5: if (down) swchb ^= 0x40; return;
    case SDLK_F6: if (down) swchb ^= 0x80; return;
    case SDLK_p: if (down) paused = !paused; return;
    default: return;
    }
    swcha = down ? (uint8_t)(swcha & ~bit) : (uint8_t)(swcha | bit);
}

static void step(void)
{
    uint8_t sp[64];
    for (int i = 0; i < 2; i++) {
        pad[i] += pad_dir[i] * 3;
        pad[i] = pad[i] < 0 ? 0 : pad[i] > 255 ? 255 : pad[i];
        a26emu_paddle(i, pad[i]);
    }
    a26emu_keypad(!strcmp(project.controllers, "keypad"), keys);
    a26emu_input(swcha, fire0, 0, swchb);
    lines = a26emu_frame();
    const a26emu_arm_stats *s = a26emu_arm();
    arm_vb = s->calls > 0 ? s->instr[0] : 0;
    arm_os = s->calls > 1 ? s->instr[1] : 0;
    int n = a26emu_speech(sp, sizeof sp);
    for (int i = 0; i < n; i++) {
        char t[8];
        snprintf(t, sizeof t, "%d ", sp[i]);
        if (strlen(speech_log) + strlen(t) >= sizeof speech_log) memmove(speech_log, speech_log + 64, strlen(speech_log + 64) + 1);
        strcat(speech_log, t);
    }
    /* first visible line: 40 lines after VSYNC on NTSC */
    const uint8_t *fb = a26emu_framebuffer();
    const uint32_t *pal = a26emu_palette();
    void *pixels;
    int pitch;
    if (SDL_LockTexture(tex, NULL, &pixels, &pitch) == 0) {
        /* visible area: NTSC lines 34-289 (262 total), PAL 44-299 */
        int first = lines > 290 ? 44 : 30;
        for (int y = 0; y < 256; y++) {
            uint32_t *row = (uint32_t *)((uint8_t *)pixels + y * pitch);
            int fy = y + first;
            for (int x = 0; x < 160; x++) row[x] = 0xFF000000u | (fy < 312 ? pal[fb[fy * 160 + x] >> 1] : 0);
        }
        SDL_UnlockTexture(tex);
    }
}

void player_debug(int on) { debug_on = on; }

void player_panel(void)
{
    char buf[320];
    if (!running) return;
    if (!paused) {
        /* the speed of the console, whatever the refresh rate of the monitor */
        static Uint64 last;
        static double due;
        Uint64 now = SDL_GetPerformanceCounter();
        due += last ? (double)(now - last) / (double)SDL_GetPerformanceFrequency() * (strcmp(project.standard, "PAL") ? 59.92 : 50.08) : 1;
        last = now;
        if (due > 4) due = 1;               /* it was hidden or stopped */
        for (; due >= 1; due -= 1) step();
    }
    else if (step_req == 2) { step(); step_req = 0; }
    if (popup("Player", mu_rect(560, 10, 700, 780))) {
        mu_Container *cnt = mu_get_current_container(ui);
        if (!cnt->open) { player_close(); mu_end_window(ui); return; }
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        if (!a26emu_is_cdfj()) snprintf(buf, sizeof buf, "%d lines%s%s", lines, a26emu_superchip() ? "   Superchip" : "", paused ? "   PAUSED" : "");
        else snprintf(buf, sizeof buf, "%d lines   ARM %u / %u instructions (VBLANK / OVERSCAN)%s",
                 lines, arm_vb, arm_os, paused ? "   PAUSED" : "");
        mu_label(ui, buf);
        mu_layout_row(ui, 1, (int[]){ -1 }, 256 * 2 + 4);
        mu_Rect r = mu_layout_next(ui);
        mu_draw_rect(ui, r, mu_color(0, 0, 0, 255));
        /* draw through an icon command: id -1 marks the emulator texture */
        mu_draw_icon(ui, -1, mu_rect(r.x + (r.w - 640) / 2, r.y + 2, 640, 512), mu_color(255, 255, 255, 255));
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "Arrows: joystick  Space: fire  F1: RESET  F2: SELECT  F3: B/W  P: pause");
        snprintf(buf, sizeof buf, "AtariVox: %s", speech_log[0] ? speech_log : "(no speech yet)");
        mu_label(ui, buf);
        mu_layout_row(ui, 4, (int[]){ 90, 110, 110, 110 }, 0);
        mu_checkbox(ui, "Debug", &debug_on);
        if (mu_button(ui, paused ? "Continue" : "Pause")) paused = !paused;
        if (mu_button(ui, "Step frame")) { paused = 1; step_req = 2; }
        if (mu_button(ui, "Step 6507")) { paused = 1; a26emu_step(); }
        if (debug_on) {
            a26emu_cpu c;
            char dis[96];
            a26emu_cpu_state(&c);
            mu_layout_row(ui, 1, (int[]){ -1 }, 0);
            snprintf(buf, sizeof buf, "A=%02X X=%02X Y=%02X S=%02X P=%02X PC=%04X bank %d  line %d cycle %d  frame %llu",
                     c.a, c.x, c.y, c.s, c.p, c.pc, c.bank, c.line, c.cycle, (unsigned long long)c.frame);
            mu_label(ui, buf);
            uint16_t pc = c.pc;
            for (int i = 0; i < 4; i++) {
                int n = a26emu_disasm(pc, dis, sizeof dis, NULL);
                snprintf(buf, sizeof buf, "%s %04X  %s", i ? " " : ">", pc, dis);
                mu_label(ui, buf);
                pc = (uint16_t)(pc + n);
            }
            const uint8_t *ram = a26emu_ram();
            for (int row = 0; row < 8; row++) {
                int k = snprintf(buf, sizeof buf, "%02X:", 0x80 + row * 16);
                for (int i = 0; i < 16; i++) k += snprintf(buf + k, sizeof buf - (size_t)k, " %02X", ram[row * 16 + i]);
                mu_label(ui, buf);
            }
        }
        mu_end_window(ui);
    }
}

SDL_Texture *player_texture(void) { return tex; }
