/*
 * util.c - JSON, project.toml, file, process and PNG helpers.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "util.h"

/* ======================================================================== */
/* JSON                                                                     */
/* ======================================================================== */
typedef struct { const char *p; char *err; size_t errlen; int line; } jparser;

static void jerr(jparser *ps, const char *msg)
{
    if (ps->err && !ps->err[0]) snprintf(ps->err, ps->errlen, "line %d: %s", ps->line, msg);
}

static void skip_ws(jparser *ps)
{
    for (;;) {
        while (isspace((unsigned char)*ps->p)) { if (*ps->p == '\n') ps->line++; ps->p++; }
        if (ps->p[0] == '/' && ps->p[1] == '/') { while (*ps->p && *ps->p != '\n') ps->p++; continue; }
        break;
    }
}

static char *parse_string(jparser *ps)
{
    size_t cap = 32, n = 0;
    char *s = malloc(cap);
    ps->p++;
    while (*ps->p && *ps->p != '"') {
        char c = *ps->p++;
        if (c == '\\') {
            c = *ps->p++;
            if (c == 'n') c = '\n'; else if (c == 't') c = '\t';
            else if (c == 'u') { c = '?'; ps->p += 4; }
        }
        if (n + 2 > cap) s = realloc(s, cap *= 2);
        s[n++] = c;
    }
    if (*ps->p != '"') { jerr(ps, "unterminated string"); free(s); return NULL; }
    ps->p++;
    s[n] = 0;
    return s;
}

static int parse_value(jparser *ps, jval *v);

static int parse_list(jparser *ps, jval *v, char close, int keyed)
{
    int cap = 4;
    v->kids = calloc((size_t)cap, sizeof(jval));
    ps->p++;
    skip_ws(ps);
    if (*ps->p == close) { ps->p++; return 0; }
    for (;;) {
        char *key = NULL;
        skip_ws(ps);
        if (keyed) {
            if (*ps->p != '"') { jerr(ps, "expected a key"); return -1; }
            if (!(key = parse_string(ps))) return -1;
            skip_ws(ps);
            if (*ps->p != ':') { jerr(ps, "expected ':'"); free(key); return -1; }
            ps->p++;
        }
        if (v->n == cap) {
            v->kids = realloc(v->kids, sizeof(jval) * (size_t)(cap *= 2));
            memset(v->kids + v->n, 0, sizeof(jval) * (size_t)(cap - v->n));
        }
        if (parse_value(ps, &v->kids[v->n])) { free(key); return -1; }
        if (keyed) {
            /* the member keeps its key in str; strings move to kids */
            jval *m = &v->kids[v->n];
            if (m->type == J_STR) {
                jval *s = calloc(1, sizeof(jval));
                *s = *m;
                m->kids = s; m->n = -1;
            }
            m->str = key;
        }
        v->n++;
        skip_ws(ps);
        if (*ps->p == ',') { ps->p++; continue; }
        if (*ps->p == close) { ps->p++; return 0; }
        jerr(ps, keyed ? "expected ',' or '}'" : "expected ',' or ']'");
        return -1;
    }
}

static int parse_value(jparser *ps, jval *v)
{
    skip_ws(ps);
    memset(v, 0, sizeof *v);
    switch (*ps->p) {
    case '{': v->type = J_OBJ; return parse_list(ps, v, '}', 1);
    case '[': v->type = J_ARR; return parse_list(ps, v, ']', 0);
    case '"': v->type = J_STR; return (v->str = parse_string(ps)) ? 0 : -1;
    case 't': if (!strncmp(ps->p, "true", 4)) { v->type = J_BOOL; v->num = 1; ps->p += 4; return 0; } break;
    case 'f': if (!strncmp(ps->p, "false", 5)) { v->type = J_BOOL; ps->p += 5; return 0; } break;
    case 'n': if (!strncmp(ps->p, "null", 4)) { ps->p += 4; return 0; } break;
    default:
        if (*ps->p == '-' || isdigit((unsigned char)*ps->p)) {
            char *end;
            v->type = J_NUM;
            v->num = strtod(ps->p, &end);
            ps->p = end;
            return 0;
        }
    }
    jerr(ps, "unexpected character");
    return -1;
}

/* String members are stored as a member whose kids point to the string
 * value (n == -1); these accessors hide that detail. */
static const jval *member_value(const jval *m)
{
    return m->n == -1 ? m->kids : m;
}

jval *json_parse(const char *text, char *err, size_t errlen)
{
    jparser ps = { text, err, errlen, 1 };
    jval *v = calloc(1, sizeof *v);
    if (err && errlen) err[0] = 0;
    if (parse_value(&ps, v)) { json_free(v); return NULL; }
    return v;
}

jval *json_load(const char *path, char *err, size_t errlen)
{
    char *t = file_read(path, NULL);
    jval *v;
    if (!t) { snprintf(err, errlen, "cannot read %s", path); return NULL; }
    v = json_parse(t, err, errlen);
    free(t);
    return v;
}

static void jfree_inner(jval *v)
{
    if (v->n == -1) { jfree_inner(v->kids); free(v->kids); free(v->str); return; }
    for (int i = 0; i < v->n; i++) jfree_inner(&v->kids[i]);
    free(v->kids);
    free(v->str);
}

void json_free(jval *v) { if (v) { jfree_inner(v); free(v); } }

jval *json_get(const jval *o, const char *key)
{
    if (!o || o->type != J_OBJ) return NULL;
    for (int i = 0; i < o->n; i++)
        if (o->kids[i].str && !strcmp(o->kids[i].str, key)) return (jval *)member_value(&o->kids[i]);
    return NULL;
}

int json_as_int(const jval *v, int def)
{
    if (!v) return def;
    if (v->type == J_NUM || v->type == J_BOOL) return (int)v->num;
    if (v->type == J_STR) return (int)strtol(v->str, NULL, 0);
    return def;
}

int json_int(const jval *o, const char *key, int def) { return json_as_int(json_get(o, key), def); }

const char *json_str(const jval *o, const char *key, const char *def)
{
    const jval *v = json_get(o, key);
    return v && v->type == J_STR ? v->str : def;
}

/* ======================================================================== */
/* project.toml: [section] and key = value lines; enough for our schema     */
/* ======================================================================== */
void project_defaults(a26_project *p, const char *name)
{
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name ? name : "game");
    strcpy(p->version, "0.1");
    strcpy(p->standard, "NTSC");
    p->lines = 192;
    p->missiles = 1;
    p->max_sprites = 16;
    p->avox = 1;
    p->save_base = 0x3000;
    p->user_display = 256;
    strcpy(p->controllers, "joystick");
    strcpy(p->driver, "original");
    strcpy(p->cart, "cdfj");
    p->paddles = 2;
}

static void trim(char *s)
{
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    memmove(s, s + strspn(s, " \t"), strlen(s + strspn(s, " \t")) + 1);
}

int project_load(const char *path, a26_project *p, char *err, size_t errlen)
{
    char line[256], section[32] = "";
    int ln = 0;
    FILE *f = fopen(path, "r");
    project_defaults(p, NULL);
    if (!f) { snprintf(err, errlen, "%s not found (run a26 new first)", path); return -1; }
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#'), *eq, *key, *val;
        ln++;
        if (hash && !memchr(line, '"', (size_t)(hash - line))) *hash = 0;
        trim(line);
        if (!line[0]) continue;
        if (line[0] == '[') { sscanf(line, "[%31[^]]", section); continue; }
        if (!(eq = strchr(line, '='))) { snprintf(err, errlen, "%s:%d: expected key = value", path, ln); fclose(f); return -1; }
        *eq = 0; key = line; val = eq + 1;
        trim(key); trim(val);
        if (val[0] == '"') { val++; if (strchr(val, '"')) *strchr(val, '"') = 0; }
        int iv = !strcmp(val, "true") ? 1 : !strcmp(val, "false") ? 0 : (int)strtol(val, NULL, 0);
        if (!strcmp(section, "project")) {
            if (!strcmp(key, "name")) snprintf(p->name, sizeof p->name, "%s", val);
            else if (!strcmp(key, "version")) snprintf(p->version, sizeof p->version, "%s", val);
        } else if (!strcmp(section, "video")) {
            if (!strcmp(key, "standard")) snprintf(p->standard, sizeof p->standard, "%s", val);
            else if (!strcmp(key, "kernel_lines")) p->lines = iv;
        } else if (!strcmp(section, "kernel")) {
            if (!strcmp(key, "missiles")) p->missiles = iv;
            else if (!strcmp(key, "max_sprites")) p->max_sprites = iv;
            else if (!strcmp(key, "user_display")) p->user_display = iv;
            else if (!strcmp(key, "line_colors")) p->line_colors = iv;
            else if (!strcmp(key, "playfield")) p->asym = !strcmp(val, "asymmetric");
        } else if (!strcmp(section, "input")) {
            if (!strcmp(key, "controllers")) snprintf(p->controllers, sizeof p->controllers, "%s", val);
            else if (!strcmp(key, "paddles")) p->paddles = iv;
        } else if (!strcmp(section, "cartridge")) {
            if (!strcmp(key, "driver")) snprintf(p->driver, sizeof p->driver, "%s", val);
            else if (!strcmp(key, "type")) {
                snprintf(p->cart, sizeof p->cart, "%.7s", val);
                for (char *c = p->cart; *c; c++) *c = (char)tolower((unsigned char)*c);
                if (strcmp(p->cart, "cdfj") && !cart_kb(p->cart)) {
                    snprintf(err, errlen, "%s:%d: type is cdfj, 4k, 8k, 16k or 32k", path, ln);
                    fclose(f);
                    return -1;
                }
            }
            else if (!strcmp(key, "superchip")) p->superchip = iv;
            else if (!strcmp(key, "driver_file")) snprintf(p->driver_file, sizeof p->driver_file, "%s", val);
        } else if (!strcmp(section, "atarivox")) {
            if (!strcmp(key, "enabled")) p->avox = iv;
            else if (!strcmp(key, "save_base")) p->save_base = iv;
        }
    }
    fclose(f);
    return 0;
}

/* 228 visible lines, or 214 with the scene engine, whose actors live in
 * the display data that those lines would take */
void project_set_pal(a26_project *p, int scenes)
{
    strcpy(p->standard, "PAL");
    p->lines = scenes ? 214 : 228;
}

int cart_kb(const char *type)
{
    static const char *const names[] = { "4k", "8k", "16k", "32k" };
    for (int i = 0; i < 4; i++) if (!strcmp(type, names[i])) return 4 << i;
    return 0;
}

int project_save(const char *path, const a26_project *p)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    if (project_classic(p)) {
        fprintf(f,
            "# VCS Studio project (Classic: a plain cartridge)\n\n"
            "[project]\nname = \"%s\"\nversion = \"%s\"\n\n"
            "[video]\n# NTSC (262 lines), PAL or PAL60\nstandard = \"%s\"\n\n"
            "[cartridge]\n# 4k, 8k (F8), 16k (F6) or 32k (F4)\ntype = \"%s\"\n"
            "# 128 more bytes of RAM, from 8k up\nsuperchip = %s\n\n"
            "[input]\n# joystick or paddles (left port), for the emulators\ncontrollers = \"%s\"\n\n"
            "[atarivox]\n# phrases and the best score, on the right port\nenabled = %s\n"
            "# first EEPROM byte of this game; use the range allocated to it\nsave_base = 0x%04X\n",
            p->name, p->version, p->standard, p->cart, p->superchip ? "true" : "false",
            strcmp(p->controllers, "paddles") ? "joystick" : "paddles", p->avox ? "true" : "false", p->save_base);
        fclose(f);
        return 0;
    }
    fprintf(f,
        "# VCS Studio project\n\n"
        "[project]\nname = \"%s\"\nversion = \"%s\"\n\n"
        "[video]\n# NTSC (262 lines), PAL or PAL60\nstandard = \"%s\"\n"
        "# visible kernel lines (bands + their 3 header lines)\nkernel_lines = %d\n\n"
        "[kernel]\n# missiles and ball (3 more datastreams per line)\nmissiles = %s\n"
        "# sprites per frame before flicker\nmax_sprites = %d\n"
        "# display data bytes reserved for the game (a26_user_ram())\nuser_display = %d\n"
        "# COLUPF and COLUBK on every line (line_bg(), line_pf_color())\nline_colors = %s\n"
        "# symmetric (16 columns, repeated or mirrored) or asymmetric (40 columns)\nplayfield = \"%s\"\n\n"
        "[input]\n# joystick, paddles or keypad (left port)\ncontrollers = \"%s\"\npaddles = %d\n\n"
        "[cartridge]\n# cdfj; plain cartridges (4k, 8k, 16k, 32k) are a different kind of project\ntype = \"cdfj\"\n# CDFJ driver: original, or open (Open CDFJ, see a26 driver list)\ndriver = \"%s\"\n%s%s%s\n"
        "[atarivox]\nenabled = %s\n"
        "# first EEPROM byte of this game; use the range allocated to it\nsave_base = 0x%04X\n",
        p->name, p->version, p->standard, p->lines, p->missiles ? "true" : "false",
        p->max_sprites, p->user_display, p->line_colors ? "true" : "false", p->asym ? "asymmetric" : "symmetric",
        p->controllers, p->paddles, p->driver[0] ? p->driver : "original",
        p->driver_file[0] ? "driver_file = \"" : "", p->driver_file, p->driver_file[0] ? "\"\n" : "",
        p->avox ? "true" : "false", p->save_base);
    fclose(f);
    return 0;
}

/* ======================================================================== */
/* files, processes                                                         */
/* ======================================================================== */
char *file_read(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n + 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    buf[n] = 0;
    fclose(f);
    if (len) *len = (size_t)n;
    return buf;
}

int file_write(const char *path, const void *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (fwrite(data, 1, len, f) != len) { fclose(f); return -1; }
    return fclose(f);
}

int file_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }
long file_mtime(const char *path) { struct stat st; return stat(path, &st) ? 0 : (long)st.st_mtime; }

int dir_make(const char *path)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++)
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    return mkdir(tmp, 0755) && errno != EEXIST ? -1 : 0;
}

int copy_tree(const char *src, const char *dst)
{
    DIR *d = opendir(src);
    struct dirent *e;
    if (!d) return -1;
    dir_make(dst);
    while ((e = readdir(d))) {
        char s[1024], t[1024];
        struct stat st;
        if (e->d_name[0] == '.') continue;
        snprintf(s, sizeof s, "%s/%s", src, e->d_name);
        snprintf(t, sizeof t, "%s/%s", dst, e->d_name);
        if (stat(s, &st)) continue;
        if (S_ISDIR(st.st_mode)) copy_tree(s, t);
        else {
            size_t n;
            char *b = file_read(s, &n);
            if (b) { file_write(t, b, n); free(b); }
        }
    }
    closedir(d);
    return 0;
}

int run_cmd(const char *fmt, ...)
{
    char cmd[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(cmd, sizeof cmd, fmt, ap);
    va_end(ap);
    if (getenv("A26_VERBOSE")) fprintf(stderr, "+ %s\n", cmd);
    int r = system(cmd);
    return r == -1 ? -1 : WEXITSTATUS(r);
}

static const char *prefix_path(const char *env, const char *rel, char *buf, size_t n)
{
    const char *e = getenv(env);
    char exe[1024];
    ssize_t k;
    if (e && *e) return e;
    /* <prefix>/bin/a26 -> <prefix>/share/vcs-studio/<rel>; a source tree
     * build (a26/a26) -> <tree>/<rel without the share part> */
    k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k > 0) {
        exe[k] = 0;
        char *slash = strrchr(exe, '/');
        if (slash) {
            *slash = 0;
            snprintf(buf, n, "%s/../%s", exe, rel);
            if (file_exists(buf)) return buf;
            snprintf(buf, n, "%s/../share/vcs-studio/%s", exe, rel);
            if (file_exists(buf)) return buf;
        }
    }
    snprintf(buf, n, "/usr/local/share/vcs-studio/%s", rel);
    return buf;
}

/* Puts the directory of the running binary first in PATH, so tools shipped
 * next to it (a26, cc2600 in an AppImage or a prefix) are found. */
void path_prepend_self(void)
{
    char exe[1024], *slash;
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k <= 0) return;
    exe[k] = 0;
    if (!(slash = strrchr(exe, '/'))) return;
    *slash = 0;
    const char *old = getenv("PATH");
    size_t n = strlen(exe) + (old ? strlen(old) : 0) + 2;
    char *p = malloc(n);
    snprintf(p, n, "%s%s%s", exe, old ? ":" : "", old ? old : "");
    setenv("PATH", p, 1);
    free(p);
}

const char *sdk_root(void)
{
    static char buf[2200];
    return prefix_path("A26_SDK", "sdk", buf, sizeof buf);
}

/* Opens the documentation in the browser or the video in the player of the
 * desktop. what: "video", or a page ("guide", "rad"...). path receives the
 * file; returns -1 when it is not there or nothing can open it. */
int docs_open(const char *what, char *path, size_t n)
{
    static char buf[2200];
    const char *root = prefix_path("A26_DOCS", "docs", buf, sizeof buf);
    if (!strcmp(what, "video")) snprintf(path, n, "%s/video/vcs-studio-tutorial.mp4", root);
    else {
        snprintf(path, n, "%s/html/%s.html", root, what);
        if (!file_exists(path)) snprintf(path, n, "%s/%s.md", root, what);      /* the source tree */
    }
    if (!file_exists(path)) return -1;
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return -1;
    return run_cmd("command -v xdg-open > /dev/null && (xdg-open '%s' > /dev/null 2>&1 &)", path) ? -1 : 0;
}

const char *cc2600_headers(void)
{
    static char buf[2200];
    const char *p = prefix_path("CC2600_HEADERS", "third_party/cc2600/headers", buf, sizeof buf);
    if (file_exists(p)) return p;
    return prefix_path("CC2600_HEADERS", "cc2600/headers", buf, sizeof buf);
}

/* ---- PNG (stored deflate blocks: no zlib dependency) ---- */
static uint32_t crc_table[256];

static uint32_t crc32_update(uint32_t c, const unsigned char *b, size_t n)
{
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static void put32(FILE *f, uint32_t v)
{
    fputc((int)(v >> 24), f); fputc((int)(v >> 16) & 255, f); fputc((int)(v >> 8) & 255, f); fputc((int)v & 255, f);
}

static void chunk(FILE *f, const char *type, const unsigned char *d, uint32_t n)
{
    uint32_t c = crc32_update(0xFFFFFFFFu, (const unsigned char *)type, 4);
    put32(f, n);
    fwrite(type, 1, 4, f);
    if (n) fwrite(d, 1, n, f);
    c = crc32_update(c, d, n);
    put32(f, c ^ 0xFFFFFFFFu);
}

int write_png(const char *path, const unsigned char *rgb, int w, int h)
{
    size_t row = (size_t)w * 3 + 1, raw_n = row * (size_t)h, blocks = (raw_n + 65534) / 65535;
    unsigned char *raw = malloc(raw_n), *z = malloc(raw_n + blocks * 5 + 6), *q = z;
    uint32_t a = 1, b = 0;
    FILE *f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return -1; }
    for (int y = 0; y < h; y++) {
        raw[row * (size_t)y] = 0;
        memcpy(raw + row * (size_t)y + 1, rgb + (size_t)y * (size_t)w * 3, (size_t)w * 3);
    }
    *q++ = 0x78; *q++ = 0x01;
    for (size_t off = 0; off < raw_n; off += 65535) {
        size_t n = raw_n - off < 65535 ? raw_n - off : 65535;
        *q++ = off + n == raw_n;
        *q++ = (unsigned char)n; *q++ = (unsigned char)(n >> 8);
        *q++ = (unsigned char)~n; *q++ = (unsigned char)(~n >> 8);
        memcpy(q, raw + off, n);
        q += n;
    }
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    *q++ = (unsigned char)(b >> 8); *q++ = (unsigned char)b; *q++ = (unsigned char)(a >> 8); *q++ = (unsigned char)a;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ih[13] = { 0 };
    ih[0] = (unsigned char)(w >> 24); ih[1] = (unsigned char)(w >> 16); ih[2] = (unsigned char)(w >> 8); ih[3] = (unsigned char)w;
    ih[4] = (unsigned char)(h >> 24); ih[5] = (unsigned char)(h >> 16); ih[6] = (unsigned char)(h >> 8); ih[7] = (unsigned char)h;
    ih[8] = 8; ih[9] = 2;
    chunk(f, "IHDR", ih, 13);
    chunk(f, "IDAT", z, (uint32_t)(q - z));
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
    return 0;
}
