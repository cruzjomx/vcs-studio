/*
 * scene_editor.c - the visual scene editor of VCS Studio.
 *
 * Left: the screen as the console shows it (background, playfield, arena,
 * every actor with its copies). Click an actor to select it, drag it to
 * move it. Right: the scene's rules and the selected actor's properties.
 * "Play from this scene" builds the game starting at this scene.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "studio.h"

#define SX 3        /* screen pixel -> editor pixels: TV pixels are wide */
#define SY 2

/* "< value >" button that steps through a list of names; returns 1 when
 * changed. names may contain "" for "none". */
static int pick(const char *label, char *val, size_t n, const char **names, int count, int allow_none)
{
    int k = -1;
    for (int i = 0; i < count; i++) if (!strcmp(names[i], val)) k = i;
    char lbl[128];
    snprintf(lbl, sizeof lbl, "%s: %s", label, val[0] ? val : "none");
    mu_push_id(ui, &val, sizeof val);
    int r = mu_button(ui, lbl);
    mu_pop_id(ui);
    if (!r) return 0;
    k++;
    if (k >= count) k = allow_none ? -1 : 0;
    snprintf(val, n, "%s", k < 0 || !count ? "" : names[k]);
    return 1;
}

static int pick_enum(const char *label, int *v, const char *const *names)
{
    int n = 0;
    while (names[n]) n++;
    char lbl[96];
    snprintf(lbl, sizeof lbl, "%s: %s", label, names[*v < n ? *v : 0]);
    mu_push_id(ui, &v, sizeof v);
    int r = mu_button(ui, lbl);
    mu_pop_id(ui);
    if (r) *v = (*v + 1) % n;
    return r;
}

static int field(const char *label, int *v, int lo, int hi)
{
    mu_label(ui, label);
    mu_Real r = (mu_Real)*v;
    mu_push_id(ui, &v, sizeof v);
    int res = mu_number_ex(ui, &r, 1, "%.0f", MU_OPT_ALIGNCENTER);
    mu_pop_id(ui);
    int nv = (int)r < lo ? lo : (int)r > hi ? hi : (int)r;
    if (nv != *v) { *v = nv; return 1; }
    return (res & MU_RES_CHANGE) != 0;
}

static void swatch(asset *a, const char *label, uint8_t *c, int allow_none)
{
    mu_label(ui, label);
    mu_Rect r = mu_layout_next(ui);
    if (allow_none && !*c) {
        mu_draw_rect(ui, r, mu_color(60, 60, 66, 255));
        mu_draw_control_text(ui, "sprite", r, MU_COLOR_TEXT, MU_OPT_ALIGNCENTER);
    } else draw_atari_color(r, *c);
    if ((ui->mouse_pressed & MU_MOUSE_LEFT) && ui->mouse_pos.x >= r.x && ui->mouse_pos.x < r.x + r.w &&
        ui->mouse_pos.y >= r.y && ui->mouse_pos.y < r.y + r.h)
        pick_color(a, c);
    if ((ui->mouse_pressed & MU_MOUSE_RIGHT) && allow_none && ui->mouse_pos.x >= r.x && ui->mouse_pos.x < r.x + r.w &&
        ui->mouse_pos.y >= r.y && ui->mouse_pos.y < r.y + r.h) { *c = 0; a->dirty = 1; }
}

/* ---- the screen -------------------------------------------------------------- */
static void draw_playfield(const scene_def *sc, mu_Rect r)
{
    const asset *pf = find_asset(A_PLAYFIELD, sc->playfield);
    if (sc->pf0) {
        for (int x = 0; x < 160; x++) {
            int px = x >= 80 ? (sc->reflect ? 159 - x : x - 80) : x;
            if (px < 16 && ((sc->pf0 >> (4 + px / 4)) & 1)) draw_atari_color(mu_rect(r.x + x * SX, r.y, SX, r.h), sc->pf_color);
        }
    }
    if (!pf) return;
    for (int row = 0; row < pf->rows; row++) {
        int y0 = sc->pf_y + row * pf->row_height;
        for (int x = 0; x < 160; x += 4) {
            int on;
            if (pf->pf_w == 40) on = (int)(pf->pf[row] >> (39 - x / 4)) & 1;
            else {
                int px = x >= 80 ? (sc->reflect ? 156 - x : x - 80) : x;
                on = px >= 16 && px < 80 ? (int)(pf->pf[row] >> (15 - (px - 16) / 4)) & 1 : 0;
            }
            if (on) draw_atari_color(mu_rect(r.x + x * SX, r.y + y0 * SY, 4 * SX, pf->row_height * SY), sc->pf_color);
        }
    }
}

static void draw_sprite(const scene_actor *act, int x, int y, mu_Rect r, int selected)
{
    const asset *spr = find_asset(A_SPRITE, act->sprite);
    if (!spr) {
        mu_draw_rect(ui, mu_rect(r.x + x * SX, r.y + y * SY, 8 * SX, 8 * SY), mu_color(200, 40, 40, 255));
        return;
    }
    int stretch = (spr->nusiz & 7) == 5 ? 2 : (spr->nusiz & 7) == 7 ? 4 : 1;
    for (int row = 0; row < spr->height; row++)
        for (int b = 0; b < 8; b++)
            if (spr->gfx[0][row] & (0x80 >> b))
                draw_atari_color(mu_rect(r.x + (x + b * stretch) * SX, r.y + (y + row) * SY, SX * stretch, SY), act->color ? act->color : spr->color[row]);
    if (selected) mu_draw_box(ui, mu_rect(r.x + x * SX - 2, r.y + y * SY - 2, 8 * stretch * SX + 4, spr->height * SY + 4), mu_color(255, 255, 255, 255));
}

static int actor_h(const scene_actor *act)
{
    const asset *spr = find_asset(A_SPRITE, act->sprite);
    return spr ? spr->height : 8;
}

static void screen(asset *a, int rows)
{
    scene_def *sc = &a->sc;
    static int drag = -1, dox, doy;
    static asset *drag_asset;
    mu_layout_row(ui, 1, (int[]){ 160 * SX + 2 }, rows * SY + 2);
    mu_Rect r = mu_layout_next(ui);
    r.x++; r.y++; r.w = 160 * SX; r.h = rows * SY;
    draw_atari_color(r, sc->bg);
    draw_playfield(sc, r);
    /* arena */
    mu_draw_box(ui, mu_rect(r.x + sc->left * SX, r.y + sc->top * SY, (sc->right - sc->left) * SX, (sc->bottom - sc->top) * SY),
                mu_color(255, 255, 255, 60));
    for (int i = 0; i < sc->nactors; i++) {
        const scene_actor *act = &sc->actors[i];
        for (int k = 0; k < (act->count > 0 ? act->count : 1); k++)
            draw_sprite(act, act->x + k * act->sx, act->y + k * act->sy, r, i == sc->sel && k == 0);
    }
    /* hud preview */
    if (sc->hud) mu_draw_box(ui, mu_rect(r.x + 56 * SX, r.y + 1 * SY, 48 * SX, 5 * SY), mu_color(255, 255, 255, 120));

    mu_Vec2 m = ui->mouse_pos;
    int inside = m.x >= r.x && m.x < r.x + r.w && m.y >= r.y && m.y < r.y + r.h;
    int sx = (m.x - r.x) / SX, sy = (m.y - r.y) / SY;
    if ((ui->mouse_pressed & MU_MOUSE_LEFT) && inside) {
        drag = -1;
        for (int i = sc->nactors - 1; i >= 0 && drag < 0; i--) {
            const scene_actor *act = &sc->actors[i];
            for (int k = 0; k < (act->count > 0 ? act->count : 1); k++) {
                int ax = act->x + k * act->sx, ay = act->y + k * act->sy;
                if (sx >= ax && sx < ax + 8 && sy >= ay && sy < ay + actor_h(act)) {
                    drag = i; dox = sx - act->x; doy = sy - act->y; drag_asset = a;
                    sc->sel = i;
                    break;
                }
            }
        }
    }
    if (!(ui->mouse_down & MU_MOUSE_LEFT)) drag = -1;
    if (drag >= 0 && drag_asset == a && drag < sc->nactors) {
        scene_actor *act = &sc->actors[drag];
        int nx = sx - dox, ny = sy - doy;
        nx &= ~1;                                   /* even pixels: easier to line up */
        if (nx < 0) nx = 0;
        if (nx > 152) nx = 152;
        if (ny < 0) ny = 0;
        if (ny > rows - 1) ny = rows - 1;
        if (nx != act->x || ny != act->y) { act->x = nx; act->y = ny; a->dirty = 1; }
    }
    if (inside) {
        char pos[48];
        snprintf(pos, sizeof pos, "x %d  y %d", sx, sy);
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, pos);
    } else {
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "Click an actor to select it, drag it to move it. The box is the arena.");
    }
}

/* ---- panels ------------------------------------------------------------------ */
static void scene_panel(asset *a)
{
    scene_def *sc = &a->sc;
    const char *names[128];
    int n;
    mu_layout_row(ui, 2, (int[]){ 90, -1 }, 0);
    mu_label(ui, "Title");
    if (mu_textbox(ui, sc->title, 7) & MU_RES_CHANGE) {
        for (char *q = sc->title; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        a->dirty = 1;
    }
    mu_layout_row(ui, 4, (int[]){ 90, 50, 90, 50 }, 18);
    swatch(a, "Background", &sc->bg, 0);
    swatch(a, "Playfield", &sc->pf_color, 0);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    n = asset_names(A_PLAYFIELD, names, 128);
    if (pick("Playfield", sc->playfield, sizeof sc->playfield, names, n, 1)) a->dirty = 1;
    mu_layout_row(ui, 4, (int[]){ 90, 70, 90, 70 }, 0);
    if (field("Playfield y", &sc->pf_y, 0, 200)) a->dirty = 1;
    if (field("Lives", &sc->lives, 1, 9)) a->dirty = 1;
    mu_layout_row(ui, 2, (int[]){ 160, 160 }, 0);
    if (mu_checkbox(ui, "Mirrored right half", &sc->reflect)) a->dirty = 1;
    if (mu_checkbox(ui, "Walls block actors", &sc->walls)) a->dirty = 1;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    if (pick_enum("Win when", &sc->win, scene_wins)) a->dirty = 1;
    mu_layout_row(ui, 4, (int[]){ 90, 70, 90, 70 }, 0);
    if (field("Win score", &sc->win_score, 0, 65000)) a->dirty = 1;
    if (field("Time (s)", &sc->time, 0, 999)) a->dirty = 1;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    n = asset_names(A_SCENE, names, 128);
    if (pick("Next scene", sc->next, sizeof sc->next, names, n, 1)) a->dirty = 1;
    n = asset_names(A_SONG, names, 128);
    if (pick("Music", sc->music, sizeof sc->music, names, n, 1)) a->dirty = 1;
    if (mu_checkbox(ui, "Score and lives on screen", &sc->hud)) a->dirty = 1;
    if (mu_header(ui, "Arena and sounds")) {
        mu_layout_row(ui, 4, (int[]){ 90, 70, 90, 70 }, 0);
        if (field("Top", &sc->top, 0, 200)) a->dirty = 1;
        if (field("Bottom", &sc->bottom, 0, 240)) a->dirty = 1;
        if (field("Left", &sc->left, 0, 159)) a->dirty = 1;
        if (field("Right", &sc->right, 0, 160)) a->dirty = 1;
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        n = asset_names(A_SFX, names, 128);
        for (int k = 0; k < 6; k++)
            if (pick(scene_sounds[k], sc->sfx[k], sizeof sc->sfx[k], names, n, 1)) a->dirty = 1;
    }
}

static void actor_panel(asset *a)
{
    scene_def *sc = &a->sc;
    const char *names[128];
    int n;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Actors");
    mu_layout_row(ui, 3, (int[]){ 100, 100, 100 }, 0);
    for (int i = 0; i < sc->nactors; i++) {
        char lbl[48];
        snprintf(lbl, sizeof lbl, "%s%.30s", i == sc->sel ? "> " : "", sc->actors[i].name[0] ? sc->actors[i].name : sc->actors[i].sprite);
        mu_push_id(ui, &i, sizeof i);
        if (mu_button(ui, lbl)) sc->sel = i;
        mu_pop_id(ui);
    }
    mu_layout_row(ui, 3, (int[]){ 100, 100, 100 }, 0);
    if (mu_button(ui, "Add actor") && sc->nactors < MAX_ACTORS) {
        scene_actor *x = &sc->actors[sc->nactors];
        if (sc->nactors && sc->sel < sc->nactors) *x = sc->actors[sc->sel];
        else {
            memset(x, 0, sizeof *x);
            n = asset_names(A_SPRITE, names, 1);
            if (n) snprintf(x->sprite, sizeof x->sprite, "%s", names[0]);
            x->count = 1; x->speed = 1; x->sx = 16; x->walls = -1; x->role = 1; x->fire_rate = 4; x->points = 50;
        }
        snprintf(x->name, sizeof x->name, "actor%d", sc->nactors + 1);
        x->x = (x->x + 20) % 140; x->y = (x->y + 10) % 150;
        sc->sel = sc->nactors++;
        a->dirty = 1;
    }
    if (mu_button(ui, "Delete") && sc->nactors && sc->sel < sc->nactors) {
        memmove(&sc->actors[sc->sel], &sc->actors[sc->sel + 1], (size_t)(sc->nactors - sc->sel - 1) * sizeof sc->actors[0]);
        sc->nactors--;
        if (sc->sel >= sc->nactors && sc->sel) sc->sel--;
        a->dirty = 1;
    }
    mu_label(ui, "");
    if (!sc->nactors || sc->sel >= sc->nactors) return;
    scene_actor *x = &sc->actors[sc->sel];
    mu_layout_row(ui, 2, (int[]){ 90, -1 }, 0);
    mu_label(ui, "Name");
    if (mu_textbox(ui, x->name, sizeof x->name) & MU_RES_CHANGE) a->dirty = 1;
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    n = asset_names(A_SPRITE, names, 128);
    if (pick("Sprite", x->sprite, sizeof x->sprite, names, n, 0)) a->dirty = 1;
    mu_layout_row(ui, 2, (int[]){ 160, 160 }, 0);
    if (pick_enum("Moves", &x->behavior, scene_behaviors)) a->dirty = 1;
    if (pick_enum("Is", &x->role, scene_roles)) a->dirty = 1;
    mu_layout_row(ui, 4, (int[]){ 90, 70, 90, 70 }, 0);
    if (field("x", &x->x, 0, 159)) a->dirty = 1;
    if (field("y", &x->y, 0, 240)) a->dirty = 1;
    if (field("Copies", &x->count, 1, 24)) a->dirty = 1;
    if (field("Speed", &x->speed, 1, 8)) a->dirty = 1;
    if (field("Step x", &x->sx, -80, 80)) a->dirty = 1;
    if (field("Step y", &x->sy, -80, 80)) a->dirty = 1;
    if (field("Points", &x->points, 0, 9999)) a->dirty = 1;
    swatch(a, "Color", &x->color, 1);
    mu_layout_row(ui, 2, (int[]){ 160, 160 }, 0);
    if (pick_enum("Shoots", &x->shoot, scene_shots)) a->dirty = 1;
    if (x->shoot && x->role == 1) {
        mu_layout_row(ui, 2, (int[]){ 90, 70 }, 0);
        if (field("Fire rate", &x->fire_rate, 0, 255)) a->dirty = 1;
    }
    mu_layout_row(ui, 3, (int[]){ 100, 100, 140 }, 0);
    if (mu_checkbox(ui, "Respawn", &x->respawn)) a->dirty = 1;
    if (mu_checkbox(ui, "Animate", &x->animate)) a->dirty = 1;
    {
        int w = x->walls < 0 ? sc->walls : x->walls;
        if (mu_checkbox(ui, "Stops at walls", &w)) { x->walls = w; a->dirty = 1; }
    }
    static const char *const help[] = {
        "does not move", "joystick, 8 directions", "joystick, left and right", "joystick, up and down",
        "follows paddle 0", "left and right, turns at walls", "up and down, turns at walls", "diagonal, bounces",
        "walks toward the hero", "wanders", "falls; with Respawn it starts again at the top" };
    static const char *const rhelp[] = { "the player", "touching it costs a life; shots destroy it", "touching it gives points",
                                         "touching it wins the scene", "only decoration" };
    char hl[200];
    snprintf(hl, sizeof hl, "%s; %s.", help[x->behavior], rhelp[x->role]);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, hl);
}

void edit_scene(asset *a)
{
    scene_def *sc = &a->sc;
    int rows = project.lines - 1;
    mu_layout_row(ui, 3, (int[]){ 200, 150, -1 }, 0);
    if (mu_button(ui, "Play from this scene")) studio_run_scene(a->name);
    if (mu_button(ui, "Play the game")) studio_run_scene("");
    mu_label(ui, "Right-click the actor color to use the sprite's colors.");
    mu_layout_row(ui, 2, (int[]){ 160 * SX + 8, -1 }, -1);
    mu_layout_begin_column(ui);
    screen(a, rows);
    mu_layout_end_column(ui);
    mu_layout_begin_column(ui);
    if (mu_header_ex(ui, "Scene", MU_OPT_EXPANDED)) scene_panel(a);
    if (mu_header_ex(ui, "Actor", MU_OPT_EXPANDED)) actor_panel(a);
    mu_layout_end_column(ui);
    color_picker("Color", NULL);
    (void)sc;
}
