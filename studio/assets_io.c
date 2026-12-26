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

static const char *kind_name[] = { "sprite", "playfield", "sfx", "song", "phrase", "logo", "scene", "text" };
const char *const pf_margins[] = { "extend", "wall", "empty", NULL };

static int index_of(const char *const *names, const char *v, int def)
{
    for (int i = 0; v && names[i]; i++) if (!strcmp(names[i], v)) return i;
    return def;
}

static void scene_defaults(scene_def *sc)
{
    memset(sc, 0, sizeof *sc);
    sc->pf_color = 0x84;
    sc->reflect = 1;
    sc->top = 12; sc->bottom = project.lines - 13; sc->left = 8; sc->right = 152;
    sc->lives = 3; sc->win_score = 100; sc->hud = 1; sc->walls = 1;
    sc->scroll_speed = 8; sc->view = -1;
}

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
    if (kind == A_PLAYFIELD && project_classic(&project)) { a->rows = 22; a->row_height = 8; for (int i = 0; i < 22; i++) a->color[i] = 0x1C; }
    if (kind == A_TEXT)
        for (int i = 0; i < 6 && name[i]; i++) a->text[i] = (char)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i] == '_' ? ' ' : name[i]);
    a->nsfx = 8;
    for (int i = 0; i < 8; i++) { a->sfx[i][0] = 4; a->sfx[i][1] = (uint8_t)(8 + i); a->sfx[i][2] = (uint8_t)(15 - i * 2); }
    a->volume = 8; a->loop = 1;
    a->npat = 1; a->norder = 1;
    strcpy(a->pat[0].name, "A");
    strcpy(a->order[0], "A");
    a->rate = 6000;
    scene_defaults(&a->sc);
    if (kind == A_SCENE) {
        int k = 0;
        for (const char *q = name; *q && k < 6; q++) a->sc.title[k++] = (char)(*q >= 'a' && *q <= 'z' ? *q - 32 : *q);
    }
    a->dirty = 1;
}

static int kind_of(const char *t)
{
    for (int i = 0; i < A_SOURCE; i++) if (!strcmp(t, kind_name[i])) return i;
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
        const jval *in = json_get(j, "playfields");         /* Classic, drawings in several banks: kept as it is */
        a->only[0] = 0;
        for (int i = 0; in && in->type == J_ARR && i < in->n; i++) {
            size_t at = strlen(a->only);
            snprintf(a->only + at, sizeof a->only - at, "%s\"%s\"", at ? ", " : "", in->kids[i].str ? in->kids[i].str : "");
        }
    } else if (k == A_PLAYFIELD) {
        const jval *rows = json_get(j, "rows");
        a->rows = 0;
        a->pf_w = json_int(j, "width", 16);
        if (a->pf_w != 40 && a->pf_w != 32) a->pf_w = 16;
        for (int r = 0; rows && r < rows->n && r < MAX_PF_ROWS; r++, a->rows++) a->pf[r] = bits_of(rows->kids[r].str, a->pf_w);
        a->row_height = json_int(j, "row_height", 8);
        /* Classic: a color per row and the margins */
        const jval *rc = json_get(j, "row_colors");
        int solid = json_int(j, "color", 0x1C);
        for (int r = 0; r < MAX_HEIGHT; r++)
            a->color[r] = (uint8_t)(json_as_int(rc && rc->type == J_ARR && r < rc->n ? &rc->kids[r] : NULL, solid) & 0xFE);
        const char *mg = json_str(j, "margin", "extend");
        for (int k2 = 0; k2 < 3; k2++) if (!strcmp(mg, pf_margins[k2])) a->margin = k2;
    } else if (k == A_LOGO) {
        const jval *rows = json_get(j, "rows"), *col = json_get(j, "colors");
        int solid = json_int(j, "color", 0x0E);
        a->pf_w = 48;
        a->rows = 0;
        for (int r = 0; rows && r < rows->n && r < 48; r++, a->rows++) a->pf[r] = bits_of(rows->kids[r].str, 48);
        for (int r = 0; r < MAX_HEIGHT; r++)
            a->color[r] = (uint8_t)(json_as_int(col && col->type == J_ARR && r < col->n ? &col->kids[r] : NULL, solid) & 0xFE);
        if (!a->rows) a->rows = 1;
    } else if (k == A_SCENE) {
        scene_def *sc = &a->sc;
        const jval *act = json_get(j, "actors"), *sfx = json_get(j, "sfx");
        scene_defaults(sc);
        snprintf(sc->title, sizeof sc->title, "%s", json_str(j, "title", ""));
        snprintf(sc->playfield, sizeof sc->playfield, "%s", json_str(j, "playfield", ""));
        snprintf(sc->next, sizeof sc->next, "%s", json_str(j, "next", ""));
        snprintf(sc->music, sizeof sc->music, "%s", json_str(j, "music", ""));
        for (int k2 = 0; k2 < 6; k2++) snprintf(sc->sfx[k2], sizeof sc->sfx[k2], "%s", sfx ? json_str(sfx, scene_sounds[k2], "") : "");
        sc->bg = (uint8_t)(json_int(j, "background", 0) & 0xFE);
        sc->pf_color = (uint8_t)(json_int(j, "pf_color", 0x0E) & 0xFE);
        sc->reflect = strcmp(json_str(j, "pf_mode", "reflect"), "repeat") != 0;
        sc->pf0 = json_int(j, "pf0", 0);
        sc->pf_y = json_int(j, "pf_y", 0);
        sc->top = json_int(j, "top", sc->top); sc->bottom = json_int(j, "bottom", sc->bottom);
        sc->left = json_int(j, "left", sc->left); sc->right = json_int(j, "right", sc->right);
        sc->lives = json_int(j, "lives", 3);
        sc->win = index_of(scene_wins, json_str(j, "win", "none"), 0);
        sc->win_score = json_int(j, "win_score", 100);
        sc->time = json_int(j, "time", 0);
        sc->hud = json_int(j, "hud", 1);
        sc->walls = json_int(j, "walls", 1);
        sc->start = json_int(j, "start", 0);
        sc->players = index_of(scene_players, json_str(j, "players", "one"), 0);
        sc->scroll = index_of(scene_scrolls, json_str(j, "scroll", "none"), 0);
        sc->scroll_speed = json_int(j, "scroll_speed", 8);
        sc->save_scores = json_int(j, "save_scores", 0);
        const jval *sn = json_get(j, "screens");
        for (int i = 0; sn && sn->type == J_ARR && i < sn->n && sc->nscreens < 8; i++)
            snprintf(sc->screens[sc->nscreens++], sizeof sc->screens[0], "%s", sn->kids[i].str ? sn->kids[i].str : "");
        sc->bricks = json_int(j, "bricks", 0);
        sc->loop = json_int(j, "loop", 0);
        sc->pits = json_int(j, "pits", 0);
        const jval *rl = json_get(j, "rules");
        for (int i = 0; rl && rl->type == J_ARR && i < rl->n && sc->nrules < MAX_RULES; i++) {
            const jval *o = &rl->kids[i];
            scene_rule *r = &sc->rules[sc->nrules++];
            r->when = index_of(rule_whens, json_str(o, "when", "start"), 0);
            r->act = index_of(rule_dos, json_str(o, "do", "add_score"), 0);
            r->n = json_int(o, "n", 1);
            r->value = json_int(o, "value", r->act <= 2 || r->act == 8 ? 1 : 0);
            r->color = (uint8_t)(r->value & 0xFE);
            snprintf(r->who, sizeof r->who, "%s", json_str(o, "who", ""));
            snprintf(r->target, sizeof r->target, "%s", json_str(o, "target", ""));
            snprintf(r->name, sizeof r->name, "%s", json_str(o, "name", ""));
            snprintf(r->text, sizeof r->text, "%s", json_str(o, "text", ""));
        }
        for (int i = 0; act && act->type == J_ARR && i < act->n && sc->nactors < MAX_ACTORS; i++) {
            const jval *o = &act->kids[i];
            scene_actor *x = &sc->actors[sc->nactors++];
            snprintf(x->name, sizeof x->name, "%s", json_str(o, "name", ""));
            snprintf(x->sprite, sizeof x->sprite, "%s", json_str(o, "sprite", ""));
            x->behavior = index_of(scene_behaviors, json_str(o, "behavior", "static"), 0);
            x->role = index_of(scene_roles, json_str(o, "role", (x->behavior >= 1 && x->behavior <= 4) || x->behavior == 11 || x->behavior == 15 ? "hero" :
                                                              x->behavior == 13 ? "decor" : x->behavior == 14 ? "hero2" : "enemy"), 1);
            x->shoot = index_of(scene_shots, json_str(o, "shoot", "none"), 0);
            x->count = json_int(o, "count", 1);
            x->x = json_int(o, "x", 76); x->y = json_int(o, "y", 90);
            x->sx = json_int(o, "sx", json_int(o, "spacing_x", 16)); x->sy = json_int(o, "sy", json_int(o, "spacing_y", 0));
            x->speed = json_int(o, "speed", 1);
            x->fire_rate = json_int(o, "fire_rate", 4);
            x->points = json_int(o, "points", x->role == 2 ? 10 : x->role == 1 ? 50 : 0);
            x->color = (uint8_t)(json_int(o, "color", 0) & 0xFE);
            x->respawn = json_int(o, "respawn", 0);
            x->animate = json_int(o, "animate", 0);
            x->walls = json_int(o, "walls", -1);
            x->hits = json_int(o, "hits", 1);
        }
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
    } else if (k == A_TEXT) {
        snprintf(a->text, sizeof a->text, "%s", json_str(j, "text", ""));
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
        if (a->only[0]) fprintf(f, "  \"playfields\": [%s],\n", a->only);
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
        if (a->pf_w != 16) fprintf(f, "  \"width\": %d,\n", a->pf_w);
        fprintf(f, "  \"row_height\": %d,\n", a->row_height);
        if (project_classic(&project)) {
            int one = 1;
            for (int r = 1; r < a->rows && r < MAX_HEIGHT; r++) one &= a->color[r] == a->color[0];
            fprintf(f, "  \"margin\": \"%s\",\n", pf_margins[a->margin]);
            if (one) fprintf(f, "  \"color\": \"0x%02X\",\n", a->color[0]);
            else {
                fprintf(f, "  \"row_colors\": [");
                for (int r = 0; r < a->rows && r < MAX_HEIGHT; r++) fprintf(f, "%s\"0x%02X\"", r ? ", " : "", a->color[r]);
                fprintf(f, "],\n");
            }
        }
        fprintf(f, "  \"rows\": [\n");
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
    } else if (a->kind == A_SCENE) {
        const scene_def *sc = &a->sc;
        fprintf(f, "  \"title\": \"%s\",\n  \"background\": \"0x%02X\",\n  \"pf_color\": \"0x%02X\",\n", sc->title, sc->bg, sc->pf_color);
        if (sc->start) fprintf(f, "  \"start\": true,\n");
        if (sc->playfield[0]) fprintf(f, "  \"playfield\": \"%s\",\n", sc->playfield);
        if (sc->playfield[0] || sc->nscreens) fprintf(f, "  \"pf_y\": %d,\n", sc->pf_y);
        fprintf(f, "  \"pf_mode\": \"%s\",\n", sc->reflect ? "reflect" : "repeat");
        if (sc->pf0) fprintf(f, "  \"pf0\": \"0x%02X\",\n", sc->pf0);
        fprintf(f, "  \"walls\": %s,\n  \"top\": %d,\n  \"bottom\": %d,\n  \"left\": %d,\n  \"right\": %d,\n",
                sc->walls ? "true" : "false", sc->top, sc->bottom, sc->left, sc->right);
        fprintf(f, "  \"lives\": %d,\n  \"win\": \"%s\",\n", sc->lives, scene_wins[sc->win]);
        if (sc->win == 3) fprintf(f, "  \"win_score\": %d,\n", sc->win_score);
        if (sc->time) fprintf(f, "  \"time\": %d,\n", sc->time);
        if (!sc->hud) fprintf(f, "  \"hud\": false,\n");
        if (sc->players) fprintf(f, "  \"players\": \"%s\",\n", scene_players[sc->players]);
        if (sc->scroll) fprintf(f, "  \"scroll\": \"%s\",\n", scene_scrolls[sc->scroll]);
        if (sc->scroll == 1 || sc->scroll == 2 || sc->scroll == 4) fprintf(f, "  \"scroll_speed\": %d,\n", sc->scroll_speed);
        if (sc->nscreens) {
            fprintf(f, "  \"screens\": [");
            for (int i = 0; i < sc->nscreens; i++) fprintf(f, "%s\"%s\"", i ? ", " : "", sc->screens[i]);
            fprintf(f, "],\n");
        }
        if (sc->bricks) fprintf(f, "  \"bricks\": %d,\n", sc->bricks);
        if (sc->loop) fprintf(f, "  \"loop\": true,\n");
        if (sc->pits) fprintf(f, "  \"pits\": true,\n");
        if (sc->save_scores) fprintf(f, "  \"save_scores\": true,\n");
        if (sc->next[0]) fprintf(f, "  \"next\": \"%s\",\n", sc->next);
        if (sc->music[0]) fprintf(f, "  \"music\": \"%s\",\n", sc->music);
        int ns = 0;
        for (int k = 0; k < 6; k++) if (sc->sfx[k][0]) ns++;
        if (ns) {
            fprintf(f, "  \"sfx\": {");
            for (int k = 0, m = 0; k < 6; k++)
                if (sc->sfx[k][0]) fprintf(f, "%s\"%s\": \"%s\"", m++ ? ", " : " ", scene_sounds[k], sc->sfx[k]);
            fprintf(f, " },\n");
        }
        fprintf(f, "  \"actors\": [\n");
        for (int i = 0; i < sc->nactors; i++) {
            const scene_actor *x = &sc->actors[i];
            fprintf(f, "    { \"name\": \"%s\", \"sprite\": \"%s\", \"behavior\": \"%s\", \"role\": \"%s\",\n"
                       "      \"x\": %d, \"y\": %d, \"count\": %d, \"sx\": %d, \"sy\": %d, \"speed\": %d, \"points\": %d",
                    x->name, x->sprite, scene_behaviors[x->behavior], scene_roles[x->role],
                    x->x, x->y, x->count, x->sx, x->sy, x->speed, x->points);
            if (x->shoot) fprintf(f, ", \"shoot\": \"%s\", \"fire_rate\": %d", scene_shots[x->shoot], x->fire_rate);
            if (x->color) fprintf(f, ", \"color\": \"0x%02X\"", x->color);
            if (x->hits > 1) fprintf(f, ", \"hits\": %d", x->hits);
            if (x->respawn) fprintf(f, ", \"respawn\": true");
            if (x->animate) fprintf(f, ", \"animate\": true");
            if (x->walls >= 0) fprintf(f, ", \"walls\": %s", x->walls ? "true" : "false");
            fprintf(f, " }%s\n", i + 1 < sc->nactors ? "," : "");
        }
        fprintf(f, "  ]%s\n", sc->nrules ? "," : "");
        if (sc->nrules) fprintf(f, "  \"rules\": [\n");
        for (int i = 0; i < sc->nrules; i++) {
            const scene_rule *r = &sc->rules[i];
            fprintf(f, "    { \"when\": \"%s\"", rule_whens[r->when]);
            if (rule_needs_who(r->when) && r->who[0]) fprintf(f, ", \"who\": \"%s\"", r->who);
            if (rule_needs_n(r->when)) fprintf(f, ", \"n\": %d", r->n);
            fprintf(f, ", \"do\": \"%s\"", rule_dos[r->act]);
            if (rule_needs_target(r->act)) fprintf(f, ", \"target\": \"%s\"", r->target);
            if (r->act <= 2 || r->act == 6 || r->act == 8) fprintf(f, ", \"value\": %d", r->value);
            if (r->act == 14 || r->act == 15) fprintf(f, ", \"value\": \"0x%02X\"", r->color);
            if (r->act == 5 || (r->act >= 9 && r->act <= 13)) fprintf(f, ", \"name\": \"%s\"", r->name);
            if (r->act == 16) fprintf(f, ", \"text\": \"%s\"", r->text);
            fprintf(f, " }%s\n", i + 1 < sc->nrules ? "," : "");
        }
        if (sc->nrules) fprintf(f, "  ]\n");
    } else if (a->kind == A_TEXT) {
        fprintf(f, "  \"text\": \"%s\"\n", a->text);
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
