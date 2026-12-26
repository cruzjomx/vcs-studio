/*
 * classic.c - builds and measures VCS Studio Classic projects.
 *
 * The same assets/<name>.json files of a CDFJ project become tables for the
 * 6507, src/<name>.c is compiled by cc2600, and the result is a 4K, 8K, 16K or
 * 32K cartridge. The last bank holds the kernel (sdk/classic), the drawings
 * and the sounds; the game has the other ones.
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
#include "a26emu.h"
#include "assets.h"
#include "classic.h"
#include "speech.h"

#define MAX_ITEMS 256

typedef struct { char name[64], label[72]; int n; } item;   /* one drawing, one song... */
typedef struct { item it[MAX_ITEMS]; int n; } items;

typedef struct {
    int lanes, wide;            /* which of the three kernels */
    int nothing;                /* the empty drawing of the lanes */
    FILE *d;                    /* build/classic_data.asm */
    FILE *h;                    /* build/assets.h */
    items spr, pf, sfx, song, phrase, text;
    char letters[64];           /* the ones the texts use, after the digits and a blank */
    int spr_h[MAX_ITEMS], song_loop[MAX_ITEMS], song_vol[MAX_ITEMS];
    uint8_t notes[128][2];
    const a26_project *p;
    char *err;
    size_t errlen;
} ctx;

static int bad(ctx *c, const char *fmt, const char *a, const char *b)
{
    snprintf(c->err, c->errlen, fmt, a, b);
    return -1;
}

static void bytes(FILE *f, const char *label, const uint8_t *b, int n)
{
    fprintf(f, "%s", label);
    for (int i = 0; i < n; i++) fprintf(f, "%s$%02X", i % 16 ? "," : i ? "\n\t.byte " : "\n\t.byte ", b[i]);
    fprintf(f, "\n");
}

static int add(ctx *c, items *t, const char *name, const char *label)
{
    if (t->n == MAX_ITEMS) return bad(c, "too many assets of one kind, at %s%s", name, "");
    snprintf(t->it[t->n].name, sizeof t->it[0].name, "%s", name);
    snprintf(t->it[t->n].label, sizeof t->it[0].label, "%s", label);
    return t->n++;
}

static void ident(char *dst, const char *src, size_t n, int upper)
{
    size_t k = 0;
    for (; *src && k + 1 < n; src++) {
        int ch = (unsigned char)*src;
        if (!strcmp(src, ".json")) break;
        dst[k++] = (char)(isalnum(ch) ? (upper ? toupper(ch) : tolower(ch)) : '_');
    }
    dst[k] = 0;
}

static uint8_t bits8(const char *row, int from)
{
    uint8_t v = 0;
    int len = (int)strlen(row);
    for (int i = 0; i < 8; i++) v = (uint8_t)(v << 1 | (from + i < len && row[from + i] != '.' && row[from + i] != ' ' && row[from + i] != '0'));
    return v;
}

/* ---- drawings: every frame of a sprite is a drawing, bottom row first ---- */
static int sprite(ctx *c, const jval *a, const char *id, const char *ID)
{
    const jval *frames = json_get(a, "frames"), *colors = json_get(a, "colors");
    int solid = json_int(a, "color", 0x0E), first = c->spr.n, h;
    if (!frames || frames->type != J_ARR || !frames->n || frames->kids[0].type != J_ARR)
        return bad(c, "sprite %s: \"frames\" must be a list of row lists%s", id, "");
    h = frames->kids[0].n;
    if (h < 1 || h > 64) return bad(c, "sprite %s: 1 to 64 rows%s", id, "");
    for (int f = 0; f < frames->n; f++) {
        char label[72], gfx[80];
        uint8_t g[64], k[64];
        const jval *fr = &frames->kids[f], *col = colors;
        if (fr->n != h) return bad(c, "sprite %s: every frame needs the same number of rows%s", id, "");
        if (colors && colors->type == J_ARR && colors->n && colors->kids[0].type == J_ARR)
            col = &colors->kids[f < colors->n ? f : 0];
        for (int r = 0; r < h; r++) {
            g[h - 1 - r] = bits8(fr->kids[r].str ? fr->kids[r].str : "", 0);
            k[h - 1 - r] = (uint8_t)((col && col->type == J_ARR && r < col->n ? json_as_int(&col->kids[r], solid) : solid) & 0xFE);
        }
        snprintf(label, sizeof label, "%.60s_%d", id, f);
        snprintf(gfx, sizeof gfx, "cl_g_%s", label);
        bytes(c->d, gfx, g, h);
        if (c->lanes && h < CLASSIC_LANE_ROWS) fprintf(c->d, "\tds %d,0\n", CLASSIC_LANE_ROWS - h);
        /* one table of colors for all the frames, unless they differ */
        if (f == 0 || (colors && colors->type == J_ARR && colors->n > f && colors->kids[0].type == J_ARR)) {
            snprintf(gfx, sizeof gfx, "cl_c_%s", label);
            bytes(c->d, gfx, k, h);
        } else fprintf(c->d, "cl_c_%s = cl_c_%s_0\n", label, id);
        int n = add(c, &c->spr, id, label);
        if (n < 0) return -1;
        c->spr_h[n] = h;
    }
    fprintf(c->h, "#define SPR_%s %d\n#define SPR_%s_HEIGHT %d\n#define SPR_%s_FRAMES %d\n", ID, first, ID, h, ID, frames->n);
    return 0;
}

/* ---- playfields: 16 columns, mirrored; any number of rows fills the screen */
static uint8_t mirror8(uint8_t b)
{
    uint8_t m = 0;
    for (int i = 0; i < 8; i++) if (b & (1 << i)) m |= (uint8_t)(0x80 >> i);
    return m;
}

static int playfield(ctx *c, const jval *a, const char *id, const char *ID)
{
    const jval *rows = json_get(a, "rows"), *colors = json_get(a, "row_colors");
    int solid = json_int(a, "color", 0x1C), width = json_int(a, "width", 16), n;
    int parts = c->wide ? 4 : 2;
    uint8_t p[CLASSIC_PF_ROWS * 4], k[CLASSIC_PF_ROWS];
    char label[80];
    /* what the 16 pixels of each side do: go on with the first column, a wall
     * or nothing */
    const char *margin = json_str(a, "margin", "extend");
    if (strcmp(margin, "extend") && strcmp(margin, "wall") && strcmp(margin, "empty"))
        return bad(c, "playfield %s: \"margin\" is extend, wall or empty, not %s", id, margin);
    if (!rows || rows->type != J_ARR || !rows->n) return bad(c, "playfield %s: missing \"rows\"%s", id, "");
    if (width != 16 && width != 32)
        return bad(c, "playfield %s: \"width\" is 16, and the right half is the mirror, or 32%s", id, "");
    for (int r = 0; r < CLASSIC_PF_ROWS; r++) {
        int src = r * rows->n / CLASSIC_PF_ROWS, to = CLASSIC_PF_ROWS - 1 - r;
        const char *s = rows->kids[src].str ? rows->kids[src].str : "";
        p[to] = bits8(s, 0);                            /* left PF1, left PF2, right PF1, right PF2 */
        p[CLASSIC_PF_ROWS + to] = mirror8(bits8(s, 8));
        p[CLASSIC_PF_ROWS * 2 + to] = width == 32 ? mirror8(bits8(s, 24)) : p[to];
        p[CLASSIC_PF_ROWS * 3 + to] = width == 32 ? bits8(s, 16) : p[CLASSIC_PF_ROWS + to];
        k[to] = (uint8_t)((colors && colors->type == J_ARR && src < colors->n ? json_as_int(&colors->kids[src], solid) : solid) & 0xFE);
        int wall = margin[0] == 'w' || (margin[0] == 'e' && margin[1] == 'x' && (p[to] & 0x80));
        k[to] |= !wall;                                 /* bit 0 of the color: no margin */
    }
    /* the wide kernel cannot spend the cycle of a page crossing */
    if (c->wide) fprintf(c->d, "\tIF (. & $FF) = 0 || (. & $FF) > $90\n\tALIGN 256\n\t.byte 0\n\tENDIF\n");
    snprintf(label, sizeof label, "cl_pf_%s", id);
    bytes(c->d, label, p, CLASSIC_PF_ROWS * parts);
    snprintf(label, sizeof label, "cl_pc_%s", id);
    bytes(c->d, label, k, CLASSIC_PF_ROWS);
    if ((n = add(c, &c->pf, id, id)) < 0) return -1;
    if (n > 127) return bad(c, "more than 128 playfields%s%s", "", "");
    fprintf(c->h, "#define PF_%s %d\n", ID, n);
    return 0;
}

static int effect(ctx *c, const jval *a, const char *id, const char *ID)
{
    const jval *fr = json_get(a, "frames");
    if (!fr || fr->type != J_ARR) return bad(c, "sfx %s: missing \"frames\"%s", id, "");
    fprintf(c->d, "cl_fx_%s\n", id);
    for (int i = 0; i < fr->n; i++) {
        const jval *t = &fr->kids[i];
        if (t->type != J_ARR || t->n < 3) return bad(c, "sfx %s: every frame is [AUDC, AUDF, AUDV]%s", id, "");
        fprintf(c->d, "\t.byte %d,%d,%d\n", json_as_int(&t->kids[0], 0) & 15, json_as_int(&t->kids[1], 0) & 31, json_as_int(&t->kids[2], 0) & 15);
    }
    fprintf(c->d, "\t.byte $FF\n");
    int n = add(c, &c->sfx, id, id);
    if (n < 0) return -1;
    fprintf(c->h, "#define SFX_%s %d\n", ID, n);
    return 0;
}

/* ---- songs: frames and note, packed as waveform and AUDF ------------------ */
static int events(ctx *c, const jval *list, int tr, const char *id)
{
    if (!list || list->type != J_ARR) return 0;
    for (int i = 0; i < list->n; i++) {
        const jval *ev = &list->kids[i];
        if (ev->type != J_ARR || ev->n < 2) return bad(c, "song %s: every event is [note, frames]%s", id, "");
        int note = ev->kids[0].type == J_STR ? note_from_name(ev->kids[0].str) : json_as_int(&ev->kids[0], 0);
        if (note < 0) return bad(c, "song %s: bad note \"%s\"", id, ev->kids[0].str ? ev->kids[0].str : "?");
        if (note && tr) note += tr;
        if (note < 0 || note > 127) return bad(c, "song %s: transposed note out of range%s", id, "");
        int wave = c->notes[note][0], b = note ? (wave == 4 ? 1 : wave == 12 ? 2 : 3) << 5 | c->notes[note][1] : 0;
        for (int dur = json_as_int(&ev->kids[1], 1); dur > 0; dur -= 255)
            fprintf(c->d, "\t.byte %d,$%02X\n", dur > 255 ? 255 : dur, b);
    }
    return 0;
}

static int song(ctx *c, const jval *a, const char *id, const char *ID)
{
    static const char *const parts[] = { "melody", "bass" };
    const jval *pats = json_get(a, "patterns"), *order = json_get(a, "order");
    for (int v = 0; v < 2; v++) {
        fprintf(c->d, "cl_sg_%s_%d\n", id, v);
        if (pats && order && order->type == J_ARR) {
            for (int i = 0; i < order->n; i++) {
                const char *o = order->kids[i].str ? order->kids[i].str : "";
                char nm[32];
                size_t k = strcspn(o, "+-");
                snprintf(nm, sizeof nm, "%.*s", (int)(k < 31 ? k : 31), o);
                const jval *pt = json_get(pats, nm);
                if (!pt) return bad(c, "song %s: order names unknown pattern \"%s\"", id, nm);
                if (events(c, json_get(pt, parts[v]), o[k] ? atoi(o + k) : 0, id)) return -1;
            }
        } else if (events(c, json_get(a, parts[v]), 0, id)) return -1;
        /* an empty part is one long rest: a part of length 0 would never end */
        const jval *own = json_get(a, parts[v]);
        if (!pats && (!own || own->type != J_ARR || !own->n)) fprintf(c->d, "\t.byte 255,0\n");
        fprintf(c->d, "\t.byte 0\n");
    }
    int n = add(c, &c->song, id, id);
    if (n < 0) return -1;
    c->song_loop[n] = json_int(a, "loop", 1) != 0;
    c->song_vol[n] = json_int(a, "volume", 8) & 15;
    fprintf(c->h, "#define SONG_%s %d\n", ID, n);
    return 0;
}

static int phrase(ctx *c, const jval *a, const char *id, const char *ID)
{
    uint8_t codes[512];
    char label[80];
    const jval *cl = json_get(a, "codes");
    int n = 0;
    if (cl && cl->type == J_ARR && cl->n) {
        for (int i = 0; i < cl->n && n < 511; i++) {
            const jval *v = &cl->kids[i];
            int code = v->type == J_STR && !isdigit((unsigned char)v->str[0]) ? speech_code(v->str) : json_as_int(v, -1);
            if (code < 0 || code > 255) return bad(c, "phrase %s: unknown code %s", id, v->str ? v->str : "?");
            codes[n++] = (uint8_t)code;
        }
    } else n = speech_from_text(json_str(a, "text", ""), codes, 510);
    codes[n++] = 0xFF;
    snprintf(label, sizeof label, "cl_ph_%s", id);
    bytes(c->d, label, codes, n);
    int k = add(c, &c->phrase, id, id);
    if (k < 0) return -1;
    fprintf(c->h, "#define PHRASE_%s %d\n", ID, k);
    return 0;
}

/* ---- texts: six letters in the place of the score ------------------------- */
static const struct { char ch; uint8_t row[7]; } font[] = {
    { '0', { 0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C } }, { '1', { 0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x7E } },
    { '2', { 0x3C, 0x46, 0x06, 0x3C, 0x60, 0x60, 0x7E } }, { '3', { 0x3C, 0x46, 0x06, 0x0C, 0x06, 0x46, 0x3C } },
    { '4', { 0x0C, 0x1C, 0x2C, 0x4C, 0x7E, 0x0C, 0x0C } }, { '5', { 0x7E, 0x60, 0x60, 0x7C, 0x06, 0x46, 0x7C } },
    { '6', { 0x3C, 0x62, 0x60, 0x7C, 0x66, 0x66, 0x3C } }, { '7', { 0x7E, 0x42, 0x06, 0x0C, 0x18, 0x18, 0x18 } },
    { '8', { 0x3C, 0x66, 0x66, 0x3C, 0x66, 0x66, 0x3C } }, { '9', { 0x3C, 0x66, 0x66, 0x3E, 0x06, 0x46, 0x3C } },
    { ' ', { 0, 0, 0, 0, 0, 0, 0 } },
    { 'A', { 0x18, 0x3C, 0x66, 0x66, 0x7E, 0x66, 0x66 } }, { 'B', { 0x7C, 0x66, 0x66, 0x7C, 0x66, 0x66, 0x7C } },
    { 'C', { 0x3C, 0x66, 0x60, 0x60, 0x60, 0x66, 0x3C } }, { 'D', { 0x78, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0x78 } },
    { 'E', { 0x7E, 0x60, 0x60, 0x7C, 0x60, 0x60, 0x7E } }, { 'F', { 0x7E, 0x60, 0x60, 0x7C, 0x60, 0x60, 0x60 } },
    { 'G', { 0x3C, 0x66, 0x60, 0x6E, 0x66, 0x66, 0x3C } }, { 'H', { 0x66, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x66 } },
    { 'I', { 0x3C, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C } }, { 'J', { 0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x6C, 0x38 } },
    { 'K', { 0x66, 0x6C, 0x78, 0x70, 0x78, 0x6C, 0x66 } }, { 'L', { 0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x7E } },
    { 'M', { 0x42, 0x66, 0x7E, 0x7E, 0x66, 0x66, 0x66 } }, { 'N', { 0x66, 0x76, 0x7E, 0x7E, 0x6E, 0x66, 0x66 } },
    { 'O', { 0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C } }, { 'P', { 0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60, 0x60 } },
    { 'Q', { 0x3C, 0x66, 0x66, 0x66, 0x6E, 0x3C, 0x0E } }, { 'R', { 0x7C, 0x66, 0x66, 0x7C, 0x78, 0x6C, 0x66 } },
    { 'S', { 0x3C, 0x66, 0x60, 0x3C, 0x06, 0x66, 0x3C } }, { 'T', { 0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18 } },
    { 'U', { 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C } }, { 'V', { 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x18 } },
    { 'W', { 0x66, 0x66, 0x66, 0x7E, 0x7E, 0x66, 0x42 } }, { 'X', { 0x66, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0x66 } },
    { 'Y', { 0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x18 } }, { 'Z', { 0x7E, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x7E } },
    { '!', { 0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18 } }, { '?', { 0x3C, 0x66, 0x06, 0x0C, 0x18, 0x00, 0x18 } },
    { '-', { 0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00 } }, { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18 } },
    { ':', { 0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x00 } },
};

const unsigned char *classic_letter(char ch)
{
    for (size_t k = 0; k < sizeof font / sizeof font[0]; k++) if (font[k].ch == ch) return font[k].row;
    return NULL;
}

static int text(ctx *c, const jval *a, const char *id, const char *ID)
{
    const char *t = json_str(a, "text", "");
    int len = (int)strlen(t);
    uint8_t out[6];
    char label[80];
    if (len > 6) return bad(c, "text %s: \"%s\" has more than 6 letters", id, t);
    for (int i = 0; i < 6; i++) {
        int from = i - (6 - len) / 2;                    /* centered */
        char ch = from >= 0 && from < len ? (char)toupper((unsigned char)t[from]) : ' ', one[2] = { ch, 0 };
        size_t k = 0;
        while (k < sizeof font / sizeof font[0] && font[k].ch != ch) k++;
        if (k == sizeof font / sizeof font[0]) return bad(c, "text %s: no letter \"%s\": use A-Z 0-9 ! ? - . :", id, one);
        if (!strchr(c->letters, ch)) strcat(c->letters, one);
        out[i] = (uint8_t)(strchr(c->letters, ch) - c->letters);
    }
    snprintf(label, sizeof label, "cl_tx_%s", id);
    bytes(c->d, label, out, 6);
    int n = add(c, &c->text, id, id);
    if (n < 0) return -1;
    fprintf(c->h, "#define TEXT_%s %d\n", ID, n);
    return 0;
}

/* Letters are aligned to 8 bytes: drawing one never crosses a page, which
 * would cost a cycle in the middle of the score. */
static void write_font(ctx *c)
{
    fprintf(c->d, "\tALIGN 8\ncl_font\n");
    for (const char *l = c->letters; *l; l++) {
        size_t k = 0;
        while (font[k].ch != *l) k++;
        fprintf(c->d, "\t.byte $00");
        for (int r = 6; r >= 0; r--) fprintf(c->d, ",$%02X", font[k].row[r]);
        fprintf(c->d, "\t; %c\n", *l == ' ' ? '_' : *l);
    }
}

/* Table of addresses: low bytes, high bytes. off -1: tables read from Y = 1. */
static void table(FILE *f, const char *name, const char *lo, const char *hi, const char *prefix, const items *t, const char *off)
{
    for (int k = 0; k < 2; k++) {
        fprintf(f, "%s%s", name, k ? hi : lo);
        for (int i = 0; i < t->n; i++) fprintf(f, "\n\t.byte %c(%s%s%s)", k ? '>' : '<', prefix, t->it[i].label, off);
        fprintf(f, "\n");
    }
}

/* Does the C code of the project mention this word? What the game does not
 * use stays out of the cartridge. */
static int uses(const char *dir, const char *word)
{
    char path[1100];
    int found = 0;
    size_t wl = strlen(word);
    DIR *d;
    struct dirent *e;
    snprintf(path, sizeof path, "%s/src", dir);
    d = opendir(path);
    while (d && !found && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l < 3 || (strcmp(e->d_name + l - 2, ".c") && strcmp(e->d_name + l - 2, ".h"))) continue;
        snprintf(path, sizeof path, "%s/src/%s", dir, e->d_name);
        char *s = file_read(path, NULL);
        /* comments do not count */
        for (char *q = s; q && *q; q++) {
            if (q[0] == '/' && q[1] == '/') while (*q && *q != '\n') *q++ = ' ';
            else if (q[0] == '/' && q[1] == '*') {
                while (*q && !(q[0] == '*' && q[1] == '/')) *q++ = ' ';
                if (*q) q[0] = q[1] = ' ';
            }
            if (!*q) break;
        }
        for (char *q = s; q && !found && (q = strstr(q, word)); q += wl)
            found = (q == s || !(isalnum((unsigned char)q[-1]) || q[-1] == '_')) &&
                    (word[wl - 1] == '_' || !(isalnum((unsigned char)q[wl]) || q[wl] == '_'));
        free(s);
    }
    if (d) closedir(d);
    return found;
}

int classic_avox(const char *dir, const a26_project *p)
{
    return p->avox && (uses(dir, "avox_say") || uses(dir, "best_save") || uses(dir, "best_load"));
}

/* Is there a playfield of 32 columns? Then the kernel of the wide ones draws. */
static int has_wide(const char *dir, char *names[], int n)
{
    int wide = 0;
    for (int i = 0; i < n && !wide; i++) {
        char path[1100], e[256];
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[i]);
        jval *a = json_load(path, e, sizeof e);
        wide = a && !strcmp(json_str(a, "type", ""), "playfield") && json_int(a, "width", 16) == 32;
        json_free(a);
    }
    return wide;
}

static int cmp_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static int list_files(const char *dir, const char *ext, char *names[], int max)
{
    int n = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d)) && n < max) {
        size_t l = strlen(e->d_name), x = strlen(ext);
        if (e->d_name[0] != '.' && l > x && !strcmp(e->d_name + l - x, ext)) names[n++] = strdup(e->d_name);
    }
    if (d) closedir(d);
    qsort(names, (size_t)n, sizeof *names, cmp_names);
    return n;
}

static FILE *out(const char *dir, const char *name)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/build/%s", dir, name);
    return fopen(path, "w");
}

int classic_assets(const char *dir, const a26_project *p, char *err, size_t errlen)
{
    static ctx c;
    char path[1100], *names[512];
    int kb = project_classic(p), rc = 0, nn;
    int bank = kb / 4 - 1, pal = !strcmp(p->standard, "PAL");

    memset(&c, 0, sizeof c);
    strcpy(c.letters, "0123456789 ");
    c.p = p; c.err = err; c.errlen = errlen;
    if (p->superchip && kb == 4) { snprintf(err, errlen, "the Superchip needs a cartridge of 8k or more (project.toml)"); return -1; }
    tia_tuning(pal, c.notes);
    c.d = out(dir, "classic_data.asm");
    c.h = out(dir, "assets.h");
    if (!c.d || !c.h) { snprintf(err, errlen, "cannot write in build/"); return -1; }
    fprintf(c.h, "/* Generated by a26 - do not edit. %s */\n#ifndef ASSETS_H\n#define ASSETS_H\n#include \"classic.h\"\n\n", A26_COPYRIGHT);
    fprintf(c.d, "; codesize: 500\n; Generated by a26 - do not edit. %s\n", A26_COPYRIGHT);

    snprintf(path, sizeof path, "%s/assets", dir);
    nn = list_files(path, ".json", names, 512);
    int sound = uses(dir, "sfx_play") || uses(dir, "sfx_play_on"), music = uses(dir, "music_play");
    int say = p->avox && uses(dir, "avox_say"), save = p->avox && (uses(dir, "best_save") || uses(dir, "best_load"));
    int pfram = uses(dir, "pf_copy"), texts = uses(dir, "text_show");
    int paddles = uses(dir, "paddle") ? 1 + uses(dir, "paddle(1)") : 0;
    c.lanes = uses(dir, "lane_draw") || uses(dir, "lane_x") || uses(dir, "lane_id");
    c.wide = has_wide(dir, names, nn);
    if (c.lanes && c.wide) rc = bad(&c, "lanes and playfields of 32 columns do not go together: %s%s", "make them 16 columns wide", "");
    if (c.wide && paddles) rc = bad(&c, "paddles and playfields of 32 columns do not go together: %s%s", "make them 16 columns wide", "");
    /* Two rounds: first the sounds, then what the kernel reads with an index.
     * Those reads must not touch the first pages of the bank, where the
     * Superchip is: a page crossing reads the page before, and reading a write
     * address of the Superchip destroys the byte. */
    for (int j = 0; j < nn * 2 && !rc; j++) {
        int i = j % nn, drawings = j >= nn;
        char id[64], ID[64];
        if (j == nn && p->superchip) fprintf(c.d, "\tIF (. & $FFF) < $160\n\tds $160-(. & $FFF),0\n\tENDIF\n");
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[i]);
        char jerr[256] = "";
        jval *a = json_load(path, jerr, sizeof jerr);
        if (!a) { snprintf(err, errlen, "assets/%s: %s", names[i], jerr); rc = -1; break; }
        const char *type = json_str(a, "type", ""), *name = json_str(a, "name", names[i]);
        if (drawings != (!strcmp(type, "sprite") || !strcmp(type, "playfield"))) {
            int known = strcmp(type, "sfx") && strcmp(type, "song") && strcmp(type, "phrase") && strcmp(type, "text") && strcmp(type, "scene") && strcmp(type, "logo");
            if (drawings || !known || !strcmp(type, "sprite") || !strcmp(type, "playfield")) { json_free(a); continue; }
        }
        ident(id, name, sizeof id, 0);
        ident(ID, name, sizeof ID, 1);
        if (!strcmp(type, "sprite")) rc = sprite(&c, a, id, ID);
        else if (!strcmp(type, "playfield")) rc = playfield(&c, a, id, ID);
        else if (!strcmp(type, "sfx")) rc = sound ? effect(&c, a, id, ID) : 0;
        else if (!strcmp(type, "song")) rc = music ? song(&c, a, id, ID) : 0;
        else if (!strcmp(type, "phrase")) rc = say ? phrase(&c, a, id, ID) : 0;
        else if (!strcmp(type, "text")) rc = texts ? text(&c, a, id, ID) : 0;
        else if (!strcmp(type, "scene") || !strcmp(type, "logo"))
            rc = bad(&c, "assets/%s: a %s needs the ARM of a CDFJ project", names[i], type);
        else rc = bad(&c, "assets/%s: unknown type \"%s\"", names[i], type);
        json_free(a);
    }
    for (int i = 0; i < nn; i++) free(names[i]);

    if (!rc && c.lanes) {
        fprintf(c.d, "cl_g_nothing_0\n\tds 10,0\ncl_c_nothing_0 = cl_g_nothing_0\n");
        add(&c, &c.spr, "nothing", "nothing_0");
        c.nothing = c.spr.n - 1;
        c.spr_h[c.spr.n - 1] = CLASSIC_LANE_ROWS;
        /* x of a player to the turns of the loop that places it, 5 cycles or 15
         * pixels each, and to the rest, -7 to 8 pixels, for HMP1 */
        fprintf(c.d, "\tIF (. & $FF) > $60\n\tALIGN 256\n\tENDIF\ncl_postab");
        for (int x = 0; x < 160; x++) {
            int turns = x < CLASSIC_LANE_X1 ? 1 : 2 + (x - CLASSIC_LANE_X1) / 15;
            if (turns > 11) turns = 11;
            int at = turns == 1 ? 3 : CLASSIC_LANE_X1 + 7 + 15 * (turns - 2);
            fprintf(c.d, "%s$%02X", x % 16 ? "," : "\n\t.byte ", (at - x < -8 ? 8 : (at - x) & 15) << 4 | turns);
        }
        fprintf(c.d, "\n");
    }
    /* the kernel always draws something */
    if (!rc && !c.spr.n) { fprintf(c.d, "cl_g_none\n\t.byte 0\ncl_c_none\n\t.byte 0\n"); add(&c, &c.spr, "none", "none"); c.spr_h[0] = 1; }
    if (!rc && !c.pf.n) { fprintf(c.d, "cl_pf_none\n\tds 88,0\ncl_pc_none\n\tds 22,1\n"); add(&c, &c.pf, "none", "none"); }
    if (!rc && sound && !c.sfx.n) { snprintf(err, errlen, "the game calls sfx_play() and there are no sounds: add one (a26 library add sfx coin)"); rc = -1; }
    if (!rc && music && !c.song.n) { snprintf(err, errlen, "the game calls music_play() and there are no songs: add one (a26 library add song happy)"); rc = -1; }
    if (!rc && texts && !c.text.n) { snprintf(err, errlen, "the game calls text_show() and there are no texts: add one, assets/ready.json: { \"type\": \"text\", \"name\": \"ready\", \"text\": \"READY\" }"); rc = -1; }
    if (!rc && pfram && !p->superchip) { snprintf(err, errlen, "pf_copy() keeps the playfield in the Superchip: turn it on (superchip = true in project.toml) with 8k or more"); rc = -1; }
    if (!rc) {
        if (texts) { table(c.d, "cl_txt_", "l", "h", "cl_tx_", &c.text, ""); fprintf(c.d, "CL_TEXT = 1\n"); }
        write_font(&c);
        fprintf(c.d, "cl_spr_h");
        for (int i = 0; i < c.spr.n; i++) fprintf(c.d, "%s%d", i ? "," : "\n\t.byte ", c.spr_h[i]);
        fprintf(c.d, "\n");
        table(c.d, "cl_spr_", "gl", "gh", "cl_g_", &c.spr, "");
        table(c.d, "cl_spr_", "cl", "ch", "cl_c_", &c.spr, "");
        table(c.d, "cl_pf_", "l", "h", "cl_pf_", &c.pf, "-1");
        table(c.d, "cl_pf_", "cl", "ch", "cl_pc_", &c.pf, "-1");
        table(c.d, "cl_sfx_", "l", "h", "cl_fx_", &c.sfx, "");
        if (music) {
            for (int k = 0; k < 2; k++) {
                fprintf(c.d, "cl_song_%c", k ? 'h' : 'l');
                for (int i = 0; i < c.song.n; i++)
                    fprintf(c.d, "\n\t.byte %ccl_sg_%s_0,%ccl_sg_%s_1", k ? '>' : '<', c.song.it[i].label, k ? '>' : '<', c.song.it[i].label);
                fprintf(c.d, "\n");
            }
            fprintf(c.d, "cl_song_loop\n\t.byte ");
            for (int i = 0; i < c.song.n; i++) fprintf(c.d, "%s%d", i ? "," : "", c.song_loop[i]);
            fprintf(c.d, "\ncl_song_vol\n\t.byte ");
            for (int i = 0; i < c.song.n; i++) fprintf(c.d, "%s%d", i ? "," : "", c.song_vol[i]);
            fprintf(c.d, "\n");
        }
        if (say) table(c.d, "cl_phr_", "l", "h", "cl_ph_", &c.phrase, "");
        /* Timers of the frame. Each wait ends well inside of a line, so a few
         * cycles more or less in the game never change the number of lines. */
        fprintf(c.d, "CL_VBLANK_TIM = %d\nCL_OVERSCAN_TIM = %d\nCL_TOP_TIM = 24\nCL_SCORE_X = 56\n", pal ? 67 : 38, pal ? 64 : 33);
        if (c.lanes) fprintf(c.d, "CL_LANES = 1\n");
        if (c.wide) fprintf(c.d, "CL_WIDE = 1\n");
        if (paddles) fprintf(c.d, "CL_PADDLES = %d\n", paddles);
        if (music) fprintf(c.d, "CL_MUSIC = 1\n");
        if (pfram) fprintf(c.d, "CL_PF_RAM = 1\n");
        if (say) fprintf(c.d, "CL_AVOX = 1\n");
        if (save) fprintf(c.d, "CL_SAVE = 1\nCL_SAVE_BASE = $%04X\n", p->save_base & 0x7FFF);
        fprintf(c.h, "\n#endif\n");
    }
    fclose(c.d);
    fclose(c.h);
    if (rc) return rc;

    FILE *f = out(dir, "classic_config.h");
    if (!f) { snprintf(err, errlen, "cannot write in build/"); return -1; }
    fprintf(f, "/* Generated by a26 from project.toml - do not edit. %s */\n", A26_COPYRIGHT);
    if (bank) fprintf(f, "#define CL_BANK bank%d\n", bank); else fprintf(f, "#define CL_BANK\n");
    fprintf(f, "#define CART_KB %d\n#define CART_%dK 1\n", kb, kb);
    if (p->superchip) fprintf(f, "#define CL_SUPERCHIP 1\n");
    fprintf(f, "#define %s 1\n", pal ? "TV_PAL" : "TV_NTSC");
    if (c.lanes) fprintf(f, "#define CL_LANES 1\n#define SPR_NOTHING %d\n", c.nothing);
    if (c.wide) fprintf(f, "#define CL_WIDE 1\n");
    if (paddles) fprintf(f, "#define CL_PADDLES %d\n", paddles);
    if (sound) fprintf(f, "#define CL_SFX 1\n");
    if (music) fprintf(f, "#define CL_MUSIC 1\n");
    if (pfram) fprintf(f, "#define CL_PF_RAM 1\n");
    if (texts) fprintf(f, "#define CL_TEXT 1\n");
    if (say) fprintf(f, "#define CL_AVOX 1\n");
    if (save) fprintf(f, "#define CL_SAVE 1\n");
    fclose(f);

    /* the program: the SDK, the game, and the loop that runs both */
    if (!(f = out(dir, "main.c"))) { snprintf(err, errlen, "cannot write in build/"); return -1; }
    fprintf(f, "/* Generated by a26 - do not edit. %s */\n#include \"assets.h\"\n", A26_COPYRIGHT);
    if (bank) fprintf(f, "bank%d {\n", bank);
    fprintf(f, "#include \"classic_data.asm\"\n#include \"classic_kernel.asm\"\n%s", bank ? "}\n" : "");
    snprintf(path, sizeof path, "%s/src", dir);
    nn = list_files(path, ".c", names, 512);
    for (int i = 0; i < nn; i++) { fprintf(f, "#include \"%s\"\n", names[i]); free(names[i]); }
    if (!uses(dir, "on_init")) fprintf(f, "void on_init() { }\n");
    if (!uses(dir, "on_vblank")) fprintf(f, "void on_vblank() { }\n");
    fprintf(f, "\nvoid main()\n{\n    *CTRLPF = 1;\n    lives = 255;\n    score_color = 0x0E;\n"
               "    player_hide(0); player_hide(1); missile_hide(0); missile_hide(1); ball_hide();\n%s%s"
               "    on_init();\n    while (1) {\n        cl_sync_();\n        on_vblank();\n        cl_draw_();\n%s    }\n}\n",
            c.lanes ? "    for (X = 0; X != LANES; X++) lane_hide(X);\n" : "",
            (music && texts) ? "    song_id = 255;\n    text_id = 255;\n" : music ? "    song_id = 255;\n" : texts ? "    text_id = 255;\n" : "", uses(dir, "on_overscan") ? "        on_overscan();\n" : "");
    fclose(f);
    return 0;
}

int classic_compile(const a26_project *p, char *err, size_t errlen)
{
    char bin[128];
    size_t n = 0;
    int kb = project_classic(p);
    snprintf(bin, sizeof bin, "build/%s.bin", p->name);
    remove(bin);
    int r = run_cmd("${CC2600:-cc2600} -g -v -I'%s' -I'%s' -Ikernel -I'%s/classic' -Isrc -Ibuild -o '%s' build/main.c > build/make.log 2>&1",
                    cc2600_headers(), "build", sdk_root(), bin);
    char *rom = r ? NULL : file_read(bin, &n);
    free(rom);
    if (r || !n) { snprintf(err, errlen, "build failed"); remove(bin); return -1; }
    if (n != (size_t)kb * 1024) {
        remove(bin);
        snprintf(err, errlen, "the game uses a bank that a %dk cartridge does not have (it needs %zuk): use bank1 to bank%d, "
                 "or choose a bigger cartridge in Project settings", kb, n / 1024, kb / 4 - 1);
        return -1;
    }
    return 0;
}

void classic_explain(const a26_project *p, const char *log)
{
    int kb = project_classic(p);
    if (strstr(log, "'-g'") || strstr(log, "'--assemble'"))
        fprintf(stderr, "hint: this cc2600 is older than 0.5: a26 doctor --install\n");
    const char *op = strstr(log, "Expected operator, found ");
    if (op) {                       /* the compiler stops without saying where */
        char what[16] = "", path[600], *names[128];
        sscanf(op, "Expected operator, found %15s", what);
        int n = list_files("src", ".c", names, 128);
        for (int i = 0; i < n; i++) {
            snprintf(path, sizeof path, "src/%s", names[i]);
            char *t = file_read(path, NULL);
            int line = 1;
            for (char *l = t; l && *l; line++) {
                size_t k = strcspn(l, "\n");
                char *at = memmem(l, k, what, strlen(what));
                if (at) fprintf(stderr, "%s:%d: error: %s does not exist here: write it in full, a = a %.*s 2\n", path, line, what, (int)strlen(what) - 1, what);
                l += k + (l[k] != 0);
            }
            free(t);
            free(names[i]);
        }
    }
    const char *un = strstr(log, "undefined label \"");
    if (un) {
        char what[64] = "";
        sscanf(un, "undefined label \"%63[^\"]", what);
        fprintf(stderr, "hint: %s is only used in a function that nobody calls: call it, or delete it\n", what);
    }
    if (strstr(log, "Unknown identifier"))
        fprintf(stderr, "hint: a name has to appear before it is used: functions above the ones that call them, or\n"
                        "      declared at the top (void f();). SPR_, PF_, SFX_, SONG_, TEXT_ and PHRASE_ names come\n"
                        "      from the files of assets/. printf, malloc and the like do not exist here.\n");
    if (strstr(log, "zeropage Atari 2600 RAM") || strstr(log, "Zeropage Atari 2600 RAM"))
        fprintf(stderr, "hint: the 128 bytes of RAM are full. Use unsigned char, share variables between states%s\n",
                kb == 4 ? ",\n      or choose 8k with Superchip in Project settings: 128 bytes more."
                : p->superchip ? ",\n      and put `superchip` before the ones that are not used all the time."
                : ",\n      or turn on the Superchip in Project settings: 128 bytes more.");
    if (strstr(log, "Superchip RAM is limited"))
        fprintf(stderr, "hint: the 128 bytes of the Superchip are full too: pf_copy() takes 45 of them.\n");
    if (strstr(log, "out of space")) {
        if (kb == 4) fprintf(stderr, "hint: the game does not fit in 4k. Choose 8k in Project settings.\n");
        else fprintf(stderr, "hint: a bank is full. Put functions and tables in another one: `bank1 void f() { }`%s.\n",
                     kb < 32 ? ",\n      or choose a bigger cartridge in Project settings" : "");
    }
}

/* ---- measuring ----------------------------------------------------------- */
static int symbol(const char *file, const char *name, unsigned *addr)
{
    char line[256], n[128];
    int found = -1;
    FILE *f = fopen(file, "r");
    while (f && found && fgets(line, sizeof line, f))
        if (sscanf(line, "%127s %x", n, addr) == 2 && !strcmp(n, name)) found = 0;
    if (f) fclose(f);
    return found;
}

int classic_measure(const a26_project *p, int frames, void (*input)(int frame), classic_report *r)
{
    char sym[160];
    unsigned vb = 0, os = 0, ivb = 0, ios = 0;
    int kb = project_classic(p), top = kb / 4 - 1;
    memset(r, 0, sizeof *r);
    r->lines_min = 999;
    r->lines_want = strcmp(p->standard, "PAL") ? 262 : 312;
    r->banks = kb / 4;
    snprintf(sym, sizeof sym, "build/%s.sym", p->name);
    int os_game = !symbol(sym, "on_overscan", &os);
    if (symbol(sym, "on_vblank", &vb) || symbol(sym, "cl_idle_vb", &ivb) || symbol(sym, "cl_idle_os", &ios)) return -1;
    vb &= 0x1FFF; os &= 0x1FFF; ivb &= 0x1FFF; ios &= 0x1FFF;

    uint64_t t_vb = 0, t_os = 0, w_vb = 0, w_os = 0;
    int in_vb = 0, in_os = 0, lowest = 0xFF, used, spare, min_vb = 1 << 30, min_os = 1 << 30;
    for (int f = 0; f < frames; f++) {
        input(f);
        for (int guard = 0; guard < 200000; guard++) {
            a26emu_cpu s;
            int end = a26emu_step();
            a26emu_cpu_state(&s);
            unsigned pc = s.pc & 0x1FFF;
            if (f > 2 && s.s < lowest && s.s > 0x7F) lowest = s.s;
            if (pc == vb && s.bank == 0) t_vb = s.cycles;
            if (os_game && pc == os && s.bank == 0) t_os = s.cycles;
            if (s.bank == top && pc == ivb && !in_vb) { w_vb = s.cycles; in_vb = 1; }
            else if (in_vb && !(s.bank == top && pc >= ivb && pc < ivb + 7)) {
                in_vb = 0;
                used = (int)(w_vb - t_vb); spare = (int)(s.cycles - w_vb);
                if (f > 2 && spare < min_vb) { min_vb = spare; r->vb_used = used; r->vb_total = used + spare; }
            }
            if (s.bank == top && pc == ios && !in_os) { w_os = s.cycles; in_os = 1; }
            else if (in_os && !(s.bank == top && pc >= ios && pc < ios + 7)) {
                in_os = 0;
                used = os_game ? (int)(w_os - t_os) : 0; spare = (int)(s.cycles - w_os);
                if (f > 2 && spare < min_os) { min_os = spare; r->os_used = used; r->os_total = used + spare; }
            }
            if (end) break;
        }
        int l = a26emu_lines();
        if (f < 3) continue;
        if (l < r->lines_min) r->lines_min = l;
        if (l > r->lines_max) r->lines_max = l;
        if (l != r->lines_want) r->bad++;
    }
    r->stack = 0xFF - lowest;
    r->sc_faults = a26emu_superchip_faults();

    char *log = file_read("build/make.log", NULL);
    for (char *l = log ? strtok(log, "\n") : NULL; l; l = strtok(NULL, "\n")) {
        int n, b;
        if (sscanf(l, "Atari 2600 zeropage RAM usage: %d", &n) == 1) r->ram = n;
        if (sscanf(l, "Superchip RAM usage: %d", &n) == 1) r->sc_ram = n;
        if (sscanf(l, " %d bytes free in bank %d", &n, &b) == 2 && b >= 0 && b < 8) r->free_rom[b] = n;
    }
    free(log);
    return 0;
}

int classic_check(const a26_project *p, int frames, void (*input)(int frame))
{
    classic_report r;
    int kb = project_classic(p), trouble = 0, shown = 0;
    if (classic_measure(p, frames, input, &r)) { fprintf(stderr, "a26: no symbols in build/%s.sym\n", p->name); return 1; }
    printf("VCS Studio check: %s (%s, %dK%s, %d frames)\n", p->name, p->standard, kb,
           a26emu_superchip() ? " with Superchip" : "", frames);
    printf("  scanlines      %d..%d (want %d)%s\n", r.lines_min, r.lines_max, r.lines_want,
           r.bad ? "  <-- frames with wrong length" : "  ok");
    trouble |= r.bad > 0;
    printf("  on_vblank      %d of %d cycles, %d%%%s\n", r.vb_used, r.vb_total, r.vb_total ? r.vb_used * 100 / r.vb_total : 0,
           r.vb_total - r.vb_used < 20 ? "  <-- too long: move work to on_overscan() or to every other frame" : "");
    if (r.os_used)
        printf("  on_overscan    %d of %d cycles, %d%%%s\n", r.os_used, r.os_total, r.os_total ? r.os_used * 100 / r.os_total : 0,
               r.os_total - r.os_used < 20 ? "  <-- too long" : "");
    else printf("  on_overscan    not used, %d cycles free\n", r.os_total);
    int left = 128 - r.ram - r.stack;
    printf("  RAM            %d of 128 bytes in variables, %d in the stack, %d free%s\n", r.ram, r.stack, left < 0 ? 0 : left,
           left < 0 ? "  <-- the stack overwrites variables" : left < 4 ? "  <-- almost full" : "");
    trouble |= left < 0;
    if (p->superchip)
        printf("  Superchip      %d of 128 bytes%s\n", r.sc_ram,
               r.sc_ram ? "" : ": nothing uses it, so the cartridge does without it. Write\n"
                               "                 `superchip` before a variable, or draw with pf_copy()");
    for (int b = 0; b < r.banks; b++) {
        if (r.banks > 4 && b && b < r.banks - 1 && r.free_rom[b] > 3700) continue;      /* empty banks, together */
        printf("  ROM bank %d     %d bytes free%s\n", b, r.free_rom[b], r.banks == 1 ? "" : b == 0 ? "  (the game)" : b == r.banks - 1 ? "  (kernel, drawings, sounds)" : "");
        shown++;
    }
    if (shown < r.banks) printf("  ROM            %d more banks are empty: bank1 to bank%d before a function or a table\n", r.banks - shown, r.banks - 2);
    if (r.sc_faults) {
        printf("  Superchip      %d reads of a write address  <-- the console would destroy those bytes:\n"
               "                 an index past the end of a superchip table?\n", r.sc_faults);
        trouble = 1;
    }
    return trouble;
}
