/*
 * main.c - the a26 command line tool.
 *
 *   a26 new <name> [--template t] [--pal] [--no-avox]   create a project
 *   a26 make <name> [--game g] ...                     complete game, no code
 *   a26 new|make <name> --cart 4k|8k|16k|32k ...       cartridge without an ARM
 *   a26 export [file.bin]                              build and copy the ROM
 *   a26 library list|add                               ready-made assets
 *   a26 build                                          build build/<name>.bin
 *   a26 play [file.bin]                                build and play in the built-in emulator
 *   a26 run [--stella|--emu] [--avox]                  build and play
 *   a26 check [--frames n]                             hardware budget report
 *   a26 debug                                          interactive debugger
 *   a26 import sprite|playfield|logo <png> | song <mid>   assets from files
 *   a26 profile [--from n] [--frames n] [--html f]          ARM time per function
 *   a26 shot [file.png] [--frames n]                   screenshot
 *   a26 flash [dir]                                    copy to Harmony/PlusCart
 *   a26 watch                                          rebuild on save
 *   a26 assets                                         compile assets only
 *   a26 kernel eject                                   customize the 6507 kernel
 *   a26 voice file.wav [--rate n]                      preview 4-bit speech
 *   a26 driver list|install|info|swap                  CDFJ driver selection
 *   a26 doctor [--install]                             check dependencies
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "a26emu.h"
#include "assets.h"
#include "import.h"
#include "util.h"
#include "driver.h"
#include "pftemplates.h"
#include "library.h"
#include "maker.h"
#include "classic_maker.h"

static a26_project proj;
static char err[1024];

static int fail(const char *fmt, const char *arg)
{
    fprintf(stderr, "a26: ");
    fprintf(stderr, fmt, arg);
    fputc('\n', stderr);
    return 1;
}

static const char *opt(int argc, char **argv, const char *name, const char *def)
{
    for (int i = 0; i < argc - 1; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return def;
}

static int flag(int argc, char **argv, const char *name)
{
    for (int i = 0; i < argc; i++) if (!strcmp(argv[i], name)) return 1;
    return 0;
}

static int load_project(void)
{
    if (project_load("project.toml", &proj, err, sizeof err)) return fail("%s", err);
    dir_make("build");
    return 0;
}

static const char *templates_root(void)
{
    static char buf[2300];
    const char *e = getenv("A26_TEMPLATES");
    if (e) return e;
    snprintf(buf, sizeof buf, "%s/../templates", sdk_root());
    return buf;
}

/* Writes path only when the content changed, so make does not rebuild. */
static int replace_if_changed(const char *tmp, const char *path)
{
    size_t a = 0, b = 0;
    char *x = file_read(tmp, &a), *y = file_read(path, &b);
    int same = x && y && a == b && !memcmp(x, y, a);
    free(x); free(y);
    if (same) return unlink(tmp);
    return rename(tmp, path);
}

/* ------------------------------------------------------------------------ */
/* the game name is the folder name: letters, digits and '_' */
static void name_from_folder(const char *dir)
{
    const char *base = strrchr(dir, '/');
    base = base && base[1] ? base + 1 : dir;
    size_t k = 0;
    for (; *base && k + 1 < sizeof proj.name; base++)
        proj.name[k++] = (char)(isalnum((unsigned char)*base) ? *base : '_');
    proj.name[k] = 0;
}

static int name_in(const char *const *names, const char *v);

/* --cart 4k|8k|16k|32k [--superchip]: 1 if it is there and right, 0 without
 * it (or with cdfj), -1 if it is wrong */
static int classic_options(int argc, char **argv, const char *name)
{
    const char *cart = opt(argc, argv, "--cart", "cdfj");
    if (!strcmp(cart, "cdfj")) return 0;
    char low[8] = "";
    for (int i = 0; cart[i] && i < 7; i++) low[i] = (char)tolower((unsigned char)cart[i]);
    if (!cart_kb(low)) return fail("--cart is cdfj, 4k, 8k, 16k or 32k, not %s", cart), -1;
    project_defaults(&proj, name);
    name_from_folder(name);
    strcpy(proj.cart, low);
    proj.superchip = flag(argc, argv, "--superchip");
    if (proj.superchip && cart_kb(low) == 4) return fail("%s", "the Superchip needs --cart 8k or more"), -1;
    if (flag(argc, argv, "--pal")) project_set_pal(&proj, 0);
    if (flag(argc, argv, "--no-avox")) proj.avox = 0;
    return 1;
}

static int unknown_classic(const char *g)
{
    fprintf(stderr, "a26: no Classic game \"%s\":", g);
    for (int i = 0; i < classic_games(); i++) fprintf(stderr, " %s", classic_game_get(i)->name);
    fprintf(stderr, "\n");
    return 1;
}

static int cmd_new(int argc, char **argv)
{
    const char *name = argc > 1 && argv[1][0] != '-' ? argv[1] : NULL;
    const char *tpl = opt(argc, argv, "--template", "blank");
    char src[2400], path[1100];
    if (!name) return fail("%s", "usage: a26 new <name> [--template t]\n"
                                 "  templates: rad (scenes, no code), collect, shooter, platformer, pong, breakout, racer, blank");
    if (file_exists(name)) return fail("%s already exists", name);
    int cl = classic_options(argc, argv, name);
    if (cl < 0) return 1;
    if (cl) {
        maker_options o;
        int g = classic_game_find(tpl);
        if (g < 0) return unknown_classic(tpl);
        classic_defaults(&o, g);
        if (classic_make(name, templates_root(), &o, &proj, err, sizeof err)) return fail("%s", err);
        printf("Created %s from the Classic %s template, %s%s.\n  cd %s && a26 run\n", name, tpl, proj.cart,
               proj.superchip ? " with Superchip" : "", name);
        return 0;
    }
    snprintf(src, sizeof src, "%s/%s", templates_root(), tpl);
    if (!file_exists(src)) return fail("no template \"%s\" (rad, collect, shooter, platformer, pong, breakout, racer, blank)", tpl);
    copy_tree(src, name);
    snprintf(path, sizeof path, "%s/project.toml", name);
    if (project_load(path, &proj, err, sizeof err)) project_defaults(&proj, name);
    name_from_folder(name);
    if (flag(argc, argv, "--pal")) { project_set_pal(&proj, project_has_scenes(name)); maker_pal(name); }
    if (project_has_scenes(name)) proj.user_display = 0;     /* the engine uses that display data */
    if (flag(argc, argv, "--no-avox")) proj.avox = 0;
    project_save(path, &proj);
    snprintf(path, sizeof path, "%s/build", name);
    dir_make(path);
    printf("Created %s from the %s template.\n  cd %s && a26 run\n", name, tpl, name);
    return 0;
}

static int build_assets(void)
{
    if (project_classic(&proj)) {
        if (classic_assets(".", &proj, 1, err, sizeof err)) return fail("%s", err);
        return 0;
    }
    if (config_write("build/a26_config.h.tmp", &proj)) return fail("%s", "cannot write build/a26_config.h");
    replace_if_changed("build/a26_config.h.tmp", "build/a26_config.h");
    replace_if_changed("build/a26_config.asm.tmp", "build/a26_config.asm");
    if (assets_build(".", &proj, err, sizeof err)) return fail("%s", err);
    return 0;
}

static void explain(void)
{
    char *log = file_read("build/make.log", NULL);
    if (!log) return;
    fputs(log, stderr);
    if (strstr(log, "'--assemble'"))
        fprintf(stderr, "hint: this cc2600 is older than 0.5: a26 doctor --install\n");
    if (strstr(log, "CDFJ display data full"))
        fprintf(stderr, "hint: every visible line costs a byte in each stream. In Project settings (project.toml):\n"
                        "      fewer visible lines, user_display = 0, or no missiles or line colors.\n");
    if (strstr(log, "region `ram' overflowed"))
        fprintf(stderr, "hint: ARM RAM (2 KB for variables and stack) is full. Make tables const so they\n"
                        "      stay in ROM, or keep big buffers in display data (a26_user_ram()).\n");
    if (strstr(log, "region `C_code' overflowed") || strstr(log, "Origin Reverse-indexed"))
        fprintf(stderr, "hint: the ARM code does not fit the free ROM banks. Check `a26 check` for the map.\n");
    if (strstr(log, "undefined reference to `a26_sprites'"))
        fprintf(stderr, "hint: no sprite assets yet: add assets/<name>.json with \"type\": \"sprite\".\n");
    free(log);
}

/* Things that build fine but cost a lot on the ARM7: found in the symbols
 * the linker pulled from libgcc. */
static void lint(void)
{
    FILE *p = popen("arm-none-eabi-nm build/arm.elf 2>/dev/null", "r");
    char line[256];
    int fl = 0, dv = 0;
    if (!p) return;
    while (fgets(line, sizeof line, p)) {
        if (strstr(line, "__aeabi_f") || strstr(line, "__aeabi_d") || strstr(line, "__addsf3") || strstr(line, "__adddf3")) fl = 1;
        if (strstr(line, "__aeabi_idiv") || strstr(line, "__aeabi_uidiv") || strstr(line, "__divsi3") || strstr(line, "__udivsi3") ||
            strstr(line, "__aeabi_ldiv") || strstr(line, "__aeabi_uldiv")) dv = 1;
    }
    pclose(p);
    if (fl) fprintf(stderr, "hint: the game uses float or double. The ARM has no floating point: every operation\n"
                            "      is a library call of hundreds of instructions. Use fixed point: fx, FX(1.5), fx_mul().\n");
    if (dv) fprintf(stderr, "hint: the game divides (/ or %%) by a variable. The ARM7 has no divide instruction:\n"
                            "      each one is a loop of 40-100 instructions. Use shifts (x >> 3), fx_div8() or a table.\n");
}

/* A message of cc2600, the way other compilers say it ("src/game.c:12: ..."):
 * Studio and the editors jump to that line. */
static void classic_error(const char *l)
{
    char msg[600], file[300];
    int line;
    const char *on = l;
    while ((on = strstr(on, " on line ")) && sscanf(on, " on line %d of %299[^ (]", &line, file) != 2) on++;
    if (!on) { fprintf(stderr, "%s\n", l); return; }
    snprintf(msg, sizeof msg, "%.*s", (int)(on - l), l);
    if (strstr(msg, "Syntax error: expected "))       /* the whole grammar */
        snprintf(msg, sizeof msg, "Syntax error: something is missing or not allowed here; look also at the end of the line before (a ; or a parenthesis)");
    fprintf(stderr, "%s:%d: error: %s\n", file, line, msg);
}

static int cmd_build(int argc, char **argv)
{
    const char *scene = opt(argc, argv, "--scene", NULL);
    if (scene) setenv("A26_TEST_SCENE", scene, 1); else unsetenv("A26_TEST_SCENE");
    if (load_project() || build_assets()) return 1;
    if (project_classic(&proj)) {
        if (scene) return fail("%s", "--scene is for CDFJ projects");
        if (classic_compile(&proj, err, sizeof err)) {
            char *cl = file_read("build/make.log", NULL);
            if (cl && !strcmp(err, "build failed")) {
                for (char *l = strtok(cl, "\n"); l; l = strtok(NULL, "\n"))       /* without the report of -v */
                    if (strstr(l, "rror") || strstr(l, "too long") || strstr(l, "arning")) classic_error(l);
                free(cl);
                cl = file_read("build/make.log", NULL);
                if (cl) classic_explain(&proj, cl);
            }
            free(cl);
            return fail("%s", err);
        }
        printf("build/%s.bin\n", proj.name);
        return 0;
    }
    int r = run_cmd("make -s -f '%s/mk/a26.mk' NAME='%s' A26_SDK='%s' CC2600_INC='%s' %s > build/make.log 2>&1",
                    sdk_root(), proj.name, sdk_root(), cc2600_headers(),
                    getenv("CC2600") ? "CC2600=\"$CC2600\"" : "");
    if (r) { explain(); return fail("%s", "build failed"); }
    char *log = file_read("build/make.log", NULL);
    if (log && strstr(log, "warning")) fputs(log, stderr);
    free(log);
    lint();
    printf("build/%s.bin\n", proj.name);
    return 0;
}

static int load_rom(void)
{
    char path[256];
    size_t n;
    snprintf(path, sizeof path, "build/%s.bin", proj.name);
    unsigned char *rom = (unsigned char *)file_read(path, &n);
    if (!rom || a26emu_load(rom, n)) { free(rom); return fail("cannot load %s", path); }
    free(rom);
    a26emu_avox(project_classic(&proj) ? classic_avox(".", &proj) : proj.avox || (project_has_scenes(".") & SCENES_SAVE));
    a26emu_set_pal(!strcmp(proj.standard, "PAL"));
    a26emu_keypad(!strcmp(proj.controllers, "keypad"), 0);
    return 0;
}

/* A simple bot for the measuring commands: holds directions, fires, and
 * presses RESET now and then so menus and game states get exercised. */
static void bot_input(int f)
{
    static const uint8_t dirs[] = { 0xFF, 0x7F, 0xBF, 0xEF, 0xDF, 0x6F, 0xAF };
    uint8_t swchb = (f % 300) == 30 ? 0x0A : 0x0B;
    a26emu_input(dirs[(f / 37) % 7], (f / 11) & 1, (f / 13) & 1, swchb);
    a26emu_paddle(0, (f * 3) & 255);
    a26emu_paddle(1, 255 - ((f * 5) & 255));
}

static int cmd_check(int argc, char **argv)
{
    int frames = atoi(opt(argc, argv, "--frames", "600")), lmin = 999, lmax = 0, bad = 0;
    uint32_t vb_max = 0, os_max = 0, vb_sum = 0, vb_n = 0, over = 0;
    int vb_frame = 0;
    static uint32_t vb_hist[4096];
    int pal = !strcmp(proj.standard, "PAL"), want = pal ? 312 : 262;
    if (cmd_build(argc, argv) || load_rom()) return 1;
    if (project_classic(&proj)) return classic_check(&proj, frames, bot_input);
    for (int f = 0; f < frames; f++) {
        bot_input(f);
        int l = a26emu_frame();
        const a26emu_arm_stats *s = a26emu_arm();
        if (f < 2) continue;
        if (l < lmin) lmin = l;
        if (l > lmax) lmax = l;
        if (l != want) {
            bad++;
            if (flag(argc, argv, "-v"))
                printf("  frame %d: %d lines, ARM %u/%u instructions\n", f, l, s->instr[0], s->instr[1]);
        }
        if (s->calls > 0 && s->instr[0] > vb_max) { vb_max = s->instr[0]; vb_frame = f; }
        if (s->calls > 0) { vb_sum += s->instr[0]; if (vb_n < 4096) vb_hist[vb_n] = s->instr[0]; vb_n++; }
        if (s->calls > 1 && s->instr[1] > os_max) os_max = s->instr[1];
    }
    /* Budget estimate: about 500 ARM instructions per TIM64T unit of the
     * phase on a Harmony Encore (Space Hive measurements, v5.1). */
    char *c = file_read("build/a26_config.h", NULL);
    int vb_tim = 0, os_tim = 0;
    if (c) {
        char *p = strstr(c, "A26_VBLANK_TIM ");
        if (p) vb_tim = atoi(p + 15);
        p = strstr(c, "A26_OVERSCAN_TIM ");
        if (p) os_tim = atoi(p + 17);
        free(c);
    }
    uint32_t vb_budget = (uint32_t)vb_tim * 500, os_budget = (uint32_t)(os_tim > 12 ? os_tim - 12 : 1) * 500;
    printf("VCS Studio check: %s (%s, %d frames)\n", proj.name, proj.standard, frames);
    printf("  scanlines      %d..%d (want %d)%s\n", lmin, lmax, want, bad ? "  <-- frames with wrong length" : "  ok");
    for (uint32_t i = 0; i < vb_n && i < 4096; i++) over += vb_hist[i] > vb_budget;
    uint32_t vb_avg = vb_n ? vb_sum / vb_n : 0;
    printf("  ARM VBLANK     %u instructions, %u%% of the Harmony budget%s\n", vb_max,
           vb_budget ? vb_max * 100 / vb_budget : 0, vb_max > vb_budget ? "  <-- too slow for real hardware" : "");
    printf("                 peak at frame %d, typical %u (%u%%)%s\n", vb_frame, vb_avg,
           vb_budget ? vb_avg * 100 / vb_budget : 0, over ? "" : "");
    if (over)
        printf("                 %u frame%s over budget: on a console %s one frame each. Spread the work\n"
               "                 (update half of the enemies per frame, draw a level in pieces).\n",
               over, over > 1 ? "s" : "", over > 1 ? "they repeat" : "it repeats");
    printf("  ARM OVERSCAN   %u instructions, %u%% of the Harmony budget%s\n", os_max,
           os_budget ? os_max * 100 / os_budget : 0, os_max > os_budget ? "  <-- too slow for real hardware" : "");
    char *log = file_read("build/asm.log", NULL);
    if (log) {
        for (char *l = strtok(log, "\n"); l; l = strtok(NULL, "\n"))
            if (strstr(l, "free")) printf("  %s\n", l + strspn(l, " "));
        free(log);
    }
    char *map = file_read("build/arm.map", NULL);
    if (map) {
        char *d = strstr(map, "\n.data "), *b = strstr(map, "\n.bss ");
        unsigned long ds = 0, bs = 0, a;
        if (d) sscanf(d, "\n.data %lx %lx", &a, &ds);
        if (b) sscanf(b, "\n.bss %lx %lx", &a, &bs);
        printf("  ARM RAM        %lu of 2048 bytes for variables (the stack uses the rest)%s\n",
               ds + bs, ds + bs > 1536 ? "  <-- little stack left" : "");
        free(map);
    }
    uint32_t fpc, nf = a26emu_faults(&fpc);
    if (nf) {
        char cmd[128], fn[256] = "?";
        snprintf(cmd, sizeof cmd, "arm-none-eabi-addr2line -f -e build/arm.elf 0x%x", fpc);
        FILE *p = popen(cmd, "r");
        if (p) { if (!fgets(fn, sizeof fn, p)) strcpy(fn, "?"); pclose(p); fn[strcspn(fn, "\n")] = 0; }
        printf("  ARM ERROR      the game stopped in %u frames, at 0x%08X in %s()\n", nf, fpc, fn);
        bad++;
    }
    uint32_t mpc, maddr, mis = a26emu_misaligned(&mpc, &maddr);
    if (mis) {
        char cmd[128], fn[256] = "?";
        snprintf(cmd, sizeof cmd, "arm-none-eabi-addr2line -f -e build/arm.elf 0x%x", mpc);
        FILE *p = popen(cmd, "r");
        if (p) { if (!fgets(fn, sizeof fn, p)) strcpy(fn, "?"); pclose(p); fn[strcspn(fn, "\n")] = 0; }
        printf("  ARM ERROR      %u misaligned word accesses, first at 0x%08X in %s()\n"
               "                 (real hardware writes the wrong bytes, Stella stops)\n", mis, maddr, fn);
        bad++;
    }
    if (proj.avox && proj.save_base == 0x3000)
        printf("  AtariVox       save_base is the default 0x3000: request a range for your game\n");
    return bad || vb_max > vb_budget || os_max > os_budget;
}

typedef struct { unsigned addr; char name[96]; unsigned long long n; } fn_t;

static int cmp_fn(const void *a, const void *b)
{
    const fn_t *x = a, *y = b;
    return y->n > x->n ? 1 : y->n < x->n ? -1 : 0;
}

static int cmd_profile(int argc, char **argv)
{
    int frames = atoi(opt(argc, argv, "--frames", "300"));
    const char *html = opt(argc, argv, "--html", NULL);
    fn_t *fn = calloc(4096, sizeof *fn);
    int nf = 0;
    unsigned long long total = 0;
    char line[512];
    if (project_classic(&proj)) return fail("%s", "a26 profile measures the ARM; a26 check measures this cartridge");
    if (cmd_build(argc, argv) || load_rom()) return 1;
    int from = atoi(opt(argc, argv, "--from", "0"));
    for (int f = 0; f < from; f++) { bot_input(f); a26emu_frame(); }
    a26emu_profile(1);
    for (int f = from; f < from + frames; f++) { bot_input(f); a26emu_frame(); }
    FILE *nm = popen("arm-none-eabi-nm -n build/arm.elf", "r");
    while (nm && fgets(line, sizeof line, nm) && nf < 4096) {
        char t;
        if (sscanf(line, "%x %c %95s", &fn[nf].addr, &t, fn[nf].name) == 3 && (t == 'T' || t == 't')) {
            fn[nf].addr &= ~1u;
            nf++;
        }
    }
    if (nm) pclose(nm);
    for (int i = 0; i < nf; i++) {
        unsigned end = i + 1 < nf ? fn[i + 1].addr : 0x8000;
        for (unsigned a = fn[i].addr; a < end; a += 2) fn[i].n += a26emu_profile_count(a);
        total += fn[i].n;
    }
    qsort(fn, (size_t)nf, sizeof *fn, cmp_fn);
    FILE *h = html ? fopen(html, "w") : NULL;
    if (h) fprintf(h, "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>%s profile</title><style>"
                      "body{font:14px system-ui;margin:2em;max-width:52em}td{padding:2px 10px}"
                      ".b{background:#4a7;height:10px}</style></head><body><h1>%s: ARM profile</h1>"
                      "<p>%d frames, instructions per frame.</p><table>", proj.name, proj.name, frames);
    printf("ARM instructions per frame (%d frames)\n", frames);
    for (int i = 0; i < nf && fn[i].n; i++) {
        unsigned long long per = fn[i].n / (unsigned)frames;
        printf("%10llu  %5.1f%%  %s\n", per, 100.0 * (double)fn[i].n / (double)total, fn[i].name);
        if (h) fprintf(h, "<tr><td>%s</td><td>%llu</td><td><div class=\"b\" style=\"width:%dpx\"></div></td></tr>",
                       fn[i].name, per, (int)(300.0 * (double)fn[i].n / (double)fn[0].n));
    }
    if (h) { fprintf(h, "</table><p>%s</p></body></html>\n", A26_COPYRIGHT); fclose(h); }
    free(fn);
    return 0;
}

static int save_shot(const char *path)
{
    const uint8_t *fb = a26emu_framebuffer();
    const uint32_t *pal = a26emu_palette();
    int h = strcmp(proj.standard, "PAL") ? 262 : 312;
    unsigned char *rgb = malloc(320 * 312 * 3);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t c = pal[fb[y * 160 + x / 2] >> 1];
            unsigned char *p = rgb + (y * 320 + x) * 3;
            p[0] = (unsigned char)(c >> 16); p[1] = (unsigned char)(c >> 8); p[2] = (unsigned char)c;
        }
    int r = write_png(path, rgb, 320, h);
    free(rgb);
    return r;
}

static int cmd_shot(int argc, char **argv)
{
    const char *out = argc > 1 && argv[1][0] != '-' ? argv[1] : "build/shot.png";
    int frames = atoi(opt(argc, argv, "--frames", "120"));
    const char *joy = opt(argc, argv, "--joy", "");
    if (cmd_build(argc, argv) || load_rom()) return 1;
    for (int f = 0; f < frames; f++) {
        uint8_t sw = 0xFF;
        if (strchr(joy, 'U')) sw &= 0xEF;
        if (strchr(joy, 'D')) sw &= 0xDF;
        if (strchr(joy, 'L')) sw &= 0xBF;
        if (strchr(joy, 'R')) sw &= 0x7F;
        a26emu_input(sw, strchr(joy, 'F') != NULL, 0, f == frames / 2 && strchr(joy, 'S') ? 0x0A : 0x0B);
        a26emu_frame();
    }
    if (save_shot(out)) return fail("cannot write %s", out);
    printf("%s\n", out);
    return 0;
}

static int cmd_run(int argc, char **argv)
{
    char rom[256];
    if (cmd_build(argc, argv)) return 1;
    snprintf(rom, sizeof rom, "build/%s.bin", proj.name);
    if (!flag(argc, argv, "--emu") && !run_cmd("command -v stella > /dev/null")) {
        int avox = project_classic(&proj) ? classic_avox(".", &proj) : proj.avox || (project_has_scenes(".") & SCENES_SAVE) || flag(argc, argv, "--avox");
        const char *lc = !strcmp(proj.controllers, "paddles") ? "-lc Paddles" : !strcmp(proj.controllers, "keypad") ? "-lc Keyboard" : "";
        return run_cmd("stella %s %s '%s'", lc, avox ? "-rc AtariVox" : "", rom);
    }
    return run_cmd("a26-player '%s'", rom);
}

/* a26 play [file.bin]: build and play in the built-in emulator, or play a ROM */
static int cmd_play(int argc, char **argv)
{
    char rom[256], opts[512] = "";
    int file = argc > 1 && argv[1][0] != '-';
    for (int i = file ? 2 : 1; i < argc; i++) {         /* the rest is for the player */
        if (strchr(argv[i], '\'')) return fail("%s", "a quote in an option");
        snprintf(opts + strlen(opts), sizeof opts - strlen(opts), " '%s'", argv[i]);
    }
    if (file) return run_cmd("a26-player '%s'%s", argv[1], opts);
    if (cmd_build(1, argv)) return 1;
    snprintf(rom, sizeof rom, "build/%s.bin", proj.name);
    return run_cmd("a26-player '%s'%s", rom, opts);
}

/* a26 export [file.bin]: build and leave the cartridge where it is wanted */
static int cmd_export(int argc, char **argv)
{
    char rom[256], out[1200];
    size_t n;
    if (cmd_build(argc, argv)) return 1;
    snprintf(out, sizeof out, "%s", argc > 1 && argv[1][0] != '-' ? argv[1] : "");
    if (!out[0]) snprintf(out, sizeof out, "%s.bin", proj.name);
    else if (out[strlen(out) - 1] == '/') snprintf(out + strlen(out), sizeof out - strlen(out), "%s.bin", proj.name);
    snprintf(rom, sizeof rom, "build/%s.bin", proj.name);
    char *data = file_read(rom, &n);
    if (!data || file_write(out, data, n)) { free(data); return fail("cannot write %s", out); }
    free(data);
    printf("%s: %zu bytes, ready for Stella, Harmony or PlusCart\n", out, n);
    return 0;
}

/* a26 library list | add sprite|sfx|song <name> [--as n] */
static int cmd_library(int argc, char **argv, int in_project)
{
    static const char *const groups[] = { "heroes", "enemies", "items", "others", "bats" };
    if (argc < 2 || !strcmp(argv[1], "list")) {
        printf("Ready-made assets (a26 library add sprite|sfx|song <name> [--as name]):\n");
        for (int g = 0; g < LIB_GROUPS; g++) {
            printf("  %-8s", groups[g]);
            for (int i = 0; i < lib_sprites(); i++) if (lib_sprite_get(i)->group == g) printf(" %s", lib_sprite_get(i)->name);
            printf("\n");
        }
        printf("  %-8s", "sfx");
        for (int i = 0; i < lib_sounds(); i++) printf(" %s", lib_sound_get(i)->name);
        printf("\n  %-8s", "songs");
        for (int i = 0; i < lib_songs(); i++) printf(" %s", lib_song_get(i)->name);
        printf("\n");
        return 0;
    }
    if (strcmp(argv[1], "add") || argc < 4) return fail("%s", "usage: a26 library list | add sprite|sfx|song <name> [--as name]");
    if (!in_project) return fail("%s", "a26 library add runs inside a project");
    const char *as = opt(argc, argv, "--as", argv[3]);
    char path[600];
    snprintf(path, sizeof path, "assets/%s.json", as);
    if (file_exists(path) && !flag(argc, argv, "--force")) return fail("%s exists (use --force to replace it)", path);
    if (lib_write(argv[2], argv[3], as, 0, ".")) return fail("no \"%s\" of that kind in the library (a26 library list)", argv[3]);
    printf("%s\n", path);
    return 0;
}

static int name_in(const char *const *names, const char *v)
{
    for (int i = 0; names[i]; i++) if (!strcmp(names[i], v)) return i;
    return -1;
}

/* a26 make <name> [--game g] ...: a complete game without code, up to the .bin */
static int cmd_make(int argc, char **argv)
{
    const char *name = argc > 1 && argv[1][0] != '-' ? argv[1] : NULL;
    if (!name || !strcmp(name, "list")) {
        printf("usage: a26 make <name> [--game g] [--hero s] [--enemy s] [--item s] [--levels 1..5]\n"
               "                [--difficulty easy|normal|hard] [--colors night|ocean|forest|lava|dusk]\n"
               "                [--music song|none] [--title TEXT] [--seed n] [--two-players]\n"
               "                [--save-scores] [--paddles] [--pal] [--out file.bin]\n\nGames:\n");
        for (int i = 0; i < maker_games(); i++) printf("  %-10s %s\n", maker_game_get(i)->name, maker_game_get(i)->desc);
        printf("\nGames for a plain cartridge (--cart 4k|8k|16k|32k [--superchip] [--arena 1..3]\n"
               "[--paddles, in duel and bricks]):\n");
        for (int i = 0; i < classic_games(); i++) if (classic_game_get(i)->makes)
            printf("  %-10s %s (%dk%s)\n", classic_game_get(i)->name, classic_game_get(i)->desc, classic_game_get(i)->min_kb,
                   classic_game_get(i)->superchip ? " with Superchip" : " or more");
        printf("\nSprites and songs: a26 library list\n");
        return !name;
    }
    maker_options o;
    int cl = classic_options(argc, argv, name);
    if (cl < 0) return 1;
    const char *g = opt(argc, argv, "--game", cl ? "catch" : "maze");
    int k = cl ? classic_game_find(g) : maker_game_find(g);
    if (cl && k < 0) return unknown_classic(g);
    if (k < 0) return fail("no game \"%s\" (a26 make list)", g);
    if (file_exists(name)) return fail("%s already exists", name);
    if (cl) classic_defaults(&o, k); else maker_defaults(&o, k);
    const char *v;
    if ((v = opt(argc, argv, "--hero", NULL))) snprintf(o.hero, sizeof o.hero, "%s", v);
    if ((v = opt(argc, argv, "--enemy", NULL))) snprintf(o.enemy, sizeof o.enemy, "%s", v);
    if ((v = opt(argc, argv, "--item", NULL))) snprintf(o.item, sizeof o.item, "%s", v);
    if ((v = opt(argc, argv, "--music", NULL))) snprintf(o.song, sizeof o.song, "%s", v);
    if (!strcmp(o.song, "none")) o.song[0] = 0;
    o.levels = cl ? atoi(opt(argc, argv, "--arena", "1")) : atoi(opt(argc, argv, "--levels", "3"));
    if (cl && (o.levels < 1 || o.levels > 3)) return fail("%s", "--arena 1, 2 or 3");
    o.seed = (unsigned)atoi(opt(argc, argv, "--seed", "1"));
    o.two = flag(argc, argv, "--two-players");
    o.save = flag(argc, argv, "--save-scores");
    o.paddles = flag(argc, argv, "--paddles");
    if ((o.difficulty = name_in(maker_difficulties, opt(argc, argv, "--difficulty", "normal"))) < 0) return fail("%s", "--difficulty easy, normal or hard");
    if ((o.colors = name_in(maker_colors, opt(argc, argv, "--colors", "night"))) < 0) return fail("%s", "--colors night, ocean, forest, lava or dusk");
    const char *t = opt(argc, argv, "--title", NULL);
    if (t) {
        memset(o.title, 0, sizeof o.title);
        for (int i = 0; i < 6 && t[i]; i++) o.title[i] = (char)(isalnum((unsigned char)t[i]) ? toupper((unsigned char)t[i]) : ' ');
    }
    const char *out = opt(argc, argv, "--out", NULL);
    char outp[2200] = "", cwd[1024];
    if (out && out[0] != '/' && getcwd(cwd, sizeof cwd)) snprintf(outp, sizeof outp, "%s/%s", cwd, out);
    else if (out) snprintf(outp, sizeof outp, "%s", out);
    if (!cl) {
        project_defaults(&proj, name);
        name_from_folder(name);
        if (flag(argc, argv, "--pal")) project_set_pal(&proj, 1);
    }
    if (cl) {
        if (classic_make(name, templates_root(), &o, &proj, err, sizeof err)) return fail("%s", err);
    } else if (maker_create(name, &o, &proj, err, sizeof err)) return fail("%s", err);
    if (chdir(name)) return fail("cannot enter %s", name);
    if (cl) printf("%s: %s game, %s%s cartridge\n", name, g, proj.cart, proj.superchip ? " Superchip" : "");
    else printf("%s: %s game, %d level%s, no code\n", name, g, o.levels, o.levels > 1 ? "s" : "");
    char *args[2] = { "export", outp };
    if (outp[0] ? cmd_export(2, args) : cmd_build(1, args)) return 1;
    printf("Play it:   cd %s && a26 play\nChange it: vcs-studio %s\n", name, name);
    return 0;
}

static int cmd_flash(int argc, char **argv)
{
    char rom[256], dst[1024] = "";
    size_t n;
    if (cmd_build(argc, argv)) return 1;
    if (argc > 1 && argv[1][0] != '-') snprintf(dst, sizeof dst, "%s", argv[1]);
    else {
        /* first mounted volume under /media/<user> or /run/media/<user> */
        const char *user = getenv("USER");
        const char *bases[] = { "/media", "/run/media" };
        for (int i = 0; i < 2 && !dst[0]; i++) {
            char base[512];
            snprintf(base, sizeof base, "%s/%s", bases[i], user ? user : "");
            DIR *d = opendir(base);
            struct dirent *e;
            while (d && (e = readdir(d)))
                if (e->d_name[0] != '.') { snprintf(dst, sizeof dst, "%s/%s", base, e->d_name); break; }
            if (d) closedir(d);
        }
    }
    if (!dst[0]) return fail("%s", "no cartridge SD card mounted; give the folder: a26 flash /path");
    snprintf(rom, sizeof rom, "build/%s.bin", proj.name);
    char *data = file_read(rom, &n), out[1400];
    snprintf(out, sizeof out, "%s/%s.bin", dst, proj.name);
    if (!data || file_write(out, data, n)) { free(data); return fail("cannot write %s", out); }
    free(data);
    run_cmd("sync");
    printf("%s\n", out);
    return 0;
}

static long newest(const char *dir)
{
    long t = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char p[1024];
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (file_mtime(p) > t) t = file_mtime(p);
    }
    if (d) closedir(d);
    return t;
}

static int cmd_watch(int argc, char **argv)
{
    long last = 0;
    printf("Watching src/, assets/ and project.toml (Ctrl+C to stop)\n");
    for (;;) {
        long t = newest("src");
        if (newest("assets") > t) t = newest("assets");
        if (file_mtime("project.toml") > t) t = file_mtime("project.toml");
        if (t != last) {
            last = t;
            time_t now = time(NULL);
            char ts[16];
            strftime(ts, sizeof ts, "%H:%M:%S", localtime(&now));
            printf("[%s] ", ts);
            fflush(stdout);
            cmd_build(argc, argv);
        }
        usleep(400000);
    }
    return 0;
}

static int cmd_doctor(int argc, char **argv)
{
    static const struct { const char *cmd, *what, *apt; } tools[] = {
        { "cc2600", "C compiler and assembler for the 6507 (cruzjomx fork)", NULL },
        { "arm-none-eabi-gcc", "ARM compiler", "gcc-arm-none-eabi libnewlib-arm-none-eabi" },
        { "stella", "emulator (optional, a26 run --emu works without it)", "stella" },
        { "make", "build tool", "make" },
    };
    int missing = 0, install = flag(argc, argv, "--install");
    printf("VCS Studio %s %s\n  SDK      %s\n  headers  %s%s\n", A26_VERSION, A26_COPYRIGHT, sdk_root(),
           cc2600_headers(), file_exists(cc2600_headers()) ? "" : "  (missing)");
    for (size_t i = 0; i < sizeof tools / sizeof tools[0]; i++) {
        char q[128];
        snprintf(q, sizeof q, "command -v %s > /dev/null", tools[i].cmd);
        int ok = !run_cmd("%s", q);
        /* versions before 0.5 have no built-in assembler */
        if (ok && !strcmp(tools[i].cmd, "cc2600")) ok = !run_cmd("cc2600 --help | grep -q -- --assemble");
        printf("  %-18s %s  %s\n", tools[i].cmd, ok ? "ok     " : "MISSING", tools[i].what);
        if (ok) continue;
        missing++;
        if (!install) continue;
        if (tools[i].apt) run_cmd("sudo apt-get install -y %s", tools[i].apt);
        else if (!strcmp(tools[i].cmd, "cc2600"))
            run_cmd("cargo install --force --git https://github.com/cruzjomx/cc2600");
    }
    if (missing && !install) printf("Run `a26 doctor --install` to install what is missing.\n");
    return missing && !install;
}

static int cmd_kernel(int argc, char **argv)
{
    char src[2300];
    if (argc < 2 || strcmp(argv[1], "eject")) return fail("%s", "usage: a26 kernel eject");
    if (project_classic(&proj)) {
        size_t n;
        if (file_exists("kernel/classic_kernel.asm")) return fail("%s", "kernel/classic_kernel.asm already exists");
        dir_make("kernel");
        snprintf(src, sizeof src, "%s/classic/classic_kernel.asm", sdk_root());
        char *d = file_read(src, &n);
        if (!d || file_write("kernel/classic_kernel.asm", d, n)) { free(d); return fail("cannot copy %s", src); }
        free(d);
        printf("kernel/classic_kernel.asm now draws this project. Count the cycles of every line you\n"
               "touch, and run a26 check: a line of more than 76 shows as a longer frame.\n");
        return 0;
    }
    if (file_exists("kernel/a26_kernel.c")) return fail("%s", "kernel/ already exists");
    dir_make("kernel");
    const char *files[] = { "a26_kernel.c", "a26_kernel.asm" };
    for (int i = 0; i < 2; i++) {
        size_t n;
        char dst[64];
        snprintf(src, sizeof src, "%s/6507/%s", sdk_root(), files[i]);
        snprintf(dst, sizeof dst, "kernel/%s", files[i]);
        char *d = file_read(src, &n);
        if (!d || file_write(dst, d, n)) { free(d); return fail("cannot copy %s", src); }
        free(d);
    }
    printf("kernel/a26_kernel.c and kernel/a26_kernel.asm now build this project's 6507 side.\n"
           "Keep the a26_comm.h contract (sdk/shared) or change the ARM runtime to match.\n");
    return 0;
}

static int cmd_voice(int argc, char **argv)
{
    const char *in = argc > 1 && argv[1][0] != '-' ? argv[1] : NULL;
    int rate = atoi(opt(argc, argv, "--rate", "6000"));
    uint8_t *d;
    size_t n;
    char out[1100];
    if (!in) return fail("%s", "usage: a26 voice file.wav [--rate hz]");
    if (voice_encode(in, rate, &d, &n, err, sizeof err)) return fail("%s", err);
    snprintf(out, sizeof out, "%.*s_4bit.wav", (int)(strlen(in) > 4 ? strlen(in) - 4 : strlen(in)), in);
    voice_preview(out, d, n, rate);
    printf("%s: %zu bytes of ROM, %.2f s at %d Hz\n  listen: %s\n", in, n, n * 2.0 / rate, rate, out);
    free(d);
    return 0;
}

static int cmd_import(int argc, char **argv)
{
    const char *kind = argc > 1 ? argv[1] : "", *file = argc > 2 ? argv[2] : NULL;
    char name[64], out[200];
    if (!file) return fail("%s", "usage: a26 import sprite|playfield|logo|song <file> [--name n] [options]");
    const char *base = strrchr(file, '/') ? strrchr(file, '/') + 1 : file;
    snprintf(name, sizeof name, "%s", opt(argc, argv, "--name", base));
    if (strchr(name, '.')) *strchr(name, '.') = 0;
    for (char *p = name; *p; p++) if (!isalnum((unsigned char)*p)) *p = '_';
    dir_make("assets");
    snprintf(out, sizeof out, "assets/%s.json", name);
    if (file_exists(out) && !flag(argc, argv, "--force")) return fail("%s exists (use --force to replace it)", out);
    int r;
    if (!strcmp(kind, "sprite"))
        r = import_png_sprite(file, name, atoi(opt(argc, argv, "--frame-width", "0")), out, err, sizeof err);
    else if (!strcmp(kind, "playfield"))
        r = import_png_playfield(file, name, atoi(opt(argc, argv, "--row-height", "8")), !flag(argc, argv, "--wide") ? 0 : project_classic(&proj) ? 32 : 1, out, err, sizeof err);
    else if (!strcmp(kind, "logo"))
        r = import_png_logo(file, name, out, err, sizeof err);
    else if (!strcmp(kind, "song"))
        r = import_midi(file, name, atoi(opt(argc, argv, "--melody", "0")), atoi(opt(argc, argv, "--bass", "0")),
                        strcmp(proj.standard, "PAL") ? 60 : 50, out, err, sizeof err);
    else return fail("unknown import kind \"%s\" (sprite, playfield, logo, song)", kind);
    if (r) return fail("%s", err);
    printf("%s\n", out);
    return 0;
}

int debug_session(const char *rom_path);

static int cmd_debug(int argc, char **argv)
{
    char rom[256];
    if (cmd_build(argc, argv)) return 1;
    snprintf(rom, sizeof rom, "build/%s.bin", proj.name);
    return debug_session(rom);
}

static int usage(void)
{
    printf("VCS Studio %s - Atari 2600 development in C  %s\n\n"
           "usage: a26 <command> [options]\n\n"
           "  make <name> [--game g]    a complete game without code, up to the .bin (a26 make list)\n"
           "  new <name> [--template t] [--pal] [--no-avox]   create a project\n"
           "            templates: blank, collect, shooter, platformer, rad, pong, breakout, racer\n"
           "  make|new <name> --cart 4k|8k|16k|32k [--superchip]   Classic: a cartridge without an ARM\n"
           "            games: blank, catch, shooter, duel, climber, maze, bricks\n"
           "  build [--scene s]         build build/<name>.bin (--scene: start at scene s, for testing)\n"
           "  play [file.bin]           build and play in the built-in emulator (or play a ROM)\n"
           "  run [--emu] [--avox]      build and play in Stella (built-in emulator without it)\n"
           "  check [--frames n]        scanlines, time (ARM or 6507), ROM and RAM left\n"
           "  debug                     interactive debugger (breakpoints, RAM, display data)\n"
           "  import sprite|playfield|logo f.png, import song f.mid   create an asset from a file\n"
           "                         (playfield --wide: 40 columns, asymmetric)\n"
           "  profile [--html f]        ARM instructions per function\n"
           "  shot [file.png] [--frames n] [--joy UDLRFS]   screenshot\n"
           "  export [file.bin]         build and copy the ROM where you want it\n"
           "  library list|add          ready-made sprites, sounds and songs\n"
           "  flash [dir]               copy the ROM to a Harmony/PlusCart SD card\n"
           "  watch                     rebuild when src/, assets/ or project.toml change\n"
           "  assets                    compile assets/*.json into build/assets.c\n"
           "  kernel eject              copy the 6507 kernel into the project to customize it\n"
           "  voice file.wav [--rate n] preview a WAV as 4-bit digital speech\n"
           "  playfield list|preview|new   ready-made playfields: maze, rooms, bricks...\n"
           "  driver list|install|info|swap   CDFJ drivers: original or Open CDFJ\n"
           "  docs [page|video]         opens the guide, a page of it or the video tutorial\n"
           "  doctor [--install]        check and install the toolchain\n"
           "  version\n", A26_VERSION, A26_COPYRIGHT);
    return 0;
}

/* a26 playfield list | preview <template> [out.png] [--wide] [--seed n]
 *               | new <name> --from <template> [--seed n]   (in a project) */
static int cmd_playfield(int argc, char **argv, int in_project)
{
    const char *sub = argc > 1 ? argv[1] : "list";
    if (!strcmp(sub, "list")) {
        printf("Playfield templates (a26 playfield new <name> --from <template>):\n");
        for (int i = 0; i < pft_count(); i++) printf("  %-10s %s\n", pft_get(i)->name, pft_get(i)->desc);
        return 0;
    }
    int classic = in_project && project_classic(&proj);
    int wide = flag(argc, argv, "--wide") ? (classic ? 32 : 1) : classic ? 16 : in_project && proj.asym;
    unsigned seed = (unsigned)atoi(opt(argc, argv, "--seed", "0"));
    uint64_t rows[64];
    int rh, n, t;
    if (!strcmp(sub, "preview")) {
        if (argc < 3) return fail("%s", "usage: a26 playfield preview <template> [out.png] [--wide] [--seed n]");
        if ((t = pft_find(argv[2])) < 0) return fail("no template \"%s\" (a26 playfield list)", argv[2]);
        n = pft_make(t, wide, seed, rows, &rh);
        const char *out = argc > 3 && argv[3][0] != '-' ? argv[3] : "playfield.png";
        static unsigned char rgb[160 * 192 * 3], big[320 * 192 * 3];
        const unsigned char bg[3] = { 20, 24, 60 }, fg[3] = { 120, 200, 120 };
        if (wide == 32) for (int i = 0; i < n; i++) rows[i] <<= 4;
        pft_render(rows, n, rh, wide && wide != 16, 1, rgb, 192, bg, fg);
        for (int y = 0; y < 192; y++)               /* wide pixels, like the TV */
            for (int x = 0; x < 320; x++) memcpy(big + 3 * (y * 320 + x), rgb + 3 * (y * 160 + x / 2), 3);
        if (write_png(out, big, 320, 192)) return fail("cannot write %s", out);
        printf("%s: %s, %d rows of %d lines, %d columns\n", out, argv[2], n, rh, wide >= 16 ? wide : wide ? 40 : 16);
        return 0;
    }
    if (!strcmp(sub, "new")) {
        const char *from = opt(argc, argv, "--from", NULL);
        if (!in_project) return fail("%s", "a26 playfield new runs inside a project");
        if (argc < 3 || argv[2][0] == '-' || !from) return fail("%s", "usage: a26 playfield new <name> --from <template> [--seed n]");
        if ((t = pft_find(from)) < 0) return fail("no template \"%s\" (a26 playfield list)", from);
        char path[600];
        snprintf(path, sizeof path, "assets/%s.json", argv[2]);
        if (file_exists(path) && !flag(argc, argv, "--force")) return fail("%s exists (use --force to replace it)", path);
        n = pft_make(t, wide, seed, rows, &rh);
        if (pft_write_json(path, argv[2], wide, rows, n, rh)) return fail("cannot write %s", path);
        char up[64];
        size_t k = 0;
        for (const char *q = argv[2]; *q && k + 1 < sizeof up; q++) up[k++] = (char)(isalnum((unsigned char)*q) ? toupper((unsigned char)*q) : '_');
        up[k] = 0;
        if (project_classic(&proj))
            printf("%s: %s template\n  show it with pf_load(PF_%s)\n", path, from, up);
        else printf("%s: %s template, %d rows of %d lines (%d lines tall), %d columns\n"
               "  draw it with pf_load%s(pf_%s, PF_%s_ROWS, PF_%s_HEIGHT, y) or name it in a scene\n",
               path, from, n, rh, n * rh, wide ? 40 : 16, wide ? "40" : "", argv[2], up, up);
        return 0;
    }
    return fail("%s", "usage: a26 playfield list | preview <template> [out.png] | new <name> --from <template>");
}

int main(int argc, char **argv)
{
    path_prepend_self();
    if (argc < 2) return usage();
    const char *c = argv[1];
    argc--; argv++;
    if (!strcmp(c, "new")) return cmd_new(argc, argv);
    if (!strcmp(c, "play") && argc > 1 && argv[1][0] != '-') return cmd_play(argc, argv);
    if (!strcmp(c, "docs")) {
        char path[2400];
        int r = docs_open(argc > 1 ? argv[1] : "guide", path, sizeof path);
        if (r && !file_exists(path)) return fail("no page \"%s\" (a26 docs guide, quickstart, no-code, rad, manual, cookbook... or video)", argv[1]);
        printf("%s\n", path);
        return 0;
    }
    if (!strcmp(c, "make")) return cmd_make(argc, argv);
    if (!strcmp(c, "library")) return cmd_library(argc, argv, file_exists("project.toml"));
    if (!strcmp(c, "doctor")) return cmd_doctor(argc, argv);
    if (!strcmp(c, "voice")) return cmd_voice(argc, argv);
    if (!strcmp(c, "driver")) return cmd_driver(argc, argv);
    if (!strcmp(c, "playfield") && (argc < 2 || strcmp(argv[1], "new"))) return cmd_playfield(argc, argv, file_exists("project.toml") && !load_project());
    if (!strcmp(c, "version") || !strcmp(c, "--version")) { printf("a26 %s %s\n", A26_VERSION, A26_COPYRIGHT); return 0; }
    if (!strcmp(c, "help") || !strcmp(c, "--help") || !strcmp(c, "-h")) return usage();
    if (load_project()) return 1;
    if (!strcmp(c, "build")) return cmd_build(argc, argv);
    if (!strcmp(c, "assets")) return build_assets();
    if (!strcmp(c, "play")) return cmd_play(argc, argv);
    if (!strcmp(c, "run")) return cmd_run(argc, argv);
    if (!strcmp(c, "check")) return cmd_check(argc, argv);
    if (!strcmp(c, "debug")) return cmd_debug(argc, argv);
    if (!strcmp(c, "import")) return cmd_import(argc, argv);
    if (!strcmp(c, "playfield")) return cmd_playfield(argc, argv, 1);
    if (!strcmp(c, "profile")) return cmd_profile(argc, argv);
    if (!strcmp(c, "shot")) return cmd_shot(argc, argv);
    if (!strcmp(c, "export")) return cmd_export(argc, argv);
    if (!strcmp(c, "flash")) return cmd_flash(argc, argv);
    if (!strcmp(c, "watch")) return cmd_watch(argc, argv);
    if (!strcmp(c, "kernel")) return cmd_kernel(argc, argv);
    fprintf(stderr, "a26: unknown command \"%s\"\n", c);
    return usage(), 1;
}
