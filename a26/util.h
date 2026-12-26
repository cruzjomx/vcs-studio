/*
 * util.h - small helpers shared by the a26 tool and VCS Studio: a JSON
 * reader/writer good enough for asset files, a project.toml reader, file
 * and process helpers.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_UTIL_H
#define A26_UTIL_H
#include <stddef.h>
#include <stdio.h>

/* ---- JSON ---- */
typedef enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } jtype;
typedef struct jval {
    jtype type;
    double num;
    char *str;                 /* J_STR value, or member key */
    struct jval *kids;         /* J_ARR items / J_OBJ members */
    int n;
} jval;

jval *json_parse(const char *text, char *err, size_t errlen);
jval *json_load(const char *path, char *err, size_t errlen);
void json_free(jval *v);
jval *json_get(const jval *obj, const char *key);
int json_int(const jval *obj, const char *key, int def);
const char *json_str(const jval *obj, const char *key, const char *def);
/* numbers may also be written as "0x1E" strings */
int json_as_int(const jval *v, int def);

/* ---- project.toml ---- */
typedef struct {
    char name[64];
    char version[32];
    char standard[8];          /* NTSC, PAL, PAL60 */
    int lines;                 /* kernel lines */
    int missiles;
    int max_sprites;
    int avox;
    int save_base;
    int user_display;
    int line_colors;           /* COLUPF/COLUBK per line */
    int asym;                  /* asymmetric playfield */
    char controllers[16];      /* joystick, paddles, keypad */
    int paddles;               /* 1 or 2 when controllers = paddles */
    char driver[16];           /* original or open (CDFJ driver) */
    char driver_file[512];     /* explicit driver image, overrides driver */
    char cart[8];              /* cdfj, or a plain cartridge: 4k 8k 16k 32k */
    int superchip;             /* 128 more bytes of RAM, 8k or more */
} a26_project;

int project_load(const char *path, a26_project *p, char *err, size_t errlen);
void project_defaults(a26_project *p, const char *name);
void project_set_pal(a26_project *p, int scenes);
int project_save(const char *path, const a26_project *p);
/* Size in KB of a cartridge without an ARM (4, 8, 16, 32); 0 for CDFJ. */
int cart_kb(const char *type);
#define project_classic(p) cart_kb((p)->cart)

/* ---- files and processes ---- */
char *file_read(const char *path, size_t *len);
int file_write(const char *path, const void *data, size_t len);
int file_exists(const char *path);
long file_mtime(const char *path);
int dir_make(const char *path);
int copy_tree(const char *src, const char *dst);
int run_cmd(const char *fmt, ...);
const char *sdk_root(void);       /* $A26_SDK or the install prefix */
void path_prepend_self(void);     /* bundled tools first in PATH */
const char *cc2600_headers(void);
int docs_open(const char *what, char *path, size_t n);
 /* $CC2600_HEADERS or the install prefix */
int write_png(const char *path, const unsigned char *rgb, int w, int h);

#define A26_VERSION "3.0.0"
#define A26_COPYRIGHT "(c) 2026 JCV Games"

#endif
