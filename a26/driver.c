/*
 * driver.c - CDFJ driver selection.
 *
 * The original driver (cdfdriver20190317, as shipped with Collect and Space
 * Hive) is part of the SDK. Open CDFJ is a reworked driver with the same
 * interface (thumb entry points at 0x751/0x755/0x759/0x75D, same memory
 * map) plus an identification block at 0x740:
 *
 *     0x740  "OCDJ"   0x744  version (BCD, 0x0102)   0x746  capabilities
 *     0x748  first byte of the free ARM RAM          0x74C  its size
 *
 * Open CDFJ is not redistributed with the SDK: `a26 driver install` copies
 * the user's copy to ~/.local/share/a26/drivers/opencdfj.bin.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver.h"
#include "util.h"

static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

int driver_identify(const unsigned char *img, size_t len, driver_info *info, char *err, size_t errlen)
{
    memset(info, 0, sizeof *info);
    if (len < DRIVER_SIZE) { snprintf(err, errlen, "a CDFJ driver is %d bytes, this is %zu", DRIVER_SIZE, len); return -1; }
    /* every CDFJ driver: ARM reset vector and the four thumb stubs
     * "ldr r4, [pc, #n]; bx r4" at 0x750 */
    for (int i = 0; i < 4; i++) {
        const unsigned char *t = img + 0x750 + 4 * i;
        if (t[1] != 0x4C || t[2] != 0x20 || t[3] != 0x47) {
            snprintf(err, errlen, "not a CDFJ driver (no entry point at 0x%03X)", 0x751 + 4 * i);
            return -1;
        }
    }
    if (!memcmp(img + 0x740, "OCDJ", 4)) {
        info->open = 1;
        info->version = img[0x744] | img[0x745] << 8;
        if (img[0x746] & 1) { info->extra_ram = rd32(img + 0x748); info->extra_size = rd32(img + 0x74C); }
        if (info->extra_size > 0x800 || (info->extra_size && (info->extra_ram < 0x40000000 || info->extra_ram + info->extra_size > 0x40000800))) {
            snprintf(err, errlen, "Open CDFJ identification block is damaged (RAM 0x%08X, %u bytes)", info->extra_ram, info->extra_size);
            return -1;
        }
    }
    return 0;
}

const char *driver_user_dir(void)
{
    static char dir[1024];
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && *xdg) snprintf(dir, sizeof dir, "%s/a26/drivers", xdg);
    else snprintf(dir, sizeof dir, "%s/.local/share/a26/drivers", home ? home : ".");
    return dir;
}

static int check_file(const char *path, int want_open, char *err, size_t errlen)
{
    size_t len;
    unsigned char *img = (unsigned char *)file_read(path, &len);
    driver_info info;
    if (!img) { snprintf(err, errlen, "cannot read %s", path); return -1; }
    int r = driver_identify(img, len, &info, err, errlen);
    free(img);
    if (r) return -1;
    if (want_open && !info.open) { snprintf(err, errlen, "%s is not Open CDFJ (no OCDJ block at 0x740)", path); return -1; }
    return 0;
}

int driver_resolve(const char *driver, const char *driver_file, char *path, size_t pathlen, char *err, size_t errlen)
{
    if (driver_file && *driver_file) {
        snprintf(path, pathlen, "%s", driver_file);
        if (!file_exists(path)) { snprintf(err, errlen, "driver_file %s not found", path); return -1; }
        return check_file(path, 0, err, errlen);
    }
    if (!driver || !*driver || !strcmp(driver, "original")) {
        snprintf(path, pathlen, "%s/driver/cdfj_driver.bin", sdk_root());
        return 0;
    }
    if (strcmp(driver, "open")) {
        snprintf(err, errlen, "unknown driver \"%s\" (original or open)", driver);
        return -1;
    }
    const char *env = getenv("A26_DRIVERS");
    char cand[3][1100];
    int n = 0;
    if (env && *env) snprintf(cand[n++], sizeof cand[0], "%s/opencdfj.bin", env);
    snprintf(cand[n++], sizeof cand[0], "%s/opencdfj.bin", driver_user_dir());
    snprintf(cand[n++], sizeof cand[0], "%s/driver/private/opencdfj.bin", sdk_root());
    for (int i = 0; i < n; i++)
        if (file_exists(cand[i])) {
            snprintf(path, pathlen, "%s", cand[i]);
            return check_file(path, 1, err, errlen);
        }
    snprintf(err, errlen,
             "Open CDFJ is not installed. Install your copy once with\n"
             "    a26 driver install /path/to/opencdfj.bin\n"
             "or set driver = \"original\" in project.toml");
    return -1;
}

static void print_info(const char *what, const unsigned char *img, size_t len)
{
    driver_info info;
    char e[256];
    if (driver_identify(img, len, &info, e, sizeof e)) { printf("%-12s %s\n", what, e); return; }
    if (info.open)
        printf("%-12s Open CDFJ %d.%d.%d, %u bytes of free ARM RAM at 0x%08X\n", what,
               info.version >> 8, (info.version >> 4) & 15, info.version & 15, info.extra_size, info.extra_ram);
    else
        printf("%-12s original CDFJ driver\n", what);
}

static const char *opt_of(int argc, char **argv, const char *name)
{
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}

int cmd_driver(int argc, char **argv)
{
    const char *sub = argc > 1 ? argv[1] : "list";
    char err[512], path[1100];
    if (!strcmp(sub, "list")) {
        size_t len;
        unsigned char *img;
        snprintf(path, sizeof path, "%s/driver/cdfj_driver.bin", sdk_root());
        if ((img = (unsigned char *)file_read(path, &len))) { print_info("original", img, len); free(img); }
        if (!driver_resolve("open", NULL, path, sizeof path, err, sizeof err) &&
            (img = (unsigned char *)file_read(path, &len))) {
            print_info("open", img, len);
            printf("             %s\n", path);
            free(img);
        } else
            printf("%-12s not installed (a26 driver install opencdfj.bin)\n", "open");
        return 0;
    }
    if (!strcmp(sub, "install")) {
        if (argc < 3) { fprintf(stderr, "usage: a26 driver install opencdfj.bin\n"); return 1; }
        if (check_file(argv[2], 1, err, sizeof err)) { fprintf(stderr, "a26: %s\n", err); return 1; }
        size_t len;
        char *img = file_read(argv[2], &len);
        char cmd[1200];
        snprintf(cmd, sizeof cmd, "%s", driver_user_dir());
        dir_make(cmd);
        snprintf(path, sizeof path, "%s/opencdfj.bin", driver_user_dir());
        int r = file_write(path, img, DRIVER_SIZE);
        if (!r) print_info("installed", (unsigned char *)img, len);
        free(img);
        if (r) { fprintf(stderr, "a26: cannot write %s\n", path); return 1; }
        printf("             %s\nProjects use it with driver = \"open\" under [cartridge] in project.toml.\n", path);
        return 0;
    }
    if (!strcmp(sub, "info")) {
        if (argc < 3) { fprintf(stderr, "usage: a26 driver info game.bin\n"); return 1; }
        size_t len;
        unsigned char *img = (unsigned char *)file_read(argv[2], &len);
        if (!img) { fprintf(stderr, "a26: cannot read %s\n", argv[2]); return 1; }
        print_info(argv[2], img, len);
        free(img);
        return 0;
    }
    if (!strcmp(sub, "swap")) {
        const char *to = opt_of(argc, argv, "--to"), *out = opt_of(argc, argv, "-o");
        if (argc < 3 || !to) { fprintf(stderr, "usage: a26 driver swap game.bin --to open|original [-o out.bin]\n"); return 1; }
        if (driver_resolve(to, NULL, path, sizeof path, err, sizeof err)) { fprintf(stderr, "a26: %s\n", err); return 1; }
        size_t len, dlen;
        unsigned char *rom = (unsigned char *)file_read(argv[2], &len);
        unsigned char *drv = (unsigned char *)file_read(path, &dlen);
        driver_info info;
        if (!rom || len != 32768 || driver_identify(rom, len, &info, err, sizeof err)) {
            fprintf(stderr, "a26: %s is not a 32 KB CDFJ ROM\n", argv[2]);
            free(rom); free(drv);
            return 1;
        }
        memcpy(rom, drv, DRIVER_SIZE);
        char outp[1100];
        if (out) snprintf(outp, sizeof outp, "%s", out);
        else {
            const char *dot = strrchr(argv[2], '.');
            snprintf(outp, sizeof outp, "%.*s_%s.bin", dot ? (int)(dot - argv[2]) : (int)strlen(argv[2]), argv[2], to);
        }
        int r = file_write(outp, rom, len);
        free(rom); free(drv);
        if (r) { fprintf(stderr, "a26: cannot write %s\n", outp); return 1; }
        printf("%s: %s driver\n", outp, to);
        return 0;
    }
    fprintf(stderr, "usage: a26 driver list | install <file> | info <rom> | swap <rom> --to open|original [-o out]\n");
    return 1;
}
