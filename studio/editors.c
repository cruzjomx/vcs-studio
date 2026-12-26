/*
 * editors.c - asset editors of VCS Studio: sprites, playfields, sound
 * effects, songs and AtariVox phrases.
 *
 * Every editor works on the in-memory asset (studio.h) and marks it dirty;
 * Save writes the JSON that `a26 assets` compiles.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "studio.h"
#include "classic.h"
#include "assets.h"
#include "speech.h"
#include "import.h"
#include "pftemplates.h"

/* ---- small widgets -------------------------------------------------------- */
static int num(int *v, int lo, int hi, int step)
{
    mu_Real r = (mu_Real)*v;
    mu_push_id(ui, &v, sizeof v);
    int res = mu_number_ex(ui, &r, (mu_Real)step, "%.0f", MU_OPT_ALIGNCENTER);
    mu_pop_id(ui);
    int nv = (int)r;
    if (nv < lo) nv = lo;
    if (nv > hi) nv = hi;
    if (nv != *v) { *v = nv; return 1; }
    return res & MU_RES_CHANGE ? 1 : 0;
}

static int num8(uint8_t *v, int lo, int hi)
{
    int t = *v, r = num(&t, lo, hi, 1);
    *v = (uint8_t)t;
    return r;
}

/* A clickable/paintable grid. get/set read and write one cell. */
typedef int (*cell_get)(asset *, int, int);
typedef void (*cell_set)(asset *, int, int, int);

static void grid(asset *a, int cols, int rows, int cw, int chh, cell_get get, cell_set set, const uint8_t *row_color)
{
    static int paint_value = -1;
    mu_layout_row(ui, 1, (int[]){ cols * cw + 2 }, rows * chh + 2);
    mu_Rect r = mu_layout_next(ui);
    mu_Id id = mu_get_id(ui, &a->gfx, sizeof(void *));
    mu_update_control(ui, id, r, MU_OPT_HOLDFOCUS);
    mu_draw_rect(ui, r, mu_color(20, 20, 24, 255));
    if (!(ui->mouse_down & MU_MOUSE_LEFT)) paint_value = -1;
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < cols; x++) {
            mu_Rect c = mu_rect(r.x + 1 + x * cw, r.y + 1 + y * chh, cw - 1, chh - 1);
            int on = get(a, x, y);
            if (on) {
                if (row_color) draw_atari_color(c, row_color[y]);
                else mu_draw_rect(ui, c, mu_color(230, 200, 90, 255));
            } else {
                mu_draw_rect(ui, c, (x + y) & 1 ? mu_color(48, 48, 56, 255) : mu_color(56, 56, 64, 255));
            }
            if (ui->focus == id && (ui->mouse_down & MU_MOUSE_LEFT)) {
                mu_Vec2 m = ui->mouse_pos;
                if (m.x >= c.x && m.x < c.x + cw && m.y >= c.y && m.y < c.y + chh) {
                    if (paint_value < 0) paint_value = !on;
                    if (on != paint_value) { set(a, x, y, paint_value); a->dirty = 1; }
                }
            }
        }
}

/* ---- import from a file into the current asset ------------------------- */
static void import_row(asset *a, const char *label, char *buf, size_t n,
                       int (*fn)(asset *, const char *, char *, size_t))
{
    mu_layout_row(ui, 3, (int[]){ 70, -110, 100 }, 0);
    mu_label(ui, label);
    mu_push_id(ui, &buf, sizeof buf);
    mu_textbox(ui, buf, (int)n);
    mu_pop_id(ui);
    if (mu_button(ui, "Import") && buf[0]) {
        char path[1400], err[300];
        if (buf[0] == '/') snprintf(path, sizeof path, "%s", buf);
        else snprintf(path, sizeof path, "%s/%s", project_dir, buf);
        if (fn(a, path, err, sizeof err)) set_status("%s", err);
        else { asset_load(a, a->path); set_status("imported %s", buf); }
    }
}

static int import_sprite_png(asset *a, const char *path, char *err, size_t n)
{
    return import_png_sprite(path, a->name, 0, a->path, err, n);
}

static int import_pf_png(asset *a, const char *path, char *err, size_t n)
{
    return import_png_playfield(path, a->name, a->row_height, a->pf_w == 16 ? 0 : a->pf_w == 32 ? 32 : 1, a->path, err, n);
}

static int import_logo_png(asset *a, const char *path, char *err, size_t n)
{
    return import_png_logo(path, a->name, a->path, err, n);
}

static int import_song_midi(asset *a, const char *path, char *err, size_t n)
{
    return import_midi(path, a->name, 0, 0, strcmp(project.standard, "PAL") ? 60 : 50, a->path, err, n);
}

/* ---- color picker ---------------------------------------------------------- */
static uint8_t *picker_target;
static asset *picker_owner;

int color_picker(const char *title, uint8_t *color)
{
    int changed = 0;
    if (!picker_target) return 0;
    if (mu_begin_window_ex(ui, title, mu_rect(420, 120, 16 * 22 + 24, 8 * 22 + 70), MU_OPT_NOCLOSE)) {
        mu_layout_row(ui, 1, (int[]){ -1 }, 8 * 22 + 2);
        mu_Rect r = mu_layout_next(ui);
        for (int i = 0; i < 128; i++) {
            mu_Rect c = mu_rect(r.x + (i & 15) * 22, r.y + (i >> 4) * 22, 20, 20);
            draw_atari_color(c, (uint8_t)(i << 1));
            if ((uint8_t)(i << 1) == *picker_target) {
                mu_draw_box(ui, c, mu_color(255, 255, 255, 255));
            }
            if (ui->mouse_pressed & MU_MOUSE_LEFT) {
                mu_Vec2 m = ui->mouse_pos;
                if (m.x >= c.x && m.x < c.x + 20 && m.y >= c.y && m.y < c.y + 20) {
                    *picker_target = (uint8_t)(i << 1);
                    changed = 1;
                }
            }
        }
        mu_layout_row(ui, 2, (int[]){ 120, 80 }, 0);
        char lbl[32];
        snprintf(lbl, sizeof lbl, "color 0x%02X", *picker_target);
        mu_label(ui, lbl);
        if (mu_button(ui, "Close")) picker_target = NULL;
        mu_end_window(ui);
    }
    if (changed && picker_owner) picker_owner->dirty = 1;
    (void)color;
    return changed;
}

void pick_color(asset *owner, uint8_t *target)
{
    picker_target = target;
    picker_owner = owner;
}

/* ---- sprite ------------------------------------------------------------------ */
static int spr_get(asset *a, int x, int y) { return (a->gfx[a->frame_sel][y] >> (7 - x)) & 1; }
static void spr_set(asset *a, int x, int y, int v)
{
    uint8_t m = (uint8_t)(0x80 >> x);
    if (v) a->gfx[a->frame_sel][y] |= m; else a->gfx[a->frame_sel][y] &= (uint8_t)~m;
}

static void sprite_preview(asset *a, mu_Rect r, int frame, int scale)
{
    static const int copies[8][4] = {
        { 1, 0, 0, 0 }, { 2, 16, 0, 0 }, { 2, 32, 0, 0 }, { 3, 16, 32, 0 },
        { 2, 64, 0, 0 }, { 1, 0, 0, 0 }, { 3, 32, 64, 0 }, { 1, 0, 0, 0 } };
    int mode = a->nusiz & 7, stretch = mode == 5 ? 2 : mode == 7 ? 4 : 1;
    for (int k = 0; k < copies[mode][0]; k++) {
        int off = k ? copies[mode][k] : 0;
        for (int y = 0; y < a->height; y++)
            for (int x = 0; x < 8; x++)
                if ((a->gfx[frame][y] >> (7 - x)) & 1)
                    draw_atari_color(mu_rect(r.x + (off + x * stretch) * scale, r.y + y * scale, scale * stretch, scale), a->color[y]);
    }
}

void edit_sprite(asset *a)
{
    char buf[64];
    mu_layout_row(ui, 8, (int[]){ 60, 30, 80, 30, 70, 70, 60, 60 }, 0);
    snprintf(buf, sizeof buf, "frame %d/%d", a->frame_sel + 1, a->frames);
    mu_label(ui, "Frame");
    if (mu_button(ui, "<") && a->frame_sel > 0) a->frame_sel--;
    mu_label(ui, buf);
    if (mu_button(ui, ">") && a->frame_sel + 1 < a->frames) a->frame_sel++;
    if (mu_button(ui, "+ frame") && a->frames < MAX_FRAMES) {
        memcpy(a->gfx[a->frames], a->gfx[a->frame_sel], MAX_HEIGHT);
        a->frame_sel = a->frames++;
        a->dirty = 1;
    }
    if (mu_button(ui, "- frame") && a->frames > 1) {
        memmove(a->gfx[a->frame_sel], a->gfx[a->frame_sel + 1], (size_t)(a->frames - a->frame_sel - 1) * MAX_HEIGHT);
        a->frames--;
        if (a->frame_sel >= a->frames) a->frame_sel = a->frames - 1;
        a->dirty = 1;
    }
    if (mu_button(ui, "Flip")) {
        for (int y = 0; y < a->height; y++) {
            uint8_t b = a->gfx[a->frame_sel][y], o = 0;
            for (int i = 0; i < 8; i++) if (b & (1 << i)) o |= (uint8_t)(0x80 >> i);
            a->gfx[a->frame_sel][y] = o;
        }
        a->dirty = 1;
    }
    if (mu_button(ui, "Clear")) { memset(a->gfx[a->frame_sel], 0, MAX_HEIGHT); a->dirty = 1; }
    static char png[256];
    import_row(a, "PNG strip", png, sizeof png, import_sprite_png);
    mu_layout_row(ui, 2, (int[]){ 70, 160 }, 0);
    mu_label(ui, "Library");
    if (mu_button(ui, "Ready-made sprites...")) library_open(a);

    mu_layout_row(ui, 4, (int[]){ 60, 90, 60, 90 }, 0);
    mu_label(ui, "Height");
    if (num(&a->height, 1, MAX_HEIGHT, 1)) a->dirty = 1;
    mu_label(ui, "NUSIZ");
    if (num(&a->nusiz, 0, 7, 1)) a->dirty = 1;

    int cw = a->height > 32 ? 14 : 22;
    mu_layout_row(ui, 3, (int[]){ 8 * 26 + 4, 40, -1 }, a->height * cw + 4);
    mu_layout_begin_column(ui);
    grid(a, 8, a->height, 26, cw, spr_get, spr_set, a->color);
    mu_layout_end_column(ui);

    mu_layout_begin_column(ui);
    for (int y = 0; y < a->height; y++) {
        mu_layout_row(ui, 1, (int[]){ 30 }, cw - 5);
        mu_Rect c = mu_layout_next(ui);
        draw_atari_color(c, a->color[y]);
        if ((ui->mouse_pressed & MU_MOUSE_LEFT) && ui->mouse_pos.x >= c.x && ui->mouse_pos.x < c.x + c.w &&
            ui->mouse_pos.y >= c.y && ui->mouse_pos.y < c.y + c.h) {
            picker_target = &a->color[y];
            picker_owner = a;
        }
    }
    mu_layout_end_column(ui);

    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, a->height * 4 + 8);
    mu_Rect pv = mu_layout_next(ui);
    mu_draw_rect(ui, pv, mu_color(0, 0, 0, 255));
    sprite_preview(a, mu_rect(pv.x + 4, pv.y + 4, 0, 0), a->frame_sel, 3);
    mu_layout_row(ui, 1, (int[]){ -1 }, a->height * 4 + 8);
    pv = mu_layout_next(ui);
    mu_draw_rect(ui, pv, mu_color(0, 0, 0, 255));
    sprite_preview(a, mu_rect(pv.x + 4, pv.y + 4, 0, 0), (int)(SDL_GetTicks() / 160) % a->frames, 3);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Top: frame. Bottom: animation (NUSIZ copies).");
    mu_label(ui, "Click the color swatches to pick row colors.");
    mu_layout_end_column(ui);

    color_picker("Row color", NULL);
}

/* ---- playfield ---------------------------------------------------------------- */
static int pf_get(asset *a, int x, int y) { return (int)(a->pf[y] >> (a->pf_w - 1 - x)) & 1; }
static void pf_set(asset *a, int x, int y, int v)
{
    uint64_t m = (uint64_t)1 << (a->pf_w - 1 - x);
    if (v) a->pf[y] |= m; else a->pf[y] &= ~m;
}

/* Any number of rows to the 22 of a Classic screen, the way a26 build does it */
static void fit_rows(asset *a)
{
    uint64_t old[MAX_PF_ROWS];
    int n = a->rows;
    if (n == CLASSIC_PF_ROWS || n < 1) return;
    memcpy(old, a->pf, sizeof old);
    memset(a->pf, 0, sizeof a->pf);
    for (int r = 0; r < CLASSIC_PF_ROWS; r++) a->pf[r] = old[r * n / CLASSIC_PF_ROWS];
    a->rows = CLASSIC_PF_ROWS;
    a->row_height = CLASSIC_PF_LINES;
    a->dirty = 1;
}

/* Classic: 22 rows of 16 columns and their mirror, a color per row, and what
 * the 16 pixels of each side do. */
static void edit_playfield_classic(asset *a)
{
    if (a->rows != CLASSIC_PF_ROWS) {
        char lbl[120];
        snprintf(lbl, sizeof lbl, "This playfield has %d rows; the screen has 22 and the build stretches it.", a->rows);
        mu_layout_row(ui, 2, (int[]){ 560, 160 }, 0);
        mu_label(ui, lbl);
        if (mu_button(ui, "Make it 22 rows")) fit_rows(a);
    }
    int wide = a->pf_w == 32;
    mu_layout_row(ui, 8, (int[]){ 60, 90, 50, 60, 60, 190, 110, -1 }, 0);
    mu_label(ui, "Margins");
    if (mu_button(ui, pf_margins[a->margin])) { a->margin = (a->margin + 1) % 3; a->dirty = 1; }
    if (mu_button(ui, "Up")) { memmove(a->pf, a->pf + 1, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[a->rows - 1] = 0; a->dirty = 1; }
    if (mu_button(ui, "Down")) { memmove(a->pf + 1, a->pf, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[0] = 0; a->dirty = 1; }
    if (mu_button(ui, "Clear")) { memset(a->pf, 0, sizeof a->pf); a->dirty = 1; }
    if (mu_button(ui, "All rows like the first")) { for (int r = 1; r < MAX_HEIGHT; r++) a->color[r] = a->color[0]; a->dirty = 1; }
    if (mu_checkbox(ui, "32 columns", &wide)) {     /* the right half was the mirror of the left one */
        for (int y = 0; y < a->rows; y++) {
            uint64_t v = a->pf[y] & 0xFFFF, o = v << 16;
            if (wide) { for (int c = 0; c < 16; c++) if (v >> c & 1) o |= (uint64_t)1 << (15 - c); }
            else o = a->pf[y] >> 16 & 0xFFFF;
            a->pf[y] = o;
        }
        a->pf_w = wide ? 32 : 16;
        a->dirty = 1;
    }
    static const char *const what[] = { "the sides go on with the first column", "a wall on each side", "nothing on the sides" };
    mu_label(ui, what[a->margin]);
    static char png[256];
    import_row(a, "PNG", png, sizeof png, import_pf_png);

    static int tpl = 1, seed = 1;
    mu_layout_row(ui, 6, (int[]){ 70, 150, 40, 70, 90, -1 }, 0);
    mu_label(ui, "Template");
    char tl[64];
    snprintf(tl, sizeof tl, "< %s >", pft_get(tpl)->name);
    if (mu_button(ui, tl)) tpl = (tpl + 1) % pft_count();
    mu_label(ui, "Seed");
    num(&seed, 0, 9999, 1);
    if (mu_button(ui, "Apply")) {
        int rh, n = pft_make(tpl, wide ? 32 : 16, (unsigned)seed, a->pf, &rh);
        for (int y = n; y < MAX_PF_ROWS; y++) a->pf[y] = 0;
        a->rows = n;
        a->row_height = rh;
        fit_rows(a);
        a->dirty = 1;
    }
    mu_label(ui, pft_get(tpl)->desc);

    const int ch = 20, cw = wide ? 16 : 22;
    mu_layout_row(ui, 3, (int[]){ a->pf_w * cw + 6, 40, -1 }, a->rows * ch + 4);
    mu_layout_begin_column(ui);
    grid(a, a->pf_w, a->rows, cw, ch, pf_get, pf_set, a->color);
    mu_layout_end_column(ui);
    mu_layout_begin_column(ui);
    for (int y = 0; y < a->rows && y < MAX_HEIGHT; y++) {
        mu_layout_row(ui, 1, (int[]){ 30 }, ch - ui->style->spacing);
        mu_Rect c = mu_layout_next(ui);
        draw_atari_color(c, a->color[y]);
        if ((ui->mouse_pressed & MU_MOUSE_LEFT) && ui->mouse_pos.x >= c.x && ui->mouse_pos.x < c.x + c.w &&
            ui->mouse_pos.y >= c.y && ui->mouse_pos.y < c.y + c.h) {
            picker_target = &a->color[y];
            picker_owner = a;
        }
    }
    mu_layout_end_column(ui);
    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, a->rows * ch);
    mu_Rect r = mu_layout_next(ui);
    int px = r.w / 40 > 12 ? 12 : r.w / 40, h = ch;
    mu_draw_rect(ui, mu_rect(r.x, r.y, px * 40, a->rows * h), mu_color(0, 0, 0, 255));
    for (int y = 0; y < a->rows && y < MAX_HEIGHT; y++) {
        if (a->margin == 1 || (a->margin == 0 && pf_get(a, 0, y) && (!wide || pf_get(a, 31, y)))) {
            draw_atari_color(mu_rect(r.x, r.y + y * h, px * 4, h), a->color[y]);
            draw_atari_color(mu_rect(r.x + px * 36, r.y + y * h, px * 4, h), a->color[y]);
        }
        for (int c = 0; wide && c < 32; c++)
            if (pf_get(a, c, y)) draw_atari_color(mu_rect(r.x + (4 + c) * px, r.y + y * h, px, h), a->color[y]);
        for (int c = 0; !wide && c < 16; c++)
            if (pf_get(a, c, y)) {
                draw_atari_color(mu_rect(r.x + (4 + c) * px, r.y + y * h, px, h), a->color[y]);
                draw_atari_color(mu_rect(r.x + (35 - c) * px, r.y + y * h, px, h), a->color[y]);
            }
    }
    mu_layout_end_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    char use[200], up[64];
    size_t k = 0;
    for (const char *q = a->name; *q && k + 1 < sizeof up; q++) up[k++] = (char)(*q >= 'a' && *q <= 'z' ? *q - 32 : (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') ? *q : '_');
    up[k] = 0;
    snprintf(use, sizeof use, "In the code: pf_load(PF_%s). Column c is at x = 16 + 4c, row r at y = 4r. Click a color to change it.", up);
    mu_label(ui, use);
    color_picker("Row color", NULL);
}

/* ---- text: six letters in the place of the score (Classic) ------------------ */
void edit_text(asset *a)
{
    mu_layout_row(ui, 3, (int[]){ 60, 160, -1 }, 0);
    mu_label(ui, "Text");
    if (mu_textbox(ui, a->text, 7) & MU_RES_CHANGE) {
        for (char *q = a->text; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        a->dirty = 1;
    }
    mu_label(ui, "up to six: A-Z 0-9 ! ? - . :");
    mu_layout_row(ui, 1, (int[]){ 48 * 12 + 24 }, 7 * 12 + 24);
    mu_Rect r = mu_layout_next(ui);
    mu_draw_rect(ui, r, mu_color(0, 0, 0, 255));
    int n = (int)strlen(a->text), bad = 0;
    for (int i = 0; i < n && i < 6; i++) {
        const unsigned char *g = classic_letter(a->text[i]);
        int col = (6 - n) / 2 + i;
        if (!g) { bad = 1; continue; }
        for (int y = 0; y < 7; y++) for (int x = 0; x < 8; x++)
            if (g[y] & (0x80 >> x)) mu_draw_rect(ui, mu_rect(r.x + 12 + (col * 8 + x) * 12, r.y + 12 + y * 12, 12, 12), mu_color(236, 236, 236, 255));
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, bad ? "One of the letters is not in the font." : "It takes the place of the score: text_show(TEXT_NAME), and text_hide() to see the score again.");
}

void edit_playfield(asset *a)
{
    if (project_classic(&project) && a->pf_w != 40) { edit_playfield_classic(a); return; }
    static int reflect = 1;
    int wide = a->pf_w == 40;
    mu_layout_row(ui, 9, (int[]){ 50, 90, 80, 90, 80, 115, 60, 60, 60 }, 0);
    mu_label(ui, "Rows");
    if (num(&a->rows, 1, MAX_PF_ROWS, 1)) a->dirty = 1;
    mu_label(ui, "Row lines");
    if (num(&a->row_height, 1, 64, 1)) a->dirty = 1;
    mu_checkbox(ui, "Reflect", &reflect);
    if (mu_checkbox(ui, "40 columns", &wide)) {
        /* 16 -> 40: the pattern goes to columns 4-19 and its mirror */
        for (int y = 0; y < a->rows; y++) {
            uint64_t v = a->pf[y], o = 0;
            if (wide) { for (int c = 0; c < 16; c++) if ((v >> (15 - c)) & 1) o |= (uint64_t)1 << (39 - 4 - c) | (uint64_t)1 << (39 - (reflect ? 35 - c : 24 + c)); }
            else o = (v >> (39 - 19)) & 0xFFFF;
            a->pf[y] = o;
        }
        a->pf_w = wide ? 40 : 16;
        a->dirty = 1;
    }
    if (mu_button(ui, "Up")) { memmove(a->pf, a->pf + 1, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[a->rows - 1] = 0; a->dirty = 1; }
    if (mu_button(ui, "Down")) { memmove(a->pf + 1, a->pf, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[0] = 0; a->dirty = 1; }
    if (mu_button(ui, "Clear")) { memset(a->pf, 0, sizeof a->pf); a->dirty = 1; }
    static char png[256];
    import_row(a, "PNG", png, sizeof png, import_pf_png);

    /* ready-made playfields */
    static int tpl = 1, seed = 1;
    mu_layout_row(ui, 6, (int[]){ 70, 150, 40, 70, 90, -1 }, 0);
    mu_label(ui, "Template");
    {
        char lbl[64];
        snprintf(lbl, sizeof lbl, "< %s >", pft_get(tpl)->name);
        if (mu_button(ui, lbl)) tpl = (tpl + 1) % pft_count();
    }
    mu_label(ui, "Seed");
    num(&seed, 0, 9999, 1);
    if (mu_button(ui, "Apply")) {
        int rh, n = pft_make(tpl, wide, (unsigned)seed, a->pf, &rh);
        for (int y = n; y < MAX_PF_ROWS; y++) a->pf[y] = 0;
        a->rows = n;
        a->row_height = rh;
        a->dirty = 1;
        set_status("%s template: %d rows of %d lines", pft_get(tpl)->name, n, rh);
    }
    mu_label(ui, pft_get(tpl)->desc);

    int ch = a->rows > 64 ? 5 : a->rows > 40 ? 8 : a->rows > 24 ? 12 : 18, cw = wide ? 13 : 22;
    mu_layout_row(ui, 2, (int[]){ a->pf_w * cw + 6, -1 }, a->rows * ch + 4);
    mu_layout_begin_column(ui);
    grid(a, a->pf_w, a->rows, cw, ch, pf_get, pf_set, NULL);
    mu_layout_end_column(ui);
    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, a->rows * ch + 2);
    mu_Rect r = mu_layout_next(ui);
    int px = r.w / 40 > 0 ? r.w / 40 : 1;
    mu_draw_rect(ui, mu_rect(r.x, r.y, px * 40, a->rows * ch), mu_color(0, 0, 0, 255));
    for (int y = 0; y < a->rows; y++)
        for (int c = 0; wide && c < 40; c++)
            if ((a->pf[y] >> (39 - c)) & 1)
                mu_draw_rect(ui, mu_rect(r.x + c * px, r.y + y * ch, px, ch), mu_color(120, 200, 120, 255));
    for (int y = 0; y < a->rows; y++)
        for (int c = 0; !wide && c < 16; c++) {
            if (!((a->pf[y] >> (15 - c)) & 1)) continue;
            int right = reflect ? 39 - 4 - c : 20 + 4 + c;
            mu_draw_rect(ui, mu_rect(r.x + (4 + c) * px, r.y + y * ch, px, ch), mu_color(120, 200, 120, 255));
            mu_draw_rect(ui, mu_rect(r.x + right * px, r.y + y * ch, px, ch), mu_color(120, 200, 120, 255));
        }
    mu_layout_end_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, wide ? "40 columns: the asymmetric playfield (playfield = \"asymmetric\"); columns 0-1 sit under the HMOVE bar."
                      : "Columns 0-15 are PF1/PF2 of the left half; the preview shows the whole screen.");
}

/* ---- logo (48 pixels, a color per row) ------------------------------------- */
void edit_logo(asset *a)
{
    mu_layout_row(ui, 6, (int[]){ 50, 90, 70, 70, 70, -1 }, 0);
    mu_label(ui, "Rows");
    if (num(&a->rows, 1, 48, 1)) a->dirty = 1;
    if (mu_button(ui, "Up")) { memmove(a->pf, a->pf + 1, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[a->rows - 1] = 0; a->dirty = 1; }
    if (mu_button(ui, "Down")) { memmove(a->pf + 1, a->pf, (size_t)(a->rows - 1) * sizeof a->pf[0]); a->pf[0] = 0; a->dirty = 1; }
    if (mu_button(ui, "Clear")) { memset(a->pf, 0, sizeof a->pf); a->dirty = 1; }
    mu_label(ui, "logo_draw(a26_logos[LOGO_NAME], y)");
    static char png[256];
    import_row(a, "PNG", png, sizeof png, import_logo_png);

    int ch = a->rows > 24 ? 10 : 14;
    mu_layout_row(ui, 2, (int[]){ 48 * 12 + 4, 40 }, a->rows * ch + 4);
    mu_layout_begin_column(ui);
    grid(a, 48, a->rows, 12, ch, pf_get, pf_set, a->color);
    mu_layout_end_column(ui);
    mu_layout_begin_column(ui);
    for (int y = 0; y < a->rows; y++) {
        mu_layout_row(ui, 1, (int[]){ 30 }, ch - 5);
        mu_Rect c = mu_layout_next(ui);
        draw_atari_color(c, a->color[y]);
        if ((ui->mouse_pressed & MU_MOUSE_LEFT) && ui->mouse_pos.x >= c.x && ui->mouse_pos.x < c.x + c.w &&
            ui->mouse_pos.y >= c.y && ui->mouse_pos.y < c.y + c.h) {
            picker_target = &a->color[y];
            picker_owner = a;
        }
    }
    mu_layout_end_column(ui);
    mu_layout_row(ui, 1, (int[]){ 48 * 3 + 8 }, a->rows * 3 + 8);
    mu_Rect pv = mu_layout_next(ui);
    mu_draw_rect(ui, pv, mu_color(0, 0, 0, 255));
    for (int y = 0; y < a->rows; y++)
        for (int x = 0; x < 48; x++)
            if ((a->pf[y] >> (47 - x)) & 1) draw_atari_color(mu_rect(pv.x + 4 + x * 3, pv.y + 4 + y * 3, 3, 3), a->color[y]);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Click the color swatches to pick row colors.");
    color_picker("Row color", NULL);
}

/* ---- sound effect ---------------------------------------------------------------- */
void edit_sfx(asset *a)
{
    mu_layout_row(ui, 5, (int[]){ 70, 70, 80, 80, -1 }, 0);
    if (mu_button(ui, "Play")) snd_play_sfx((const uint8_t (*)[3])a->sfx, a->nsfx);
    if (mu_button(ui, "Stop")) snd_stop();
    if (mu_button(ui, "+ frame") && a->nsfx < MAX_SFX) {
        if (a->nsfx) memcpy(a->sfx[a->nsfx], a->sfx[a->nsfx - 1], 3);
        a->nsfx++;
        a->dirty = 1;
    }
    if (mu_button(ui, "- frame") && a->nsfx > 1) { a->nsfx--; a->dirty = 1; }
    mu_label(ui, "one row per frame (1/60 s)");
    library_row(a);

    mu_layout_row(ui, 2, (int[]){ 330, -1 }, -1);
    mu_begin_panel(ui, "sfxrows");
    mu_layout_row(ui, 4, (int[]){ 40, 90, 90, 90 }, 0);
    mu_label(ui, "#"); mu_label(ui, "AUDC"); mu_label(ui, "AUDF"); mu_label(ui, "AUDV");
    for (int i = 0; i < a->nsfx; i++) {
        char n[8];
        snprintf(n, sizeof n, "%d", i);
        mu_label(ui, n);
        if (num8(&a->sfx[i][0], 0, 15)) a->dirty = 1;
        if (num8(&a->sfx[i][1], 0, 31)) a->dirty = 1;
        if (num8(&a->sfx[i][2], 0, 15)) a->dirty = 1;
    }
    mu_end_panel(ui);

    mu_layout_begin_column(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 200);
    mu_Rect r = mu_layout_next(ui);
    mu_draw_rect(ui, r, mu_color(16, 16, 20, 255));
    int bw = a->nsfx ? r.w / a->nsfx : r.w;
    if (bw > 24) bw = 24;
    for (int i = 0; i < a->nsfx; i++) {
        int vh = a->sfx[i][2] * (r.h - 10) / 15, fh = (31 - a->sfx[i][1]) * (r.h - 10) / 31;
        mu_draw_rect(ui, mu_rect(r.x + i * bw + 1, r.y + r.h - vh, bw - 2, vh), mu_color(90, 160, 230, 255));
        mu_draw_rect(ui, mu_rect(r.x + i * bw + 1, r.y + r.h - fh - 2, bw - 2, 3), mu_color(240, 180, 60, 255));
    }
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "blue: volume   orange: pitch (higher = lower AUDF)");
    mu_label(ui, "AUDC 4/5 pure, 12/13 pure low, 6 bass, 8 noise, 1/2/3/7/9/15 buzz");
    mu_layout_end_column(ui);
}

/* ---- song ---------------------------------------------------------------------------- */
static void note_text(int n, char *out)
{
    static const char *names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (!n) strcpy(out, "-"); else sprintf(out, "%s%d", names[n % 12], n / 12 - 1);
}

static void event_list(asset *a, const char *title, event *ev, int *n)
{
    static char edit[2][MAX_EVENTS][8];
    int v = !strcmp(title, "Bass");
    mu_layout_row(ui, 3, (int[]){ 70, 60, 60 }, 0);
    mu_label(ui, title);
    if (mu_button(ui, "+") && *n < MAX_EVENTS) { ev[*n] = *n ? ev[*n - 1] : (event){ 60, 8 }; (*n)++; a->dirty = 1; }
    if (mu_button(ui, "-") && *n > 0) { (*n)--; a->dirty = 1; }
    mu_layout_row(ui, 2, (int[]){ 70, 90 }, 0);
    for (int i = 0; i < *n; i++) {
        char cur[8];
        note_text(ev[i].note, cur);
        if (!(ui->focus == mu_get_id(ui, &edit[v][i], sizeof(void *)))) strcpy(edit[v][i], cur);
        mu_push_id(ui, &edit[v][i], sizeof(void *));
        if (mu_textbox(ui, edit[v][i], 8) & MU_RES_CHANGE) {
            int nn = note_from_name(edit[v][i]);
            if (nn >= 0) { ev[i].note = (uint8_t)nn; a->dirty = 1; }
        }
        mu_pop_id(ui);
        if (num8(&ev[i].frames, 1, 255)) a->dirty = 1;
    }
}

static void transpose(asset *a, event *ev, int n, int by)
{
    for (int i = 0; i < n; i++)
        if (ev[i].note) {
            int t = ev[i].note + by;
            if (t >= 1 && t <= 127) ev[i].note = (uint8_t)t;
        }
    a->dirty = 1;
}

void edit_song(asset *a)
{
    static char env[160], order[400], midi[256];
    library_row(a);
    pattern *p = &a->pat[a->pat_sel < a->npat ? a->pat_sel : 0];
    mu_layout_row(ui, 7, (int[]){ 70, 70, 60, 80, 70, 70, -1 }, 0);
    if (mu_button(ui, "Play")) snd_play_song(a);
    if (mu_button(ui, "Stop")) snd_stop();
    mu_label(ui, "Volume");
    if (num(&a->volume, 0, 15, 1)) a->dirty = 1;
    if (mu_checkbox(ui, "Loop", &a->loop)) a->dirty = 1;
    mu_label(ui, "Envelope");
    if (!(ui->focus == mu_get_id(ui, env, sizeof(void *)))) {
        int q = 0;
        env[0] = 0;
        for (int i = 0; i < a->nenv; i++) q += snprintf(env + q, sizeof env - (size_t)q, "%s%d", i ? " " : "", a->env[i]);
    }
    mu_push_id(ui, env, sizeof(void *));
    if (mu_textbox(ui, env, sizeof env) & MU_RES_CHANGE) {
        char *s = env, *e;
        a->nenv = 0;
        while (a->nenv < 32) {
            long v = strtol(s, &e, 0);
            if (e == s) break;
            a->env[a->nenv++] = (uint8_t)(v & 15);
            s = e;
        }
        a->dirty = 1;
    }
    mu_pop_id(ui);

    /* patterns and the order they play in */
    mu_layout_row(ui, MAX_PATTERNS + 3, (int[]){ 70, 40, 40, 40, 40, 40, 40, 40, 40, 70, 70 }, 0);
    mu_label(ui, "Patterns");
    for (int i = 0; i < MAX_PATTERNS; i++) {
        if (i >= a->npat) { mu_label(ui, ""); continue; }
        char lbl[16];
        snprintf(lbl, sizeof lbl, i == a->pat_sel ? "[%s]" : "%s", a->pat[i].name);
        mu_push_id(ui, &i, sizeof i);
        if (mu_button(ui, lbl)) a->pat_sel = i;
        mu_pop_id(ui);
    }
    if (mu_button(ui, "+ new") && a->npat < MAX_PATTERNS) {
        pattern *np = &a->pat[a->npat];
        *np = *p;
        snprintf(np->name, sizeof np->name, "%c", 'A' + a->npat);
        a->pat_sel = a->npat++;
        a->dirty = 1;
    }
    if (mu_button(ui, "- del") && a->npat > 1) {
        memmove(&a->pat[a->pat_sel], &a->pat[a->pat_sel + 1], sizeof(pattern) * (size_t)(a->npat - a->pat_sel - 1));
        a->npat--;
        if (a->pat_sel >= a->npat) a->pat_sel = a->npat - 1;
        a->dirty = 1;
    }
    mu_layout_row(ui, 2, (int[]){ 70, -1 }, 0);
    mu_label(ui, "Order");
    if (!(ui->focus == mu_get_id(ui, order, sizeof(void *)))) {
        int q = 0;
        order[0] = 0;
        for (int i = 0; i < a->norder; i++) q += snprintf(order + q, sizeof order - (size_t)q, "%s%s", i ? " " : "", a->order[i]);
    }
    mu_push_id(ui, order, sizeof(void *));
    if (mu_textbox(ui, order, sizeof order) & MU_RES_CHANGE) {
        char tmp[400], *tok;
        snprintf(tmp, sizeof tmp, "%s", order);
        a->norder = 0;
        for (tok = strtok(tmp, " ,"); tok && a->norder < MAX_ORDER; tok = strtok(NULL, " ,"))
            snprintf(a->order[a->norder++], sizeof a->order[0], "%s", tok);
        a->dirty = 1;
    }
    mu_pop_id(ui);

    mu_layout_row(ui, 10, (int[]){ 70, 45, 45, 45, 45, 50, 45, 45, 45, 45 }, 0);
    mu_label(ui, "Melody");
    if (mu_button(ui, "-12")) transpose(a, p->mel, p->nmel, -12);
    if (mu_button(ui, "-1")) transpose(a, p->mel, p->nmel, -1);
    if (mu_button(ui, "+1")) transpose(a, p->mel, p->nmel, 1);
    if (mu_button(ui, "+12")) transpose(a, p->mel, p->nmel, 12);
    mu_label(ui, "Bass");
    mu_push_id(ui, "bass", 4);
    if (mu_button(ui, "-12")) transpose(a, p->bass, p->nbass, -12);
    if (mu_button(ui, "-1")) transpose(a, p->bass, p->nbass, -1);
    if (mu_button(ui, "+1")) transpose(a, p->bass, p->nbass, 1);
    if (mu_button(ui, "+12")) transpose(a, p->bass, p->nbass, 12);
    mu_pop_id(ui);
    import_row(a, "MIDI", midi, sizeof midi, import_song_midi);

    mu_layout_row(ui, 2, (int[]){ 200, 200 }, -1);
    mu_begin_panel(ui, "melody");
    event_list(a, "Melody", p->mel, &p->nmel);
    mu_end_panel(ui);
    mu_begin_panel(ui, "bass");
    event_list(a, "Bass", p->bass, &p->nbass);
    mu_end_panel(ui);
}

/* ---- AtariVox phrase -------------------------------------------------------------------- */
void edit_phrase(asset *a)
{
    char buf[64];
    mu_layout_row(ui, 3, (int[]){ 60, -160, 150 }, 0);
    mu_label(ui, "Text");
    if (mu_textbox(ui, a->text, sizeof a->text) & MU_RES_CHANGE) a->dirty = 1;
    if (mu_button(ui, "Convert text")) { a->ncodes = speech_from_text(a->text, a->codes, MAX_CODES); a->dirty = 1; }

    /* digital speech for consoles without an AtariVox */
    mu_layout_row(ui, 5, (int[]){ 60, -260, 50, 80, 110 }, 0);
    mu_label(ui, "WAV");
    if (mu_textbox(ui, a->wav, sizeof a->wav) & MU_RES_CHANGE) a->dirty = 1;
    mu_label(ui, "Hz");
    if (num(&a->rate, 2000, 15000, 100)) a->dirty = 1;
    if (mu_button(ui, "Play sample") && a->wav[0]) {
        char path[1400], err[256];
        uint8_t *d;
        size_t n;
        snprintf(path, sizeof path, "%s/%s", project_dir, a->wav);
        if (voice_encode(path, a->rate, &d, &n, err, sizeof err)) set_status("%s", err);
        else { snd_play_pcm(d, n, a->rate); set_status("%zu bytes of ROM, %.2f s", n, n * 2.0 / a->rate); free(d); }
    }

    int ms = 0;
    for (int i = 0; i < a->ncodes; i++) ms += a->codes[i] >= 128 ? 90 : a->codes[i] == 1 ? 100 : a->codes[i] == 2 ? 200 : a->codes[i] == 3 ? 700 : 30;
    snprintf(buf, sizeof buf, "%d codes, about %.1f s of speech", a->ncodes, ms / 1000.0);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, buf);
    mu_label(ui, "Phrase (click a code to remove it):");
    mu_layout_row(ui, 1, (int[]){ -1 }, 110);
    mu_begin_panel(ui, "codes");
    mu_layout_row(ui, 12, (int[]){ 54, 54, 54, 54, 54, 54, 54, 54, 54, 54, 54, 54 }, 0);
    for (int i = 0; i < a->ncodes; i++) {
        const char *nm = speech_name(a->codes[i]);
        mu_push_id(ui, &i, sizeof i);
        if (mu_button(ui, nm ? nm : "?")) {
            memmove(a->codes + i, a->codes + i + 1, (size_t)(a->ncodes - i - 1));
            a->ncodes--;
            a->dirty = 1;
        }
        mu_pop_id(ui);
    }
    mu_end_panel(ui);
    mu_layout_row(ui, 1, (int[]){ -1 }, 0);
    mu_label(ui, "Allophones (click to append; each shows an example word):");
    mu_layout_row(ui, 1, (int[]){ -1 }, -1);
    mu_begin_panel(ui, "palette");
    mu_layout_row(ui, 6, (int[]){ 120, 120, 120, 120, 120, 120 }, 0);
    for (int i = 0; i < spj_count; i++) {
        char lbl[48];
        snprintf(lbl, sizeof lbl, "%s %s", spj_table[i].name, spj_table[i].code >= 128 ? spj_table[i].example : "");
        if (mu_button(ui, lbl) && a->ncodes < MAX_CODES) { a->codes[a->ncodes++] = spj_table[i].code; a->dirty = 1; }
    }
    mu_end_panel(ui);
}
