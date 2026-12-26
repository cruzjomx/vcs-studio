/*
 * debug.c - `a26 debug`: an interactive debugger on the bundled emulator.
 *
 * Works at three levels: 6507 instructions (step, breakpoints on labels of
 * build/cart.sym, disassembly), frames (frame step, beam position, ARM
 * instructions per call) and data (console RAM with symbol names, display
 * data by DD_* name, EEPROM). Commands are read from stdin, so a session
 * can also be scripted: `a26 debug < commands.txt`.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a26emu.h"
#include "util.h"

typedef struct { char name[128]; unsigned addr; } sym;
static sym *syms, *dds;
static int nsyms, ndds;
static uint16_t bps[16];
static int nbps;
/* ARM breakpoints and watches */
typedef struct { char name[128]; uint32_t addr; } arm_sym;
static arm_sym *arm_syms;
static int narm_syms;
static uint32_t abps[8];
static int nabps;
typedef struct { int dd; unsigned off, len; uint8_t snap[64]; char what[64]; } watch;
static watch watches[8];
static int nwatches;
static uint8_t in_swcha = 0xFF, in_swchb = 0x0B;
static int in_fire;

static int load_syms(const char *rom)
{
    char line[256], name[128];
    unsigned a;
    char path[300];
    /* Classic: the symbols are beside the cartridge */
    snprintf(path, sizeof path, "%s", rom);
    if (strrchr(path, '.')) strcpy(strrchr(path, '.'), ".sym");
    FILE *f = fopen(path, "r");
    if (!f) f = fopen("build/cart.sym", "r");
    if (f) {
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "%127s %x", name, &a) == 2 && name[0] != '-' && isalpha((unsigned char)name[0])) {
                syms = realloc(syms, sizeof *syms * (size_t)(nsyms + 1));
                snprintf(syms[nsyms].name, sizeof syms[0].name, "%s", name);
                syms[nsyms++].addr = a;
            }
        fclose(f);
    }
    f = popen("arm-none-eabi-nm build/arm.elf 2>/dev/null", "r");
    if (f) {
        char t;
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "%x %c %127s", &a, &t, name) == 3 && (t == 'T' || t == 't')) {
                arm_syms = realloc(arm_syms, sizeof *arm_syms * (size_t)(narm_syms + 1));
                snprintf(arm_syms[narm_syms].name, sizeof arm_syms[0].name, "%s", name);
                arm_syms[narm_syms++].addr = a;
            }
        pclose(f);
    }
    f = fopen("build/cart_cdfj_layout.h", "r");
    if (f) {
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "#define DD_%127s %x", name, &a) == 2 && !strstr(name, "_SIZE")) {
                dds = realloc(dds, sizeof *dds * (size_t)(ndds + 1));
                snprintf(dds[ndds].name, sizeof dds[0].name, "%s", name);
                dds[ndds++].addr = a;
            }
        fclose(f);
    }
    return nsyms;
}

/* Name of an address: code labels for $1000-$1FFF, variables for $80-$FF,
 * TIA/RIOT names from the same symbol file. */
static const char *name_of(uint16_t addr)
{
    static const char *tia[0x2D] = {
        "VSYNC", "VBLANK", "WSYNC", "RSYNC", "NUSIZ0", "NUSIZ1", "COLUP0", "COLUP1", "COLUPF", "COLUBK",
        "CTRLPF", "REFP0", "REFP1", "PF0", "PF1", "PF2", "RESP0", "RESP1", "RESM0", "RESM1", "RESBL",
        "AUDC0", "AUDC1", "AUDF0", "AUDF1", "AUDV0", "AUDV1", "GRP0", "GRP1", "ENAM0", "ENAM1", "ENABL",
        "HMP0", "HMP1", "HMM0", "HMM1", "HMBL", "VDELP0", "VDELP1", "VDELBL", "RESMP0", "RESMP1",
        "HMOVE", "HMCLR", "CXCLR" };
    static const char *riot[] = { "SWCHA", "SWACNT", "SWCHB", "SWBCNT", "INTIM", "TIMINT" };
    /* the symbol file also holds display data offsets and datastream
     * numbers below $80: hardware names win there */
    if (addr < 0x2D) return tia[addr];
    if (addr < 0x80) return NULL;
    if (addr >= 0x280 && addr <= 0x285) return riot[addr - 0x280];
    if (addr == 0x294) return "TIM1T";
    if (addr == 0x295) return "TIM8T";
    if (addr == 0x296) return "TIM64T";
    if (addr == 0x297) return "T1024T";
    for (int i = 0; i < nsyms; i++)
        if (syms[i].addr == addr && !strchr(syms[i].name, '.')) return syms[i].name;
    return NULL;
}

static int parse_addr(const char *s, unsigned *out)
{
    char *end;
    if (!s || !*s) return -1;
    if (*s == '$') s++;
    unsigned v = (unsigned)strtoul(s, &end, 16);
    if (!*end) { *out = v; return 0; }
    for (int i = 0; i < nsyms; i++)
        if (!strcmp(syms[i].name, s)) { *out = syms[i].addr; return 0; }
    return -1;
}

static void show_cpu(void)
{
    a26emu_cpu c;
    char dis[96];
    a26emu_cpu_state(&c);
    printf("A=%02X X=%02X Y=%02X S=%02X P=%c%c-%c%c%c%c%c  PC=%04X bank %d  frame %llu line %d cycle %d\n",
           c.a, c.x, c.y, c.s, c.p & 0x80 ? 'N' : 'n', c.p & 0x40 ? 'V' : 'v', c.p & 8 ? 'D' : 'd',
           c.p & 4 ? 'I' : 'i', c.p & 2 ? 'Z' : 'z', c.p & 1 ? 'C' : 'c', 0, c.pc, c.bank,
           (unsigned long long)c.frame, c.line, c.cycle);
    uint16_t pc = c.pc;
    for (int i = 0; i < 4; i++) {
        const char *lbl = name_of((uint16_t)((pc & 0x1FFF) | 0x1000));
        int len = a26emu_disasm(pc, dis, sizeof dis, name_of);
        printf("%s %04X  %-16s %s\n", i ? " " : ">", pc, lbl ? lbl : "", dis);
        pc = (uint16_t)(pc + len);
    }
}

static void show_ram(unsigned from, unsigned n)
{
    uint8_t *r = a26emu_ram();
    for (unsigned a = from; a < from + n && a < 0x100; a += 8) {
        printf("%02X:", a);
        for (unsigned k = 0; k < 8 && a + k < 0x100; k++) printf(" %02X", r[(a + k) & 0x7F]);
        printf("  ");
        for (unsigned k = 0; k < 8; k++) {
            const char *nm = name_of((uint16_t)(a + k));
            if (nm) printf("%s=%02X ", nm, r[(a + k) & 0x7F]);
        }
        printf("\n");
    }
}

static void show_dd(const char *what, int n)
{
    unsigned off = 0;
    int found = 0;
    for (int i = 0; i < ndds; i++)
        if (!strcmp(dds[i].name, what)) { off = dds[i].addr; found = 1; }
    if (!found && parse_addr(what, &off)) {
        printf("display data names:");
        for (int i = 0; i < ndds; i++) printf(" %s", dds[i].name);
        printf("\n");
        return;
    }
    uint8_t *d = a26emu_display_data();
    for (int i = 0; i < n; i += 16) {
        printf("%04X:", off + (unsigned)i);
        for (int k = 0; k < 16 && i + k < n; k++) printf(" %02X", d[(off + (unsigned)(i + k)) & 0xFFF]);
        printf("\n");
    }
}

static const char *arm_func(uint32_t pc)
{
    const char *best = "?";
    uint32_t ba = 0;
    for (int i = 0; i < narm_syms; i++)
        if ((arm_syms[i].addr & ~1u) <= pc && (arm_syms[i].addr & ~1u) >= ba) { ba = arm_syms[i].addr & ~1u; best = arm_syms[i].name; }
    return best;
}

static uint8_t *watch_mem(const watch *w) { return w->dd ? a26emu_display_data() + w->off : a26emu_ram() + ((w->off - 0x80) & 0x7F); }

static void snap_watches(void)
{
    for (int i = 0; i < nwatches; i++) memcpy(watches[i].snap, watch_mem(&watches[i]), watches[i].len);
}

/* Runs until a 6507 breakpoint, an ARM breakpoint or a watch fires. */
static void run(int max_frames)
{
    int frames = 0;
    uint32_t regs[16], pc, addr, val;
    snap_watches();
    a26emu_arm_hit(NULL);
    a26emu_arm_watch_hit(NULL, NULL, NULL);
    while (frames < max_frames) {
        frames += a26emu_step();
        a26emu_cpu c;
        a26emu_cpu_state(&c);
        for (int i = 0; i < nbps; i++)
            if ((c.pc & 0x1FFF) == (bps[i] & 0x1FFF)) { printf("breakpoint %d\n", i); show_cpu(); return; }
        if (a26emu_arm_hit(regs)) {
            printf("ARM breakpoint in %s(): r0=%08X r1=%08X r2=%08X r3=%08X sp=%08X lr=%08X\n",
                   arm_func(regs[15]), regs[0], regs[1], regs[2], regs[3], regs[13], regs[14]);
            printf("(the ARM call has finished; the 6507 stopped right after it)\n");
            show_cpu();
            return;
        }
        int dd_write = a26emu_arm_watch_hit(&pc, &addr, &val);
        for (int i = 0; i < nwatches; i++) {
            watch *w = &watches[i];
            if (!memcmp(w->snap, watch_mem(w), w->len)) continue;
            for (unsigned k = 0; k < w->len; k++)
                if (w->snap[k] != watch_mem(w)[k]) {
                    printf("watch %d (%s): +%u %02X -> %02X", i, w->what, k, w->snap[k], watch_mem(w)[k]);
                    break;
                }
            if (w->dd && dd_write) printf(", written by the ARM in %s()", arm_func(pc));
            printf("\n");
            show_cpu();
            return;
        }
    }
    printf("nothing hit in %d frames\n", max_frames);
    show_cpu();
}

static void help(void)
{
    printf("  s [n]          step n 6507 instructions (default 1)\n"
           "  f [n]          run n frames (default 1)\n"
           "  c [n]          continue to a breakpoint or watch (at most n frames, default 600)\n"
           "  b addr|label   add a 6507 breakpoint      bl  list      bd n  delete\n"
           "  ab function    ARM breakpoint (a function of your game or the runtime)\n"
           "  w var|$addr [n]   watch console RAM      wd name [n]  watch display data\n"
           "  wl             list watches               wx n  delete a watch\n"
           "  r              registers, beam position, next instructions\n"
           "  d addr|label   disassemble 12 instructions\n"
           "  m [addr] [n]   console RAM ($80-$FF) with variable names\n"
           "  dd name [n]    display data by DD_ name (e.g. dd a26_comm 64)\n"
           "  ee addr [n]    AtariVox/SaveKey EEPROM\n"
           "  arm            ARM instructions per call in the last frame\n"
           "  in [UDLRF]     hold joystick directions / fire (empty = release)\n"
           "  pad n value    paddle n knob, 0..255      key [keys]  hold keypad keys (\"15#\")\n"
           "  reset          press RESET for one frame\n"
           "  shot [file]    save the last frame as PNG\n"
           "  q              quit\n");
}

int write_png(const char *path, const unsigned char *rgb, int w, int h);

static void shot(const char *path)
{
    const uint8_t *fb = a26emu_framebuffer();
    const uint32_t *pal = a26emu_palette();
    unsigned char *rgb = malloc(320 * 262 * 3);
    for (int y = 0; y < 262; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t c = pal[fb[y * 160 + x / 2] >> 1];
            unsigned char *p = rgb + (y * 320 + x) * 3;
            p[0] = (unsigned char)(c >> 16); p[1] = (unsigned char)(c >> 8); p[2] = (unsigned char)c;
        }
    write_png(path, rgb, 320, 262);
    free(rgb);
    printf("%s\n", path);
}

int debug_session(const char *rom_path)
{
    size_t n;
    char line[256];
    unsigned char *rom = (unsigned char *)file_read(rom_path, &n);
    if (!rom || a26emu_load(rom, n)) { fprintf(stderr, "a26: cannot load %s\n", rom_path); free(rom); return 1; }
    free(rom);
    load_syms(rom_path);
    printf("VCS Studio debugger - %s, %d symbols. Type h for help.\n", rom_path, nsyms);
    show_cpu();
    for (;;) {
        char cmd[32] = "", a1[128] = "", a2[64] = "";
        printf("(a26) ");
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) break;
        sscanf(line, "%31s %127s %63s", cmd, a1, a2);
        a26emu_input(in_swcha, in_fire, 0, in_swchb);
        if (!cmd[0]) continue;
        if (!strcmp(cmd, "q") || !strcmp(cmd, "quit")) break;
        else if (!strcmp(cmd, "h") || !strcmp(cmd, "help")) help();
        else if (!strcmp(cmd, "s")) {
            int k = a1[0] ? atoi(a1) : 1;
            while (k-- > 0) a26emu_step();
            show_cpu();
        } else if (!strcmp(cmd, "f")) {
            int k = a1[0] ? atoi(a1) : 1, l = 0;
            while (k-- > 0) l = a26emu_frame();
            printf("%d lines\n", l);
            show_cpu();
        } else if (!strcmp(cmd, "c")) {
            run(a1[0] ? atoi(a1) : 600);
        } else if (!strcmp(cmd, "ab")) {
            int found = 0;
            for (int i = 0; i < narm_syms && !found; i++)
                if (!strcmp(arm_syms[i].name, a1) && nabps < 8) { abps[nabps++] = arm_syms[i].addr; found = 1; }
            if (!found) printf("no ARM function %s (or 8 already set)\n", a1);
            else { a26emu_arm_breakpoints(abps, nabps); printf("ARM breakpoint %d at %s (%08X)\n", nabps - 1, a1, abps[nabps - 1]); }
        } else if (!strcmp(cmd, "w") || !strcmp(cmd, "wd")) {
            watch *w = &watches[nwatches];
            unsigned a = 0;
            int ok = 0, dd = !strcmp(cmd, "wd");
            if (nwatches == 8) { printf("8 watches already\n"); continue; }
            if (dd) {
                for (int i = 0; i < ndds; i++) if (!strcmp(dds[i].name, a1)) { a = dds[i].addr; ok = 1; }
                if (!ok && !parse_addr(a1, &a)) ok = 1;
            } else ok = !parse_addr(a1, &a) && a >= 0x80 && a <= 0xFF;
            if (!ok) { printf("unknown %s\n", dd ? "display data name" : "RAM variable ($80-$FF)"); continue; }
            w->dd = dd;
            w->off = a;
            w->len = a2[0] ? (unsigned)strtoul(a2, NULL, 0) : 1;
            if (w->len > 64) w->len = 64;
            if (!dd && a + w->len > 0x100) w->len = 0x100 - a;
            snprintf(w->what, sizeof w->what, "%s", a1);
            if (dd) a26emu_arm_watch(0x40000800u + a, w->len);
            printf("watch %d on %s, %u bytes\n", nwatches++, a1, w->len);
        } else if (!strcmp(cmd, "wl")) {
            for (int i = 0; i < nwatches; i++) printf("%d  %s %s %u bytes\n", i, watches[i].dd ? "dd" : "ram", watches[i].what, watches[i].len);
        } else if (!strcmp(cmd, "wx")) {
            int i = atoi(a1);
            if (i >= 0 && i < nwatches) { memmove(watches + i, watches + i + 1, sizeof *watches * (size_t)(nwatches - i - 1)); nwatches--; }
        } else if (!strcmp(cmd, "b")) {
            unsigned a;
            if (parse_addr(a1, &a) || nbps == 16) printf("unknown address or label\n");
            else { bps[nbps++] = (uint16_t)a; printf("breakpoint %d at %04X\n", nbps - 1, a); }
        } else if (!strcmp(cmd, "bl")) {
            for (int i = 0; i < nbps; i++) printf("%d  %04X %s\n", i, bps[i], name_of(bps[i]) ? name_of(bps[i]) : "");
        } else if (!strcmp(cmd, "bd")) {
            int i = atoi(a1);
            if (i >= 0 && i < nbps) { memmove(bps + i, bps + i + 1, sizeof *bps * (size_t)(nbps - i - 1)); nbps--; }
        } else if (!strcmp(cmd, "r")) show_cpu();
        else if (!strcmp(cmd, "d")) {
            unsigned a;
            a26emu_cpu c;
            a26emu_cpu_state(&c);
            if (parse_addr(a1, &a)) a = c.pc;
            for (int i = 0; i < 12; i++) {
                char dis[96];
                const char *lbl = name_of((uint16_t)a);
                int len = a26emu_disasm((uint16_t)a, dis, sizeof dis, name_of);
                printf("  %04X  %-16s %s\n", a, lbl ? lbl : "", dis);
                a += (unsigned)len;
            }
        } else if (!strcmp(cmd, "m")) {
            unsigned a = 0x80;
            if (a1[0]) parse_addr(a1, &a);
            show_ram(a, a2[0] ? (unsigned)strtoul(a2, NULL, 0) : 128);
        } else if (!strcmp(cmd, "dd")) {
            show_dd(a1, a2[0] ? atoi(a2) : 32);
        } else if (!strcmp(cmd, "ee")) {
            unsigned a = (unsigned)strtoul(a1, NULL, 16), k = a2[0] ? (unsigned)strtoul(a2, NULL, 0) : 32;
            for (unsigned i = 0; i < k; i += 16) {
                printf("%04X:", (a + i) & 0x7FFF);
                for (unsigned j = 0; j < 16 && i + j < k; j++) printf(" %02X", a26emu_eeprom()[(a + i + j) & 0x7FFF]);
                printf("\n");
            }
        } else if (!strcmp(cmd, "arm")) {
            const a26emu_arm_stats *s = a26emu_arm();
            for (int i = 0; i < s->calls; i++) printf("call %d: %u instructions\n", i, s->instr[i]);
            printf("total %u\n", s->total);
        } else if (!strcmp(cmd, "pad")) {
            a26emu_paddle(atoi(a1), atoi(a2));
            printf("paddle %d = %d\n", atoi(a1) & 1, atoi(a2));
        } else if (!strcmp(cmd, "key")) {
            /* keyboard controller: key 1 5 # (empty = release all) */
            static const char order[] = "123456789*0#";
            uint16_t keys = 0;
            for (char *p = a1; *p; p++) if (strchr(order, *p)) keys |= (uint16_t)(1u << (strchr(order, *p) - order));
            for (char *p = a2; *p; p++) if (strchr(order, *p)) keys |= (uint16_t)(1u << (strchr(order, *p) - order));
            a26emu_keypad(1, keys);
            printf("keys 0x%03X\n", keys);
        } else if (!strcmp(cmd, "in")) {
            in_swcha = 0xFF;
            in_fire = 0;
            for (char *p = a1; *p; p++) {
                switch (toupper((unsigned char)*p)) {
                case 'U': in_swcha &= 0xEF; break;
                case 'D': in_swcha &= 0xDF; break;
                case 'L': in_swcha &= 0xBF; break;
                case 'R': in_swcha &= 0x7F; break;
                case 'F': in_fire = 1; break;
                }
            }
        } else if (!strcmp(cmd, "reset")) {
            a26emu_input(in_swcha, in_fire, 0, 0x0A);
            a26emu_frame();
            a26emu_input(in_swcha, in_fire, 0, in_swchb);
            show_cpu();
        } else if (!strcmp(cmd, "shot")) shot(a1[0] ? a1 : "build/debug.png");
        else printf("unknown command (h for help)\n");
    }
    return 0;
}
