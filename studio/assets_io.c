/*
 * assets_io.c - reads and writes the asset JSON files edited by VCS Studio.
 * The files stay small, sorted and diff-friendly (one sprite row per line).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "studio.h"
#include "assets.h"
#include "speech.h"

static const char *kind_name[] = { "sprite", "playfield", "sfx", "song", "phrase", "logo" };

void asset_new(asset *a, int kind, const char *name)
{
    memset(a, 0, sizeof *a);
    a->kind = kind;
    snprintf(a->name, sizeof a->name, "%s", name);
    snprintf(a->path, sizeof a->path, "%s/assets/%s.json", project_dir, name);
    a->height = 8; a->frames = 1;
    for (int i = 0; i < MAX_HEIGHT; i++) a->color[i] = 0x0E;
    a->rows = 12; a->row_height = 16; a->pf_w = 16;
    if (kind == A_LOGO) a->rows = 16;
    a->nsfx = 8;
    for (int i = 0; i < 8; i++) { a->sfx[i][0] = 4; a->sfx[i][1] = (uint8_t)(8 + i); a->sfx[i][2] = (uint8_t)(15 - i * 2); }
    a->volume = 8; a->loop = 1;
    a->npat = 1; a->norder = 1;
    strcpy(a->pat[0].name, "A");
    strcpy(a->order[0], "A");
    a->rate = 6000;
    a->dirty = 1;
}

static int kind_of(const char *t)
{
    for (int i = 0; i < 6; i++) if (!strcmp(t, kind_name[i])) return i;
    return -1;
}

static uint64_t bits_of(const char *row, int w)
{
    uint64_t v = 0;
    for (int i = 0; i < w; i++) {
        v <<= 1;
        if (row && *row) { if (*row != '.' && *row != ' ') v |= 1; row++; }
    }
    return v;
}

static void load_events(const jval *arr, event *ev, int *n)
{
    *n = 0;
    if (!arr || arr->type != J_ARR) return;
    for (int i = 0; i < arr->n && *n < MAX_EVENTS; i++) {
        const jval *e = &arr->kids[i];
        if (e->type != J_ARR || e->n < 2) continue;
        int note = e->kids[0].type == J_STR ? note_from_name(e->kids[0].str) : json_as_int(&e->kids[0], 0);
        ev[*n].note = (uint8_t)(note < 0 ? 0 : note);
        ev[*n].frames = (uint8_t)json_as_int(&e->kids[1], 8);
        (*n)++;
    }
}

int asset_load(asset *a, const char *path)
{
    char err[256];
    jval *j = json_load(path, err, sizeof err);
    if (!j) { set_status("%s", err); return -1; }
    int k = kind_of(json_str(j, "type", ""));
    if (k < 0) { json_free(j); return -1; }
    asset_new(a, k, json_str(j, "name", "unnamed"));
    snprintf(a->path, sizeof a->path, "%s", path);
    a->dirty = 0;
    if (k == A_SPRITE) {
        const jval *fr = json_get(j, "frames"), *col = json_get(j, "colors");
        a->frames = 0;
        for (int f = 0; fr && f < fr->n && f < MAX_FRAMES; f++, a->frames++) {
            const jval *rows = &fr->kids[f];
            a->height = rows->n < MAX_HEIGHT ? rows->n : MAX_HEIGHT;
            for (int r = 0; r < a->height; r++) a->gfx[f][r] = (uint8_t)bits_of(rows->kids[r].str, 8);
        }
        if (!a->frames) a->frames = 1;
        int solid = json_int(j, "color", 0x0E);
        for (int r = 0; r < MAX_HEIGHT; r++) {
            const jval *c = col && col->type == J_ARR && r < col->n ? &col->kids[r] : NULL;
            if (c && c->type == J_ARR) c = r < c->n ? &c->kids[0] : NULL;   /* per-frame colors: first */
            a->color[r] = (uint8_t)(json_as_int(c, solid) & 0xFE);
        }
        a->nusiz = json_int(j, "nusiz", 0);
    } else if (k == A_PLAYFIELD) {
        const jval *rows = json_get(j, "rows");
        a->rows = 0;
        a->pf_w = json_int(j, "width", 16) == 40 ? 40 : 16;
        for (int r = 0; rows && r < rows->n && r < MAX_PF_ROWS; r++, a->rows++) a->pf[r] = bits_of(rows->kids[r].str, a->pf_w);
        a->row_height = json_int(j, "row_height", 8);
    } else if (k == A_LOGO) {
        const jval *rows = json_get(j, "rows"), *col = json_get(j, "colors");
        int solid = json_int(j, "color", 0x0E);
        a->pf_w = 48;
        a->rows = 0;
        for (int r = 0; rows && r < rows->n && r < 48; r++, a->rows++) a->pf[r] = bits_of(rows->kids[r].str, 48);
        for (int r = 0; r < MAX_HEIGHT; r++)
            a->color[r] = (uint8_t)(json_as_int(col && col->type == J_ARR && r < col->n ? &col->kids[r] : NULL, solid) & 0xFE);
        if (!a->rows) a->rows = 1;
    } else if (k == A_SFX) {
        const jval *fr = json_get(j, "frames");
        a->nsfx = 0;
        for (int i = 0; fr && i < fr->n && i < MAX_SFX; i++, a->nsfx++)
            for (int x = 0; x < 3; x++) a->sfx[i][x] = (uint8_t)json_as_int(x < fr->kids[i].n ? &fr->kids[i].kids[x] : NULL, 0);
    } else if (k == A_SONG) {
        const jval *pats = json_get(j, "patterns"), *order = json_get(j, "order");
        a->npat = 0;
        a->norder = 0;
        if (pats && pats->type == J_OBJ && order && order->type == J_ARR) {
            for (int i = 0; i < pats->n && a->npat < MAX_PATTERNS; i++) {
                pattern *p = &a->pat[a->npat++];
                snprintf(p->name, sizeof p->name, "%s", pats->kids[i].str ? pats->kids[i].str : "?");
                load_events(json_get(&pats->kids[i], "melody"), p->mel, &p->nmel);
                load_events(json_get(&pats->kids[i], "bass"), p->bass, &p->nbass);
            }
            for (int i = 0; i < order->n && a->norder < MAX_ORDER; i++)
                snprintf(a->order[a->norder++], sizeof a->order[0], "%s", order->kids[i].str ? order->kids[i].str : "A");
        } else {
            a->npat = 1;
            strcpy(a->pat[0].name, "A");
            load_events(json_get(j, "melody"), a->pat[0].mel, &a->pat[0].nmel);
            load_events(json_get(j, "bass"), a->pat[0].bass, &a->pat[0].nbass);
            a->norder = 1;
            strcpy(a->order[0], "A");
        }
        a->pat_sel = 0;
        a->volume = json_int(j, "volume", 8);
        a->loop = json_int(j, "loop", 1);
        const jval *env = json_get(j, "envelope");
        a->nenv = 0;
        for (int i = 0; env && i < env->n && i < 32; i++) a->env[a->nenv++] = (uint8_t)json_as_int(&env->kids[i], 15);
    } else if (k == A_PHRASE) {
        snprintf(a->text, sizeof a->text, "%s", json_str(j, "text", ""));
        snprintf(a->wav, sizeof a->wav, "%s", json_str(j, "wav", ""));
        a->rate = json_int(j, "rate", 6000);
        const jval *codes = json_get(j, "codes");
        a->ncodes = 0;
        if (codes && codes->type == J_ARR && codes->n) {
            for (int i = 0; i < codes->n && a->ncodes < MAX_CODES; i++) {
                const jval *v = &codes->kids[i];
                int c = v->type == J_STR ? speech_code(v->str) : json_as_int(v, -1);
                if (c >= 0) a->codes[a->ncodes++] = (uint8_t)c;
            }
        } else {
            a->ncodes = speech_from_text(a->text, a->codes, MAX_CODES);
        }
    }
    json_free(j);
    return 0;
}

static void note_name(int n, char *out)
{
    static const char *names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (!n) strcpy(out, "-");
    else sprintf(out, "%s%d", names[n % 12], n / 12 - 1);
}

static void save_events_ind(FILE *f, const char *ind, const char *key, const event *ev, int n, int last)
{
    fprintf(f, "%s\"%s\": [", ind, key);
    for (int i = 0; i < n; i++) {
        char nm[8];
        note_name(ev[i].note, nm);
        fprintf(f, "%s[\"%s\", %d]", i ? ", " : "", nm, ev[i].frames);
    }
    fprintf(f, "]%s\n", last ? "" : ",");
}

static void save_events(FILE *f, const char *key, const event *ev, int n, int last)
{
    save_events_ind(f, "  ", key, ev, n, last);
}

int asset_save(asset *a)
{
    FILE *f = fopen(a->path, "w");
    if (!f) { set_status("cannot write %s", a->path); return -1; }
    fprintf(f, "{\n  \"type\": \"%s\",\n  \"name\": \"%s\",\n", kind_name[a->kind], a->name);
    if (a->kind == A_SPRITE) {
        fprintf(f, "  \"nusiz\": %d,\n  \"frames\": [\n", a->nusiz);
        for (int fr = 0; fr < a->frames; fr++) {
            fprintf(f, "    [");
            for (int r = 0; r < a->height; r++) {
                char row[9];
                for (int b = 0; b < 8; b++) row[b] = (a->gfx[fr][r] & (0x80 >> b)) ? 'X' : '.';
                row[8] = 0;
                fprintf(f, "%s\"%s\"", r ? ",\n     " : "", row);
            }
            fprintf(f, "]%s\n", fr + 1 < a->frames ? "," : "");
        }
        fprintf(f, "  ],\n  \"colors\": [");
        for (int r = 0; r < a->height; r++) fprintf(f, "%s\"0x%02X\"", r ? ", " : "", a->color[r]);
        fprintf(f, "]\n");
    } else if (a->kind == A_PLAYFIELD) {
        if (a->pf_w == 40) fprintf(f, "  \"width\": 40,\n");
        fprintf(f, "  \"row_height\": %d,\n  \"rows\": [\n", a->row_height);
        for (int r = 0; r < a->rows; r++) {
            char row[41];
            for (int b = 0; b < a->pf_w; b++) row[b] = (a->pf[r] >> (a->pf_w - 1 - b)) & 1 ? 'X' : '.';
            row[a->pf_w] = 0;
            fprintf(f, "    \"%s\"%s\n", row, r + 1 < a->rows ? "," : "");
        }
        fprintf(f, "  ]\n");
    } else if (a->kind == A_LOGO) {
        fprintf(f, "  \"rows\": [\n");
        for (int r = 0; r < a->rows; r++) {
            char row[49];
            for (int b = 0; b < 48; b++) row[b] = (a->pf[r] >> (47 - b)) & 1 ? 'X' : '.';
            row[48] = 0;
            fprintf(f, "    \"%s\"%s\n", row, r + 1 < a->rows ? "," : "");
        }
        fprintf(f, "  ],\n  \"colors\": [");
        for (int r = 0; r < a->rows; r++) fprintf(f, "%s\"0x%02X\"", r ? ", " : "", a->color[r]);
        fprintf(f, "]\n");
    } else if (a->kind == A_SFX) {
        fprintf(f, "  \"frames\": [");
        for (int i = 0; i < a->nsfx; i++) fprintf(f, "%s[%d, %d, %d]", i ? ", " : "", a->sfx[i][0], a->sfx[i][1], a->sfx[i][2]);
        fprintf(f, "]\n");
    } else if (a->kind == A_SONG) {
        fprintf(f, "  \"volume\": %d,\n  \"loop\": %s,\n  \"envelope\": [", a->volume, a->loop ? "true" : "false");
        for (int i = 0; i < a->nenv; i++) fprintf(f, "%s%d", i ? ", " : "", a->env[i]);
        fprintf(f, "],\n");
        if (a->npat == 1 && a->norder == 1 && !strcmp(a->order[0], a->pat[0].name)) {
            save_events(f, "melody", a->pat[0].mel, a->pat[0].nmel, 0);
            save_events(f, "bass", a->pat[0].bass, a->pat[0].nbass, 1);
        } else {
            fprintf(f, "  \"order\": [");
            for (int i = 0; i < a->norder; i++) fprintf(f, "%s\"%s\"", i ? ", " : "", a->order[i]);
            fprintf(f, "],\n  \"patterns\": {\n");
            for (int i = 0; i < a->npat; i++) {
                fprintf(f, "    \"%s\": {\n", a->pat[i].name);
                save_events_ind(f, "      ", "melody", a->pat[i].mel, a->pat[i].nmel, 0);
                save_events_ind(f, "      ", "bass", a->pat[i].bass, a->pat[i].nbass, 1);
                fprintf(f, "    }%s\n", i + 1 < a->npat ? "," : "");
            }
            fprintf(f, "  }\n");
        }
    } else if (a->kind == A_PHRASE) {
        fprintf(f, "  \"text\": \"%s\",\n", a->text);
        if (a->wav[0]) fprintf(f, "  \"wav\": \"%s\",\n  \"rate\": %d,\n", a->wav, a->rate);
        fprintf(f, "  \"codes\": [");
        for (int i = 0; i < a->ncodes; i++) {
            const char *nm = speech_name(a->codes[i]);
            if (nm) fprintf(f, "%s\"%s\"", i ? ", " : "", nm);
            else fprintf(f, "%s%d", i ? ", " : "", a->codes[i]);
        }
        fprintf(f, "]\n");
    }
    fprintf(f, "}\n");
    fclose(f);
    a->dirty = 0;
    set_status("saved %s", a->path);
    return 0;
}
