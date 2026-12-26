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
    int set;                    /* the bank with drawings being written, 0 is the last one */
    const uint8_t *pf_set;      /* the set of each playfield; NULL: there is only one */
    FILE *d;                    /* build/classic_data.asm, or classic_art_N.asm */
    FILE *h;                    /* build/assets.h */
    items spr, pf, sfx, song, phrase, text;
    char letters[64];           /* the ones the texts use, after the digits and a blank */
    int spr_h[MAX_ITEMS], song_loop[MAX_ITEMS], song_vol[MAX_ITEMS];
    int pf_n;                   /* playfields of the project, in the order of the files */
    char pf_name[128][64];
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

/* "playfields": the only ones that a sprite appears with. When there are
 * several banks with drawings, it goes just to the banks of those. */
static int sprite_here(ctx *c, const jval *a)
{
    const jval *l = json_get(a, "playfields");
    if (!c->pf_set || !l || l->type != J_ARR || !l->n) return 1;
    for (int i = 0; i < l->n; i++)
        for (int k = 0; k < c->pf_n; k++) {
            char want[64];
            ident(want, l->kids[i].str ? l->kids[i].str : "", sizeof want, 0);
            if (!strcmp(want, c->pf_name[k]) && c->pf_set[k] == c->set) return 1;
        }
    return 0;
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
    if (!sprite_here(c, a)) {
        for (int f = 0; f < frames->n; f++) {
            if (add(c, &c->spr, id, "void_0") < 0) return -1;
            c->spr_h[c->spr.n - 1] = 1;
        }
        return 0;
    }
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
        int wall = margin[0] == 'w' || (margin[0] == 'e' && margin[1] == 'x' && (p[to] & 0x80) &&
                                           (width != 32 || (strlen(s) > 31 && !strchr(". 0", s[31]))));   /* one margin for both sides */
        k[to] |= !wall;                                 /* bit 0 of the color: no margin */
    }
    if (c->pf_set && c->pf_set[c->pf.n] != c->set) {        /* in another bank */
        if ((n = add(c, &c->pf, id, "")) < 0) return -1;
        fprintf(c->h, "#define PF_%s %d\n", ID, n);
        return 0;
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

/* How many times the C code of the project mentions this word. What the game does not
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
    while (d && (e = readdir(d))) {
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
        for (char *q = s; q && (q = strstr(q, word)); q += wl)
            found += (q == s || !(isalnum((unsigned char)q[-1]) || q[-1] == '_')) &&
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

/* What the game uses: everything else stays out of the cartridge. */
typedef struct { int sound, music, say, save, pfram, texts, paddles, sets; } features;

/* One bank of drawings: the last one (set 0) also has the sounds. */
static int write_set(ctx *c, const char *dir, char *names[], int nn, const features *u)
{
    char path[1100], jerr[256];
    int rc = 0, last = c->set == 0;
    items *t[] = { &c->spr, &c->pf, &c->sfx, &c->song, &c->phrase, &c->text };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) t[i]->n = 0;
    strcpy(c->letters, "0123456789 ");
    /* Two rounds: first the sounds, then what the kernel reads with an index.
     * Those reads must not touch the first pages of the bank, where the
     * Superchip is: a page crossing reads the page before, and reading a write
     * address of the Superchip destroys the byte. */
    for (int j = 0; j < nn * 2 && !rc; j++) {
        int i = j % nn, drawings = j >= nn;
        char id[64], ID[64];
        if (j == nn && c->p->superchip) fprintf(c->d, "\tIF (. & $FFF) < $160\n\tds $160-(. & $FFF),0\n\tENDIF\n");
        if (j == nn && c->pf_set) fprintf(c->d, "cl_g_void_0\n\t.byte 0,0\ncl_c_void_0\n\t.byte 0,0\n");
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[i]);
        jerr[0] = 0;
        jval *a = json_load(path, jerr, sizeof jerr);
        if (!a) { snprintf(c->err, c->errlen, "assets/%s: %s", names[i], jerr); return -1; }
        const char *type = json_str(a, "type", ""), *name = json_str(a, "name", names[i]);
        int drawing = !strcmp(type, "sprite") || !strcmp(type, "playfield");
        if (drawing != drawings) { json_free(a); continue; }
        ident(id, name, sizeof id, 0);
        ident(ID, name, sizeof ID, 1);
        if (!strcmp(type, "sprite")) rc = sprite(c, a, id, ID);
        else if (!strcmp(type, "playfield")) rc = playfield(c, a, id, ID);
        else if (!strcmp(type, "text")) rc = u->texts ? text(c, a, id, ID) : 0;
        else if (!strcmp(type, "sfx")) rc = u->sound && last ? effect(c, a, id, ID) : 0;
        else if (!strcmp(type, "song")) rc = u->music && last ? song(c, a, id, ID) : 0;
        else if (!strcmp(type, "phrase")) rc = u->say && last ? phrase(c, a, id, ID) : 0;
        else if (!strcmp(type, "scene") || !strcmp(type, "logo"))
            rc = bad(c, "assets/%s: a %s needs the ARM of a CDFJ project", names[i], type);
        else rc = bad(c, "assets/%s: unknown type \"%s\"", names[i], type);
        json_free(a);
    }
    if (rc) return rc;
    if (last && u->sound && !c->sfx.n) return bad(c, "the game calls sfx_play() and there are no sounds: add one (a26 library add sfx coin)%s%s", "", "");
    if (last && u->music && !c->song.n) return bad(c, "the game calls music_play() and there are no songs: add one (a26 library add song happy)%s%s", "", "");
    if (u->texts && !c->text.n) return bad(c, "the game calls text_show() and there are no texts: add one, assets/ready.json: { \"type\": \"text\", \"name\": \"ready\", \"text\": \"READY\" }%s%s", "", "");

    if (c->lanes) {
        fprintf(c->d, "cl_g_nothing_0\n\tds 10,0\ncl_c_nothing_0 = cl_g_nothing_0\n");
        if (add(c, &c->spr, "nothing", "nothing_0") < 0) return -1;
        c->nothing = c->spr.n - 1;
        c->spr_h[c->nothing] = CLASSIC_LANE_ROWS;
        /* x of a player to the turns of the loop that places it, 5 cycles or 15
         * pixels each, and to the rest, -7 to 8 pixels, for HMP1 */
        fprintf(c->d, "\tIF (. & $FF) > $60\n\tALIGN 256\n\tENDIF\ncl_postab");
        for (int x = 0; x < 160; x++) {
            int turns = x < CLASSIC_LANE_X1 ? 1 : 2 + (x - CLASSIC_LANE_X1) / 15;
            if (turns > 11) turns = 11;
            int at = turns == 1 ? 3 : CLASSIC_LANE_X1 + 7 + 15 * (turns - 2);
            fprintf(c->d, "%s$%02X", x % 16 ? "," : "\n\t.byte ", (at - x < -8 ? 8 : (at - x) & 15) << 4 | turns);
        }
        fprintf(c->d, "\n");
    }
    /* the kernel always draws something */
    if (!c->spr.n) { fprintf(c->d, "cl_g_none\n\t.byte 0\ncl_c_none\n\t.byte 0\n"); add(c, &c->spr, "none", "none"); c->spr_h[0] = 1; }
    if (!c->pf.n) { fprintf(c->d, "cl_pf_none\n\tds 88,0\ncl_pc_none\n\tds 22,1\n"); add(c, &c->pf, "none", "none"); }
    /* a playfield of another bank: never drawn from here, but it needs an address */
    const char *any = "";
    for (int i = c->pf.n - 1; i >= 0; i--) if (c->pf.it[i].label[0]) any = c->pf.it[i].label;
    if (!any[0]) { any = "none"; fprintf(c->d, "cl_pf_none\n\tds 88,0\ncl_pc_none\n\tds 22,1\n"); }
    for (int i = 0; i < c->pf.n; i++) if (!c->pf.it[i].label[0]) snprintf(c->pf.it[i].label, sizeof c->pf.it[i].label, "%s", any);

    if (u->texts) table(c->d, "cl_txt_", "l", "h", "cl_tx_", &c->text, "");
    write_font(c);
    fprintf(c->d, "cl_spr_h");
    for (int i = 0; i < c->spr.n; i++) fprintf(c->d, "%s%d", i ? "," : "\n\t.byte ", c->spr_h[i]);
    fprintf(c->d, "\n");
    table(c->d, "cl_spr_", "gl", "gh", "cl_g_", &c->spr, "");
    table(c->d, "cl_spr_", "cl", "ch", "cl_c_", &c->spr, "");
    table(c->d, "cl_pf_", "l", "h", "cl_pf_", &c->pf, "-1");
    table(c->d, "cl_pf_", "cl", "ch", "cl_pc_", &c->pf, "-1");
    if (!last) return 0;
    table(c->d, "cl_sfx_", "l", "h", "cl_fx_", &c->sfx, "");
    if (u->music) {
        for (int k = 0; k < 2; k++) {
            fprintf(c->d, "cl_song_%c", k ? 'h' : 'l');
            for (int i = 0; i < c->song.n; i++)
                fprintf(c->d, "\n\t.byte %ccl_sg_%s_0,%ccl_sg_%s_1", k ? '>' : '<', c->song.it[i].label, k ? '>' : '<', c->song.it[i].label);
            fprintf(c->d, "\n");
        }
        fprintf(c->d, "cl_song_loop\n\t.byte ");
        for (int i = 0; i < c->song.n; i++) fprintf(c->d, "%s%d", i ? "," : "", c->song_loop[i]);
        fprintf(c->d, "\ncl_song_vol\n\t.byte ");
        for (int i = 0; i < c->song.n; i++) fprintf(c->d, "%s%d", i ? "," : "", c->song_vol[i]);
        fprintf(c->d, "\n");
    }
    if (u->say) table(c->d, "cl_phr_", "l", "h", "cl_ph_", &c->phrase, "");
    return 0;
}

/* The names that turn parts of the kernel on, and the timers of the frame. Each
 * wait ends well inside of a line, so a few cycles more or less in the game
 * never change the number of lines. */
static void write_flags(const ctx *c, FILE *f, const features *u)
{
    int pal = !strcmp(c->p->standard, "PAL");
    fprintf(f, "CL_VBLANK_TIM = %d\nCL_OVERSCAN_TIM = %d\nCL_TOP_TIM = 24\nCL_SCORE_X = 56\n", pal ? 67 : 38, pal ? 64 : 33);
    if (u->texts) fprintf(f, "CL_TEXT = 1\n");
    if (c->lanes) fprintf(f, "CL_LANES = 1\n");
    if (c->wide) fprintf(f, "CL_WIDE = 1\n");
    if (u->paddles) fprintf(f, "CL_PADDLES = %d\n", u->paddles);
    if (u->music) fprintf(f, "CL_MUSIC = 1\n");
    if (u->pfram) fprintf(f, "CL_PF_RAM = 1\n");
    if (u->say) fprintf(f, "CL_AVOX = 1\n");
    if (u->save) fprintf(f, "CL_SAVE = 1\nCL_SAVE_BASE = $%04X\n", c->p->save_base & 0x7FFF);
    if (u->sets > 1) fprintf(f, "CL_ART = %d\n", u->sets);
}

/* ---- drawings in several banks --------------------------------------------- */
/* The kernel has to be in the bank of what it draws, so every bank with
 * drawings gets a copy of that part of it. The copies are made here: all the
 * names that the part and its data define get "_s1", "_s2"... at the end. */
static int name_char(int ch) { return isalnum(ch) || ch == '_'; }

static void put_renamed(FILE *f, const char *text, char (*names)[64], int n, const char *suffix)
{
    for (const char *q = text; *q;) {
        if (*q == ';') { while (*q && *q != '\n') fputc(*q++, f); continue; }
        if (!isalpha((unsigned char)*q) && *q != '_') { fputc(*q++, f); continue; }
        size_t k = 0;
        while (name_char((unsigned char)q[k])) k++;
        fwrite(q, 1, k, f);
        for (int i = 0; i < n; i++)
            if (strlen(names[i]) == k && !memcmp(names[i], q, k) && !(q != text && q[-1] == '.')) { fputs(suffix, f); break; }
        q += k;
    }
}

static int labels(const char *text, char (*names)[64], int n, int max)
{
    for (const char *l = text; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
        size_t k = 0;
        while (name_char((unsigned char)l[k])) k++;
        if (!k || k > 63 || isdigit((unsigned char)l[0]) || n >= max) continue;
        const char *r = l + k;
        while (*r == ' ' || *r == '\t') r++;
        if (!strncmp(r, "SET", 3)) continue;
        snprintf(names[n++], 64, "%.*s", (int)k, l);
    }
    return n;
}

/* The parts of the kernel marked with ;@what */
static char *section(const char *kernel, const char *what)
{
    char *out = calloc(1, strlen(kernel) + 1);
    int on = 0;
    size_t n = 0;
    for (const char *l = kernel; *l;) {
        size_t k = strcspn(l, "\n");
        if (l[0] == ';' && l[1] == '@') on = !strncmp(l + 2, what, strlen(what));
        else if (on) { memcpy(out + n, l, k + 1); n += k + 1; }
        l += k + (l[k] != 0);
    }
    return out;
}

static int write_banks(ctx *c, const char *dir, char *names[], int nn, const features *u)
{
    static char lab[2048][64];
    char path[1100], file[40], suffix[16];
    size_t n;
    char *kernel = file_exists("kernel/classic_kernel.asm") ? file_read("kernel/classic_kernel.asm", &n) : NULL;
    snprintf(path, sizeof path, "%s/classic/classic_kernel.asm", sdk_root());
    if (!kernel) kernel = file_read(path, &n);
    if (!kernel) return bad(c, "cannot read %s%s", path, "");
    char *defs = section(kernel, "defs"), *art = section(kernel, "art"), *rest = section(kernel, "main");
    int rc = 0;
    FILE *h = c->h, *null = fopen("/dev/null", "w");
    for (int k = 1; k < u->sets && !rc; k++) {
        char *data = NULL;
        c->set = k;
        c->h = null;
        c->d = open_memstream(&data, &n);
        rc = write_set(c, dir, names, nn, u);
        fclose(c->d);
        snprintf(file, sizeof file, "classic_art_%d.asm", k);
        FILE *f = rc ? NULL : out(dir, file);
        if (f) {
            int m = labels(art, lab, labels(data, lab, 0, 2048), 2048);
            snprintf(suffix, sizeof suffix, "_s%d", k);
            fprintf(f, "; codesize: 500\n; Generated by a26 - do not edit. %s\n", A26_COPYRIGHT);
            if (k == u->sets - 1) { write_flags(c, f, u); fputs(defs, f); }      /* the first bank that is assembled */
            put_renamed(f, data, lab, m, suffix);
            put_renamed(f, art, lab, m, suffix);
            fclose(f);
        }
        free(data);
    }
    fclose(null);
    c->h = h;
    c->set = 0;
    FILE *f = rc ? NULL : out(dir, "classic_kernel_0.asm");
    if (f) { fprintf(f, "; codesize: 1000\n"); fputs(art, f); fputs(rest, f); fclose(f); }
    free(kernel); free(defs); free(art); free(rest);
    return rc;
}

/* The sizes are estimates: the bytes to leave free when they fell short. */
static int spare;

/* Shares the playfields among the banks, in the order of their names. */
static int share(ctx *c, const char *dir, char *names[], int nn, const features *u, uint8_t *set)
{
    int sprites = 0, sound = 0, pf = c->wide ? 88 + 22 + 10 : 66, k = u->sets - 1, kernel = c->lanes ? 2150 : c->wide ? 1330 : 1180;
    c->pf_n = 0;
    for (int i = 0; i < nn; i++) {
        char path[1100], e[256];
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[i]);
        jval *a = json_load(path, e, sizeof e);
        const jval *fr = json_get(a, "frames");
        const char *type = a ? json_str(a, "type", "") : "";
        if (!strcmp(type, "playfield") && c->pf_n < 128) ident(c->pf_name[c->pf_n++], json_str(a, "name", names[i]), 64, 0);
        else if (!strcmp(type, "sprite") && fr && fr->type == J_ARR && fr->n)
            sprites += fr->n * ((c->lanes && fr->kids[0].n < 10 ? 10 : fr->kids[0].n) + 5) + fr->kids[0].n;
        else if (!strcmp(type, "sfx") && fr) sound += fr->n * 3 + 3;
        else if (!strcmp(type, "song")) sound += 260;
        json_free(a);
    }
    /* from the first bank to the last one, which has less room */
    int room = 4096 - 420 - kernel - sprites - 4 * c->pf_n - (c->p->superchip ? 352 : 0) - spare, used = 0, each = c->pf_n;
    int last = room - sound - 560 - (u->say ? 200 : 0) - (u->save ? 260 : 0);
    if (room < pf) room = pf;
    if (last < 0) last = 0;
    each = room / pf;
    for (int i = 0; i < c->pf_n; i++) {
        if (used == each && k > 0) { k--; used = 0; if (!k) each = last / pf; }
        set[i] = (uint8_t)k;
        used++;
    }
    return k == 0 && used > each ? -1 : 0;
}

int classic_assets(const char *dir, const a26_project *p, int sets, char *err, size_t errlen)
{
    static ctx c;
    static uint8_t pf_set[128];
    char path[1100], *names[512];
    features u = { 0 };
    int kb = project_classic(p), rc = 0, nn;
    int bank = kb / 4 - 1, pal = !strcmp(p->standard, "PAL");

    memset(&c, 0, sizeof c);
    c.p = p; c.err = err; c.errlen = errlen;
    if (p->superchip && kb == 4) { snprintf(err, errlen, "the Superchip needs a cartridge of 8k or more (project.toml)"); return -1; }
    tia_tuning(pal, c.notes);
    snprintf(path, sizeof path, "%s/assets", dir);
    nn = list_files(path, ".json", names, 512);
    u.sets = sets;
    u.sound = uses(dir, "sfx_play") || uses(dir, "sfx_play_on");
    u.music = uses(dir, "music_play");
    u.say = p->avox && uses(dir, "avox_say");
    u.save = p->avox && (uses(dir, "best_save") || uses(dir, "best_load"));
    u.pfram = uses(dir, "pf_copy");
    u.texts = uses(dir, "text_show");
    u.paddles = uses(dir, "paddle") ? 1 + (uses(dir, "paddle") > uses(dir, "paddle(0)")) : 0;
    if (u.paddles && strcmp(p->controllers, "paddles"))
        fprintf(stderr, "a26: the game reads paddles: choose them in Project settings, or write controllers = \"paddles\" in project.toml\n");
    c.lanes = uses(dir, "lane_draw") || uses(dir, "lane_x") || uses(dir, "lane_id");
    c.wide = has_wide(dir, names, nn);
    if (c.lanes && c.wide) return bad(&c, "lanes and playfields of 32 columns do not go together: %s%s", "make them 16 columns wide", "");
    if (c.wide && u.paddles) return bad(&c, "paddles and playfields of 32 columns do not go together: %s%s", "make them 16 columns wide", "");
    if (u.pfram && !p->superchip) return bad(&c, "pf_copy() keeps the playfield in the Superchip: turn it on (superchip = true in project.toml) with 8k or more%s%s", "", "");

    c.h = out(dir, "assets.h");
    if (!c.h) { snprintf(err, errlen, "cannot write in build/"); return -1; }
    fprintf(c.h, "/* Generated by a26 - do not edit. %s */\n#ifndef ASSETS_H\n#define ASSETS_H\n#include \"classic.h\"\n\n", A26_COPYRIGHT);
    if (sets > 1) {
        share(&c, dir, names, nn, &u, pf_set);
        c.pf_set = pf_set;
        rc = write_banks(&c, dir, names, nn, &u);
    }
    if (!rc && !(c.d = out(dir, "classic_data.asm"))) { snprintf(err, errlen, "cannot write in build/"); rc = -1; }
    if (!rc) {
        fprintf(c.d, "; codesize: 500\n; Generated by a26 - do not edit. %s\n", A26_COPYRIGHT);
        rc = write_set(&c, dir, names, nn, &u);
        if (sets == 1) write_flags(&c, c.d, &u);
        fclose(c.d);
    }
    fprintf(c.h, "\n#endif\n");
    fclose(c.h);
    for (int i = 0; i < nn; i++) free(names[i]);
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
    if (u.paddles) fprintf(f, "#define CL_PADDLES %d\n", u.paddles);
    if (sets > 1) fprintf(f, "#define CL_ART %d\n", sets);
    if (u.sound) fprintf(f, "#define CL_SFX 1\n");
    if (u.music) fprintf(f, "#define CL_MUSIC 1\n");
    if (u.pfram) fprintf(f, "#define CL_PF_RAM 1\n");
    if (u.texts) fprintf(f, "#define CL_TEXT 1\n");
    if (u.say) fprintf(f, "#define CL_AVOX 1\n");
    if (u.save) fprintf(f, "#define CL_SAVE 1\n");
    fclose(f);

    /* the program: the SDK, the game, and the loop that runs both */
    if (!(f = out(dir, "main.c"))) { snprintf(err, errlen, "cannot write in build/"); return -1; }
    fprintf(f, "/* Generated by a26 - do not edit. %s */\n#include \"assets.h\"\n", A26_COPYRIGHT);
    for (int k = sets - 1; k > 0; k--) fprintf(f, "bank%d {\n#include \"classic_art_%d.asm\"\n}\n", bank - k, k);
    if (bank) fprintf(f, "bank%d {\n", bank);
    fprintf(f, "#include \"classic_data.asm\"\n#include \"classic_kernel%s.asm\"\n%s", sets > 1 ? "_0" : "", bank ? "}\n" : "");
    if (sets > 1) {
        int hit = uses(dir, "pf_hit");
        fprintf(f, "\n/* which bank has each playfield, and the calls that go to it */\nconst unsigned char cl_art[%d] = { ", c.pf_n ? c.pf_n : 1);
        for (int i = 0; i < c.pf_n; i++) fprintf(f, "%s%d", i ? ", " : "", pf_set[i]);
        fprintf(f, "%s };\n", c.pf_n ? "" : "0");
        for (int k = 0; k < sets; k++) {
            char s[16] = "";
            if (k) snprintf(s, sizeof s, "_s%d", k);
            fprintf(f, "bank%d void cl_draw%d() { asm(\"jsr cl_draw%s\"); }\n", bank - k, k, s);
            if (hit) fprintf(f, "bank%d unsigned char cl_hit%d(unsigned char x, unsigned char y) { Y = y; load(x); asm(\"jsr cl_pfhit%s\"); }\n", bank - k, k, s);
            if (u.pfram) fprintf(f, "bank%d void cl_copy%d(unsigned char id) { load(id); asm(\"jsr cl_pfcopy%s\"); }\n", bank - k, k, s);
        }
        fprintf(f, "bank%d void cl_after_() { asm(\"jsr cl_after\"); }\n"
                   "unsigned char cl_set() { X = pf_id & 127; return cl_art[X]; }\n"
                   "void cl_draw_()\n{\n    unsigned char s;\n    s = cl_set();\n", bank);
        for (int k = 1; k < sets; k++) fprintf(f, "    if (s == %d) cl_draw%d();\n", k, k);
        fprintf(f, "    if (s == 0) cl_draw0();\n    cl_after_();\n}\n");
        if (hit) {
            fprintf(f, "unsigned char pf_hit_(unsigned char x, unsigned char y)\n{\n    unsigned char s;\n    s = cl_set();\n");
            for (int k = 1; k < sets; k++) fprintf(f, "    if (s == %d) return cl_hit%d(x, y);\n", k, k);
            fprintf(f, "    return cl_hit0(x, y);\n}\n");
        }
        if (u.pfram) {
            fprintf(f, "void pf_copy(unsigned char id)\n{\n    unsigned char s;\n    X = id;\n    s = cl_art[X];\n");
            for (int k = 0; k < sets; k++) fprintf(f, "    if (s == %d) cl_copy%d(id);\n", k, k);
            fprintf(f, "}\n");
        }
    }
    snprintf(path, sizeof path, "%s/src", dir);
    nn = list_files(path, ".c", names, 512);
    for (int i = 0; i < nn; i++) { fprintf(f, "#include \"%s\"\n", names[i]); free(names[i]); }
    if (!uses(dir, "on_init")) fprintf(f, "void on_init() { }\n");
    if (!uses(dir, "on_vblank")) fprintf(f, "void on_vblank() { }\n");
    fprintf(f, "\nvoid main()\n{\n    *CTRLPF = 1;\n    lives = 255;\n    score_color = 0x0E;\n"
               "    player_hide(0); player_hide(1); missile_hide(0); missile_hide(1); ball_hide();\n%s%s%s"
               "    on_init();\n    while (1) {\n        cl_sync_();\n        on_vblank();\n        cl_draw_();\n%s    }\n}\n",
            c.lanes ? "    for (X = 0; X != LANES; X++) lane_hide(X);\n" : "",
            u.music ? "    song_id = 255;\n" : "", u.texts ? "    text_id = 255;\n" : "",
            uses(dir, "on_overscan") ? "        on_overscan();\n" : "");
    fclose(f);
    return 0;
}

static int compile_once(const a26_project *p, char *err, size_t errlen)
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

/* The bank that did not fit, -1 if that was not the problem */
static int full_bank(int banks)
{
    int bank = -1, b;
    char *log = file_read("build/make.log", NULL);
    if (log && strstr(log, "out of space")) {
        bank = banks - 1;
        for (char *l = strstr(log, "Bank #"); l; l = strstr(l + 1, "Bank #")) if (sscanf(l, "Bank #%d", &b) == 1 && b == 0) bank = 0;
        /* the address at which the code had to end says which one it was */
        const char *at = strstr(log, "too long for $");
        unsigned v;
        if (at && sscanf(at, "too long for $%x", &v) == 1) bank = (int)(v >> 12) & 7;
    }
    free(log);
    return bank;
}

int classic_compile(const a26_project *p, char *err, size_t errlen)
{
    int banks = project_classic(p) / 4, r = compile_once(p, err, errlen);
    /* the drawings do not fit in the last bank: share them among the banks
     * before it. Bank 0 is always for the game. */
    for (int n = 4; r && n / 2 < banks && full_bank(banks) > 0; n++) {
        int sets = n / 2;
        spare = n % 2 ? 200 : 0;
        if (classic_assets(".", p, sets, err, errlen)) return -1;
        r = compile_once(p, err, errlen);
    }
    return r;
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
        else if (spare) fprintf(stderr, "hint: the drawings and sounds do not fit in the banks after bank 0%s.\n",
                                kb < 32 ? ". Choose a bigger cartridge\n      in Project settings, or draw fewer playfields" : ": draw fewer playfields");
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
    unsigned vb = 0, os = 0, ivb = 0, ios = 0, idle[8] = { 0 };
    int kb = project_classic(p), top = kb / 4 - 1;
    memset(r, 0, sizeof *r);
    r->lines_min = 999;
    r->lines_want = strcmp(p->standard, "PAL") ? 262 : 312;
    r->banks = kb / 4;
    snprintf(sym, sizeof sym, "build/%s.sym", p->name);
    int os_game = !symbol(sym, "on_overscan", &os);
    if (symbol(sym, "on_vblank", &vb) || symbol(sym, "cl_idle_vb", &ivb) || symbol(sym, "cl_idle_os", &ios)) return -1;
    vb &= 0x1FFF; os &= 0x1FFF; ivb &= 0x1FFF; ios &= 0x1FFF;

    idle[top] = ivb;
    for (int k = 1; k < top; k++) {                 /* drawings in several banks */
        char nm[24];
        snprintf(nm, sizeof nm, "cl_idle_vb_s%d", k);
        if (!symbol(sym, nm, &idle[top - k])) { idle[top - k] &= 0x1FFF; r->art_banks = k; }
    }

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
            ivb = idle[s.bank & 7];
            if (ivb && pc == ivb && !in_vb) { w_vb = s.cycles; in_vb = 1; }
            else if (in_vb && !(ivb && pc >= ivb && pc < ivb + 7)) {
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
        printf("  ROM bank %d     %d bytes free%s\n", b, r.free_rom[b], r.banks == 1 ? "" : b == 0 ? "  (the game)" : b == r.banks - 1 ? "  (kernel, drawings, sounds)" :
               b >= r.banks - 1 - r.art_banks ? "  (kernel, more drawings)" : "");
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
