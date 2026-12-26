/*
 * a26_core.c - ARM entry point, frame dispatch, input, playfield, sprites
 * and the band allocator that feeds the 6507 kernel.
 *
 * Display build, every VBLANK after on_vblank():
 *   1. Sprites, 48-pixel text lines and missile/ball draws are taken in y
 *      order and packed into bands (alloc_items): two sprite slots per band,
 *      a text line per band, one missile or ball moved per band header.
 *      What does not fit sits out this frame, and comes first in the next
 *      one (flicker instead of loss). This is the Space
 *      Hive display list made general: BAND, BAND3 and TEXT segments.
 *   2. layout() stretches the bands over the kernel lines.
 *   3. Sprites, playfield and missile enables are written into the
 *      datastreams in body-line order (header lines fetch nothing).
 *
 * Cost: about 25 instructions per body line plus a few hundred per band and
 * per sprite. No division, no byte-wise memset on the big buffers.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"
#include "defines_cdfj.h"

uint32_t a26_frame;
static int state, state_start;
static uint8_t in_swcha, in_inpt4, in_inpt5, in_swchb;
static uint8_t prev_inpt4, prev_inpt5, prev_swchb;
static uint8_t colubk, colupf, ctrlpf, pf0, mcol[2];

static uint8_t keys_now[2], keys_prev[2];
static uint8_t pad_value[2];
static int last_nf;                    /* bands of the frame on screen */

/* Playfield grid in screen space, kept in display data to save ARM RAM.
 * Symmetric: PF1 and PF2 bytes per scanline. Asymmetric: the six register
 * bytes PF0 PF1 PF2 (left) PF0 PF1 PF2 (right) per pair of scanlines. */
#if A26_ASYM
#define grid (RAM + DD_a26_grid)
#else
#define pfa (RAM + DD_a26_pfa)
#define pfb (RAM + DD_a26_pfb)
#endif

typedef struct {
    const a26_gfx *g;
    int16_t x, y;
    uint8_t frame, nusiz, refp, color, prio, solid;
} sprite_t;

static sprite_t spr[A26_MAX_SPRITES];
static int nspr;

/* 48-pixel text lines (Space Hive TEXT segment) */
typedef struct { int16_t y; uint8_t lines, color, scale; char s[6]; const a26_logo *logo; } text_t;
static text_t txt[A26_MAX_TEXT48];
static int ntxt, tbytes;

/* missile and ball draws: several per object, each object can be moved to a
 * new x at the start of a band (Space Hive BAND3) */
typedef struct { int16_t x, y, h; uint8_t obj, ok, prio; } mdraw_t;
static mdraw_t md[A26_MAX_MISSILE_DRAWS];
static int nmd;

/* Frames since each sprite and each missile draw was left out: who waited last
 * has the highest priority, so they take turns whatever their number is. */
static uint8_t spr_ago[A26_MAX_SPRITES], md_ago[A26_MAX_MISSILE_DRAWS];

enum { IT_SPRITE, IT_TEXT, IT_MISSILE };
typedef struct { int16_t y; uint8_t kind, idx; } __attribute__((aligned(4))) item_t;     /* copied as a word */
static item_t items[A26_MAX_SPRITES + A26_MAX_TEXT48 + A26_MAX_MISSILE_DRAWS];

typedef struct {
    int16_t top, bottom;           /* body rows [top, bottom) */
    int16_t c;                     /* first stream row of the body */
    uint8_t mx;                    /* x of the repositioned object */
    uint8_t pos[3];                /* M0, M1, BL x during the band */
    int8_t slot[2], text, mobj;
    uint8_t used;                  /* objects drawn here at their current x */
    int8_t mdraw;                  /* draw that moved the object */
    uint8_t muse;                  /* draws of the moved object in this band */
    uint8_t mprev;                 /* its x before the move */
} __attribute__((aligned(4))) band_t;

static band_t band[A26_MAX_BANDS];
/* the laid-out list lives in display data (word aligned) to save ARM RAM */
_Static_assert(sizeof(band_t) <= 20, "band_t must fit a26_bandwork");
#define fin ((band_t *)(((uintptr_t)RAM + DD_a26_bandwork + 3) & ~(uintptr_t)3))
static int16_t vb_x[3];

#if A26_MISSILES
/* pixel reached by the beam when ENAM0, ENAM1, ENABL are written */
static const uint8_t lag_x[3] = { 46, 61, 76 };
#endif

/* ---- weak callbacks ---------------------------------------------------- */
__attribute__((weak)) void on_init(void) {}
#ifdef A26_HAS_SCENES
__attribute__((weak)) void on_vblank(void) { scene_run(); }   /* a game without code */
#else
__attribute__((weak)) void on_vblank(void) {}
#endif
__attribute__((weak)) void on_overscan(void) {}

/* ---- state machine ----------------------------------------------------- */
void state_go(int s) { state = s; state_start = (int)a26_frame; }
int state_now(void) { return state; }
uint32_t state_frames(void) { return a26_frame - (uint32_t)state_start; }

/* ---- input ------------------------------------------------------------- */
static uint8_t joy_bits(int p) { return p ? (uint8_t)(in_swcha << 4) : in_swcha; }
int joy_right(int p) { return !(joy_bits(p) & 0x80); }
int joy_left(int p)  { return !(joy_bits(p) & 0x40); }
int joy_down(int p)  { return !(joy_bits(p) & 0x20); }
int joy_up(int p)    { return !(joy_bits(p) & 0x10); }
int fire(int p) { return !((p ? in_inpt5 : in_inpt4) & 0x80); }
int fire_pressed(int p)
{
    uint8_t now = p ? in_inpt5 : in_inpt4, was = p ? prev_inpt5 : prev_inpt4;
    return !(now & 0x80) && (was & 0x80);
}
int switch_reset(void)  { return !(in_swchb & 0x01) && (prev_swchb & 0x01); }
int switch_select(void) { return !(in_swchb & 0x02) && (prev_swchb & 0x02); }
int switch_bw(void)     { return !(in_swchb & 0x08); }
int difficulty(int p)   { return (in_swchb & (p ? 0x80 : 0x40)) != 0; }

/* ---- colors and playfield ---------------------------------------------- */
void set_background(uint8_t c) { colubk = c; }
void set_pf_color(uint8_t c) { colupf = c; }
void pf_mode(int mode, int ball) { ctrlpf = (uint8_t)((mode & 7) | ((ball & 3) << 4)); }
void pf0_set(uint8_t bits) { pf0 = bits; }
void missile_color(int m, uint8_t c) { mcol[m & 1] = c; }

/* ---- per-line colors (line_colors option) ------------------------------ */
#if A26_LINE_COLORS
#define lpf (RAM + DD_a26_lpf)
#define lbk (RAM + DD_a26_lbk)
void line_bg(int row, uint8_t c) { if ((unsigned)row < A26_ROWS) lbk[row] = c; }
void line_pf_color(int row, uint8_t c) { if ((unsigned)row < A26_ROWS) lpf[row] = c; }
void line_colors_fill(int row, int n, uint8_t bg, uint8_t pf)
{
    for (; n > 0; n--, row++)
        if ((unsigned)row < A26_ROWS) { lbk[row] = bg; lpf[row] = pf; }
}
#else
void line_bg(int row, uint8_t c) { (void)row; colubk = c; }
void line_pf_color(int row, uint8_t c) { (void)row; colupf = c; }
void line_colors_fill(int row, int n, uint8_t bg, uint8_t pf) { (void)row; (void)n; colubk = bg; colupf = pf; }
#endif

/* bit-reversed bytes: PF2 shows its bit 0 first */
#define RV(b) ((((b) & 1) << 7) | (((b) & 2) << 5) | (((b) & 4) << 3) | (((b) & 8) << 1) | \
               (((b) & 16) >> 1) | (((b) & 32) >> 3) | (((b) & 64) >> 5) | (((b) & 128) >> 7))
#define RV4(b) RV(b), RV(b + 1), RV(b + 2), RV(b + 3)
#define RV16(b) RV4(b), RV4(b + 4), RV4(b + 8), RV4(b + 12)
#define RV64(b) RV16(b), RV16(b + 16), RV16(b + 32), RV16(b + 48)
static const uint8_t rev8[256] = { RV64(0), RV64(64), RV64(128), RV64(192) };

#if A26_ASYM
/* ---- asymmetric playfield: 40 columns ---------------------------------- */
void pf_clear(void) { mem_set32(grid, 0, A26_GRID_ROWS * 6); }

/* column -> register byte and bit: PF0 shows bits 4-7, PF1 bits 7-0,
 * PF2 bits 0-7, left half then right half */
static uint8_t *pf_cell(int col, int row, uint8_t *mask)
{
    int half, c;
    if ((unsigned)col > 39 || (unsigned)row >= A26_ROWS) return 0;
    half = col >= 20 ? 3 : 0;
    c = col - (half ? 20 : 0);
    uint8_t *g = grid + (row >> 1) * 6 + half;
    if (c < 4) { *mask = (uint8_t)(0x10 << c); return g; }
    if (c < 12) { *mask = (uint8_t)(0x80 >> (c - 4)); return g + 1; }
    *mask = (uint8_t)(1 << (c - 12));
    return g + 2;
}

void pf_rows40(int row, int n, const uint8_t bits[5])
{
    /* the six register bytes of the row (PF0 shows bits 4-7, PF1 bits 7-0,
     * PF2 bits 0-7), then copied to each pair of lines */
    uint32_t b0 = bits[0], b1 = bits[1], b2 = bits[2];
    uint32_t g0 = (uint32_t)rev8[b0] << 4, g1 = b0 << 4 | b1 >> 4, g2 = rev8[(uint8_t)(b1 << 4 | b2 >> 4)];
    uint32_t g3 = (uint32_t)rev8[(uint8_t)(b2 << 4)] << 4, g4 = bits[3], g5 = rev8[bits[4]];
    if (row < 0) { n += row; row = 0; }
    uint8_t *d = grid + (row >> 1) * 6, *end = grid + A26_GRID_ROWS * 6;
    for (; n > 0 && d < end; d += 6, n -= 2) {
        d[0] = (uint8_t)g0; d[1] = (uint8_t)g1; d[2] = (uint8_t)g2;
        d[3] = (uint8_t)g3; d[4] = (uint8_t)g4; d[5] = (uint8_t)g5;
    }
}

__attribute__((optimize("O2")))         /* once per column that a level scrolls */
void pf_view40(const uint8_t *map, int bytes, int rows, int row_height, int y, int col)
{
    int shift = col & 7;
    uint8_t *d = grid + (y >> 1) * 6, *end = grid + A26_GRID_ROWS * 6;
    map += col >> 3;
    for (; rows > 0; rows--, map += bytes) {
        /* the 40 bits: 32 in a, 8 in b; the last byte is not read when it is not needed */
        uint32_t a = (uint32_t)map[0] << 24 | (uint32_t)map[1] << 16 | (uint32_t)map[2] << 8 | map[3], b = (uint32_t)map[4] << 8;
        if (shift) { b |= map[5]; a = a << shift | b >> (16 - shift); b <<= shift; }
        uint32_t g0 = (uint32_t)rev8[a >> 24] << 4, g1 = a >> 20, g2 = rev8[(uint8_t)(a >> 12)];
        uint32_t g3 = (uint32_t)rev8[(uint8_t)(a >> 8) << 4 & 0xFF] << 4, g4 = a, g5 = rev8[(uint8_t)(b >> 8)];
        for (int n = row_height; n > 0 && d < end; n -= 2, d += 6) {
            d[0] = (uint8_t)g0; d[1] = (uint8_t)g1; d[2] = (uint8_t)g2;
            d[3] = (uint8_t)g3; d[4] = (uint8_t)g4; d[5] = (uint8_t)g5;
        }
    }
}

void pf_load40(const uint8_t *map, int rows, int row_height, int y)
{
    for (int r = 0; r < rows; r++, y += row_height) pf_rows40(y, row_height, map + r * 5);
}

/* 16-column calls draw the same pattern on both halves (PF1 PF2 columns) */
void a26_pf_apply(int row, uint16_t mask, uint16_t value)
{
    for (int col = 0; col < 16; col++) {
        if (!(mask & (0x8000 >> col))) continue;
        int on = value & (0x8000 >> col);
        for (int h = 4; h <= 24; h += 20) {
            uint8_t m, *p = pf_cell(h + col, row, &m);
            if (p) *p = on ? (uint8_t)(*p | m) : (uint8_t)(*p & ~m);
        }
    }
}

void pf_rows(int row, int n, uint16_t mask)
{
    for (; n > 0; n -= 2, row += 2) a26_pf_apply(row, 0xFFFF, mask);
}

void pf_scroll(int dy)
{
    int r, d = dy >> 1, n = A26_GRID_ROWS;
    if (d > 0) {
        for (r = n - 1; r >= d; r--) mem_copy32(grid + r * 6, grid + (r - d) * 6, 6);
        mem_set32(grid, 0, d * 6 < n * 6 ? d * 6 : n * 6);
    } else if (d < 0) {
        d = -d;
        for (r = 0; r + d < n; r++) mem_copy32(grid + r * 6, grid + (r + d) * 6, 6);
        if (d < n) mem_set32(grid + (n - d) * 6, 0, d * 6);
    }
}
#else
void pf_view40(const uint8_t *map, int bytes, int rows, int row_height, int y, int col) { (void)map; (void)bytes; (void)rows; (void)row_height; (void)y; (void)col; }
void pf_rows40(int row, int n, const uint8_t bits[5]) { (void)row; (void)n; (void)bits; }
void pf_load40(const uint8_t *map, int rows, int row_height, int y) { (void)map; (void)rows; (void)row_height; (void)y; }

void pf_clear(void)
{
    mem_set32(pfa, 0, A26_ROWS);
    mem_set32(pfb, 0, A26_ROWS);
}

/* column 0..7 -> PF1 bit 7..0, column 8..15 -> PF2 bit 0..7 */
static uint8_t *pf_cell(int col, int row, uint8_t *mask)
{
    if ((unsigned)col > 15 || (unsigned)row >= A26_ROWS) return 0;
    if (col < 8) { *mask = (uint8_t)(0x80 >> col); return &pfa[row]; }
    *mask = (uint8_t)(1 << (col - 8));
    return &pfb[row];
}

#endif

void pf_set(int col, int row) { uint8_t m; uint8_t *p = pf_cell(col, row, &m); if (p) *p |= m; }
void pf_reset(int col, int row) { uint8_t m; uint8_t *p = pf_cell(col, row, &m); if (p) *p &= (uint8_t)~m; }
int pf_get(int col, int row) { uint8_t m; uint8_t *p = pf_cell(col, row, &m); return p && (*p & m); }

int pf_hit(int x, int y)
{
    if ((unsigned)x > 159 || (unsigned)y >= A26_ROWS) return 0;
#if A26_ASYM
    return pf_get(x >> 2, y);
#else
    if (x >= 80) x = (ctrlpf & PF_REFLECT) ? 159 - x : x - 80;
    if (x < 16) return (pf0 >> (4 + (x >> 2))) & 1;
    int c = (x - 16) >> 2;                  /* PF1 bits 7..0, then PF2 bits 0..7 */
    return c < 8 ? (pfa[y] >> (7 - c)) & 1 : (pfb[y] >> (c - 8)) & 1;
#endif
}

int pf_hit_box(int x, int y, int w, int h)
{
    int ys[3] = { y, y + (h >> 1), y + h - 1 };
    for (int k = 0; k < 3; k++) {
        for (int i = 0; i < w; i += 4) if (pf_hit(x + i, ys[k])) return 1;
        if (pf_hit(x + w - 1, ys[k])) return 1;
    }
    return 0;
}

#if !A26_ASYM

/* Sets the columns selected by mask (bit 15 = column 0) of one row. */
void a26_pf_apply(int row, uint16_t mask, uint16_t value)
{
    uint8_t ma = (uint8_t)(mask >> 8), mb = rev8[mask & 0xFF];
    if ((unsigned)row >= A26_ROWS) return;
    pfa[row] = (uint8_t)((pfa[row] & ~ma) | ((value >> 8) & ma));
    pfb[row] = (uint8_t)((pfb[row] & ~mb) | (rev8[value & 0xFF] & mb));
}

void pf_rows(int row, int n, uint16_t mask)
{
    uint8_t a = (uint8_t)(mask >> 8), b = rev8[mask & 0xFF];
    if (row < 0) { n += row; row = 0; }
    if (n > A26_ROWS - row) n = A26_ROWS - row;
    if (n >= 8) {
        mem_set32(pfa + row, a * 0x01010101u, n);
        mem_set32(pfb + row, b * 0x01010101u, n);
        return;
    }
    for (; n > 0; n--, row++) { pfa[row] = a; pfb[row] = b; }
}

#endif

void pf_load(const uint16_t *map, int rows, int row_height, int y)
{
    for (int r = 0; r < rows; r++, y += row_height) pf_rows(y, row_height, map[r]);
}

#if !A26_ASYM
void pf_scroll(int dy)
{
    int r;
    if (dy > 0) {
        for (r = A26_ROWS - 1; r >= dy; r--) { pfa[r] = pfa[r - dy]; pfb[r] = pfb[r - dy]; }
        for (; r >= 0; r--) pfa[r] = pfb[r] = 0;
    } else if (dy < 0) {
        dy = -dy;
        for (r = 0; r + dy < A26_ROWS; r++) { pfa[r] = pfa[r + dy]; pfb[r] = pfb[r + dy]; }
        for (; r < A26_ROWS; r++) pfa[r] = pfb[r] = 0;
    }
}
#endif

/* ---- draw calls -------------------------------------------------------- */
int sprite_draw_gfx(const a26_gfx *g, int x, int y, int frame)
{
    sprite_t *s;
    if (nspr >= A26_MAX_SPRITES || !g) return -1;
    s = &spr[nspr];
    s->g = g; s->x = (int16_t)x; s->y = (int16_t)y;
    s->frame = (uint8_t)(frame < g->frames ? frame : 0);
    s->nusiz = g->nusiz; s->refp = 0; s->solid = 0;
    s->prio = (uint8_t)~spr_ago[nspr];
    return nspr++;
}

int sprite_draw(int id, int x, int y, int frame) { return sprite_draw_gfx(a26_sprites[id], x, y, frame); }
void sprite_flip(int h, int on) { if ((unsigned)h < (unsigned)nspr) spr[h].refp = on ? 8 : 0; }
void sprite_nusiz(int h, uint8_t v) { if ((unsigned)h < (unsigned)nspr) spr[h].nusiz = v; }
void sprite_color(int h, uint8_t c) { if ((unsigned)h < (unsigned)nspr) { spr[h].color = c; spr[h].solid = 1; } }

void missile_draw(int m, int x, int y, int h)
{
    mdraw_t *d;
    if ((unsigned)m > 2 || nmd >= A26_MAX_MISSILE_DRAWS || h <= 0) return;
    d = &md[nmd];
    d->obj = (uint8_t)m;
    d->x = (int16_t)(x < 0 ? 0 : x > 159 ? 159 : x);
    d->y = (int16_t)y;
    d->h = (int16_t)h;
    d->ok = 0;
    d->prio = (uint8_t)~md_ago[nmd];
    nmd++;
}

int text48_draw(int y, const char *s, uint8_t color, int scale)
{
    text_t *t;
    int i;
    if (scale < 1) scale = 1;
    if (ntxt >= A26_MAX_TEXT48 || tbytes + 30 * scale > A26_TEXT48_LINES * 7) return -1;
    tbytes += 30 * scale;
    t = &txt[ntxt];
    t->logo = 0;
    t->y = (int16_t)y;
    t->color = color;
    t->scale = (uint8_t)scale;
    t->lines = (uint8_t)(5 * scale);
    for (i = 0; i < 6 && s[i]; i++) t->s[i] = s[i];
    for (; i < 6; i++) t->s[i] = ' ';
    ntxt++;
    return 0;
}

int number48_draw(int y, uint32_t value, int digits, uint8_t color, int scale)
{
    static const uint32_t pow10[6] = { 100000, 10000, 1000, 100, 10, 1 };
    char s[7] = "      ";
    if (digits < 1) digits = 1;
    if (digits > 6) digits = 6;
    char *d = s + ((6 - digits) >> 1);
    for (int k = 0; k < 6; k++) {
        char c = '0';
        while (value >= pow10[k] && c < '9') { value -= pow10[k]; c++; }
        if (k >= 6 - digits) *d++ = c;
    }
    return text48_draw(y, s, color, scale);
}

int logo_draw(const a26_logo *l, int y)
{
    text_t *t;
    if (!l || ntxt >= A26_MAX_TEXT48 || tbytes + 7 * l->height > A26_TEXT48_LINES * 7) return -1;
    tbytes += 7 * l->height;
    t = &txt[ntxt++];
    t->y = (int16_t)y;
    t->logo = l;
    t->lines = l->height;
    t->color = l->colors[0];
    t->scale = 1;
    return 0;
}

/* ---- paddles and keyboard controller ----------------------------------- */
int paddle(int n) { return pad_value[n & 1]; }
int paddle_fire(int n) { return !(in_swcha & (n & 1 ? 0x40 : 0x80)); }

static int key_down(const uint8_t *k, int key)
{
    unsigned bits = (unsigned)k[1] << 8 | k[0];
    return (unsigned)key < 12 && !(bits >> (11 - key) & 1);
}
int keypad(int key) { return A26_KEYPAD && key_down(keys_now, key); }
int keypad_pressed(int key) { return A26_KEYPAD && key_down(keys_now, key) && !key_down(keys_prev, key); }
int keypad_get(void)
{
    for (int k = 0; k < 12; k++) if (keypad(k)) return k;
    return -1;
}

/* Paddle samples: one byte per body line (two interleaved with two
 * paddles), bit 7 set once the capacitor has charged. The first charged
 * line, mapped back to its screen row through the bands of that frame, is
 * the paddle value. */
static void read_paddles(void)
{
#if A26_PADDLES
    const uint8_t *smp = RAM + DD_a26_paddles;
    for (int p = 0; p < A26_PADDLES; p++) {
        int value = A26_ROWS - 1;
        for (int b = 0; b < last_nf && value == A26_ROWS - 1; b++) {
            const band_t *bd = &fin[b];
            if (bd->text >= 0) continue;
            for (int r = 0; r < bd->bottom - bd->top; r++)
                if (smp[(bd->c + r) * A26_PADDLES + p] & 0x80) { value = bd->top + r; break; }
        }
        pad_value[p] = (uint8_t)value;
    }
#endif
}

/* ---- horizontal positioning --------------------------------------------
 * A routine whose RESx write ends on cycle c0 + 5n puts the object at pixel
 * base + 15n (A26_POS_* in a26_internal.h, measured on the emulator). HMxx
 * then moves it -8..+7 pixels. Band lines allow n = 1..12 (a later RES
 * would push the next WSYNC past the end of the line), the VBLANK routine
 * for missiles and ball 1..13. */
static void place_n(int x, int base, int nmax, uint8_t *coarse, uint8_t *hm)
{
    int n, d, v;
    if (x < 0) x = 0;
    if (x > 159) x = 159;
    /* smallest n with base + 15n + 8 >= x; v * 4370 >> 16 == v / 15 for
     * 0 <= v < 1000 */
    v = x - base + 6;
    n = v > 0 ? (v * 4370) >> 16 : 0;
    if (n < 1) n = 1;
    if (n > nmax) n = nmax;
    d = x - (base + 15 * n);
    if (d < -7) d = -7;
    if (d > 8) d = 8;
    *coarse = (uint8_t)n;
    *hm = (uint8_t)(((-d) & 0x0F) << 4);
}

/* ---- band allocation ----------------------------------------------------
 * Items (sprites, text lines, missile/ball draws) are taken in y order.
 *   sprite   joins the current band if a slot is free, else starts a new
 *            band 4 lines below the lowest sprite (blank line + header);
 *            with both slots taken the two highest priorities stay
 *   text     always has a band of its own
 *   missile  drawn where its object already is; otherwise the object is
 *            moved in the header of a band (one object per band, one more
 *            header line), either a new band or the current one when no
 *            earlier draw of that object is in it
 * What was left out most recently has the highest priority: turns. */
#define HEADER(b)  ((b)->text >= 0 ? 3 : (b)->mobj >= 0 ? 4 : 3)

static int sprite_bottom(const sprite_t *s) { return s->y + s->g->height; }

static band_t *new_band(int *nb, int top)
{
    band_t *b;
    if (*nb >= A26_MAX_BANDS) return 0;
    b = &band[(*nb)++];
    b->top = b->bottom = (int16_t)top;
    b->slot[0] = b->slot[1] = -1;
    b->text = b->mobj = b->mdraw = -1;
    b->used = b->muse = 0;
    return b;
}

static int alloc_items(void)
{
    int ni = 0, nb = 0, i, j;
    int16_t cur[3];
    for (i = 0; i < nspr; i++) items[ni++] = (item_t){ spr[i].y, IT_SPRITE, (uint8_t)i };
    for (i = 0; i < ntxt; i++) items[ni++] = (item_t){ txt[i].y, IT_TEXT, (uint8_t)i };
    for (i = 0; i < nmd; i++) items[ni++] = (item_t){ md[i].y, IT_MISSILE, (uint8_t)i };
    for (i = 1; i < ni; i++) {
        item_t k = items[i];
        for (j = i; j > 0 && items[j - 1].y > k.y; j--) items[j] = items[j - 1];
        items[j] = k;
    }
    /* VBLANK puts each object where its topmost draw wants it */
    cur[0] = cur[1] = cur[2] = -1;
    for (i = 0; i < ni; i++)
        if (items[i].kind == IT_MISSILE && cur[md[items[i].idx].obj] < 0)
            cur[md[items[i].idx].obj] = md[items[i].idx].x;
    for (i = 0; i < 3; i++) vb_x[i] = cur[i] < 0 ? 0 : cur[i];

    for (i = 0; i < ni; i++) {
        band_t *b = nb ? &band[nb - 1] : 0;
        if (items[i].kind == IT_SPRITE) {
            sprite_t *s = &spr[items[i].idx];
            if (s->y < 3) s->y = 3;
            if (sprite_bottom(s) > A26_ROWS - 1) s->y = (int16_t)(A26_ROWS - 1 - s->g->height);
            if (!b || s->y >= b->bottom + 4) {
                /* the band starts at the sprite: layout() stretches the
                 * previous band down, and the gap stays usable for a
                 * missile line */
                if (!(b = new_band(&nb, s->y))) continue;
                b->slot[0] = (int8_t)items[i].idx;
                b->bottom = (int16_t)sprite_bottom(s);
            } else if (b->text >= 0) {
                continue;                         /* covered by a text line */
            } else if (b->slot[1] < 0 && b->slot[0] >= 0) {
                b->slot[1] = (int8_t)items[i].idx;
                if (sprite_bottom(s) > b->bottom) b->bottom = (int16_t)sprite_bottom(s);
            } else if (b->slot[0] < 0) {
                b->slot[0] = (int8_t)items[i].idx;
                if (sprite_bottom(s) > b->bottom) b->bottom = (int16_t)sprite_bottom(s);
            } else {
                int lo = spr[b->slot[0]].prio < spr[b->slot[1]].prio ? 0 : 1;
                if (spr[b->slot[lo]].prio >= s->prio) continue;
                b->slot[lo] = (int8_t)items[i].idx;
                int b0 = sprite_bottom(&spr[b->slot[0]]), b1 = sprite_bottom(&spr[b->slot[1]]);
                if ((b0 > b1 ? b0 : b1) > b->bottom) b->bottom = (int16_t)(b0 > b1 ? b0 : b1);
            }
        } else if (items[i].kind == IT_TEXT) {
            text_t *t = &txt[items[i].idx];
            int top = t->y, min = b ? b->bottom + 4 : 3;
            if (top < min) top = min;
            if (top + t->lines > A26_ROWS - 5) top = A26_ROWS - 5 - t->lines;
            if (top < min) continue;              /* no room left */
            if (!(b = new_band(&nb, top))) continue;
            b->text = (int8_t)items[i].idx;
            b->bottom = (int16_t)(top + t->lines);
        } else {
            mdraw_t *d = &md[items[i].idx];
            int o = d->obj;
            if (cur[o] == d->x) {
                d->ok = 1;
                if (b && d->y >= b->top) {
                    b->used |= (uint8_t)(1 << o);
                    if (b->mobj == o) b->muse++;
                }
                continue;
            }
            if (!b) continue;
            if (d->y >= b->bottom + 5) {
                if (!(b = new_band(&nb, d->y))) continue;
            } else if (nb > 1 && b->text < 0 && b->mobj >= 0 && b->mdraw >= 0 && b->muse == 1 &&
                       md[b->mdraw].prio < d->prio && (b->mobj == o || !(b->used & (1 << o)))) {
                /* the band already moves an object for a draw with a lower
                 * priority: that draw sits out this frame (fair flicker) */
                mdraw_t *old = &md[b->mdraw];
                old->ok = 0;
                cur[old->obj] = b->mprev;
                b->used &= (uint8_t)~(1 << old->obj);
            } else if (!(nb > 1 && b->text < 0 && b->mobj < 0 && !(b->used & (1 << o)) &&
                         b->top >= band[nb - 2].bottom + 5)) {
                continue;
            }
            b->mobj = (int8_t)o;
            b->mx = (uint8_t)d->x;
            b->mprev = (uint8_t)cur[o];
            b->mdraw = (int8_t)items[i].idx;
            b->muse = 1;
            b->used |= (uint8_t)(1 << o);
            cur[o] = d->x;
            d->ok = 1;
        }
    }
    return nb;
}

static void take_turns(int nb)
{
    uint8_t seen[A26_MAX_SPRITES] = { 0 };
    for (int i = 0; i < nb; i++)
        for (int k = 0; k < 2; k++) if (band[i].slot[k] >= 0) seen[band[i].slot[k]] = 1;
    for (int i = 0; i < nspr; i++) spr_ago[i] = seen[i] ? (uint8_t)(spr_ago[i] < 250 ? spr_ago[i] + 1 : 250) : 0;
    for (int i = 0; i < nmd; i++) md_ago[i] = md[i].ok ? (uint8_t)(md_ago[i] < 250 ? md_ago[i] + 1 : 250) : 0;
}

/* The copies of a player (NUSIZ) are also copies of its missile. Below a
 * sprite with copies, does a missile fly over lines [from, to)? Then the
 * band ends with the sprite and an empty one, with NUSIZ 0, goes on. */
static int copied_missile(const band_t *b, int from, int to)
{
    for (int i = 0; i < nmd; i++) {
        const mdraw_t *d = &md[i];
        if (d->obj > 1 || !d->ok || d->y >= to || d->y + d->h <= from || b->slot[d->obj] < 0) continue;
        int n = spr[b->slot[d->obj]].nusiz & 7;
        if (n && n != 5 && n != 7) return 1;
    }
    return 0;
}

static int split(int nf, int cur, int to)
{
    band_t *last = &fin[nf - 1];
    if (last->text >= 0 || nf >= A26_MAX_BANDS - 2 || to - cur < 6 || !copied_missile(last, cur, to)) return nf;
    last->bottom = (int16_t)(cur + 1);
    fin[nf] = (band_t){ .top = (int16_t)(cur + 4), .bottom = (int16_t)to, .slot = { -1, -1 }, .text = -1, .mobj = -1 };
    return nf + 1;
}

/* Lays the bands out over the kernel lines: normal bands stretch, text bands
 * keep their size; empty bands fill gaps that nothing can absorb. Returns
 * the number of bands in fin[]. */
static int layout(int nb)
{
    int nf = 0, cur = 0, i;
    for (i = 0; i < nb && nf < A26_MAX_BANDS - 1; i++) {
        band_t b = band[i];
        int hdr = HEADER(&b);
        band_t *last = nf ? &fin[nf - 1] : 0;
        if (b.text >= 0) {
            int lines = b.bottom - b.top, start = b.top - 3;
            if (start < cur) start = cur;
            if (start > cur) {
                if (last && last->text < 0) last->bottom = (int16_t)start;
                else if (start - cur >= 4) {
                    band_t *f = &fin[nf++];
                    *f = (band_t){ .top = (int16_t)(cur + 3), .bottom = (int16_t)start,
                                   .slot = { -1, -1 }, .text = -1, .mobj = -1 };
                } else start = cur;
            }
            b.top = (int16_t)(start + 3);
            b.bottom = (int16_t)(b.top + lines);
            fin[nf++] = b;
            cur = b.bottom + 1;
        } else {
            if (!last || last->text >= 0) b.top = (int16_t)(cur + hdr);
            else {
                last->bottom = (int16_t)(b.top - hdr);
                nf = split(nf, cur, b.top - hdr);
            }
            fin[nf++] = b;
            cur = b.bottom;
        }
    }
    if (!nf || fin[nf - 1].text >= 0) {
        fin[nf] = (band_t){ .top = (int16_t)(cur + 3), .slot = { -1, -1 }, .text = -1, .mobj = -1 };
        nf++;
    }
    fin[nf - 1].bottom = A26_ROWS;
    nf = split(nf, cur, A26_ROWS);
    return nf;
}

__attribute__((optimize("O2"))) static void build_display(void)
{
    uint8_t *ram = RAM;
    uint8_t *g0 = ram + DD_a26_grp0, *g1 = ram + DD_a26_grp1;
    uint8_t *c0 = ram + DD_a26_col0, *c1 = ram + DD_a26_col1;
    uint8_t *p1 = ram + DD_a26_pf1, *p2 = ram + DD_a26_pf2;
    uint8_t *rec = ram + DD_a26_bands, *tx = ram + DD_a26_text48;
    int nb = alloc_items(), nf, b, k, r, c = 0;
    take_turns(nb);
    nf = layout(nb);
    uint8_t pos[3] = { (uint8_t)vb_x[0], (uint8_t)vb_x[1], (uint8_t)vb_x[2] };

    mem_set32(g0, 0, A26_ROWS);
    mem_set32(g1, 0, A26_ROWS);
    mem_set32(c0, mcol[0] * 0x01010101u, A26_ROWS);
    mem_set32(c1, mcol[1] * 0x01010101u, A26_ROWS);
#if A26_MISSILES
    uint8_t *e[3] = { ram + DD_a26_enam0, ram + DD_a26_enam1, ram + DD_a26_enabl };
    for (k = 0; k < 3; k++) mem_set32(e[k], 0, A26_ROWS);
#endif

    for (b = 0; b < nf; b++) {
        band_t *bd = &fin[b];
        int h = bd->bottom - bd->top;
        *rec++ = (uint8_t)h;
        if (bd->text >= 0) {
            const text_t *t = &txt[bd->text];
            static const uint8_t order[6] = { 0, 1, 2, 4, 5, 3 };
            *rec++ = t->logo ? 2 : 1;
            *rec++ = t->color;
            if (t->logo) {
                static const uint8_t lorder[6] = { 0, 1, 2, 4, 5, 3 };
                const a26_logo *l = t->logo;
                for (r = 0; r < l->height; r++) {
                    *tx++ = l->colors[r];
                    for (k = 0; k < 6; k++) *tx++ = l->gfx[r * 6 + lorder[k]];
                }
                continue;
            }
            /* a glyph column is two pixels wide */
            static const uint8_t wide[8] = { 0x00, 0x0C, 0x30, 0x3C, 0xC0, 0xCC, 0xF0, 0xFC };
            const uint8_t *gl[6];
            for (k = 0; k < 6; k++) gl[k] = a26_glyph(t->s[order[k]]);
            for (r = 0; r < 5; r++) {
                const uint8_t *row = tx;
                for (k = 0; k < 6; k++) *tx++ = wide[gl[k][r] & 7];
                for (int s = 1; s < t->scale; s++)
                    for (k = 0; k < 6; k++) *tx++ = row[k];
            }
            continue;
        }
        *rec++ = 0;
        for (k = 0; k < 2; k++) {
            sprite_t *s = bd->slot[k] >= 0 ? &spr[bd->slot[k]] : 0;
            rec[k] = s ? s->nusiz : 0;
            rec[2 + k] = s ? s->refp : 0;
            place_n(s ? s->x : 0, A26_POS_BAND_P, 12, &rec[4 + 2 * k], &rec[5 + 2 * k]);
            if (!s) continue;
            uint8_t *gd = k ? g1 : g0, *cd = k ? c1 : c0;
            const uint8_t *src = s->g->gfx + s->frame * s->g->height;
            const uint8_t *col = s->g->colors + (s->g->color_frames > 1 ? s->frame * s->g->height : 0);
            int base = c + (s->y - bd->top), n = s->g->height;
            gd += base;
            cd += base;
            if (s->solid) {
                uint8_t v = s->color;
                for (r = 0; r < n; r++) { gd[r] = src[r]; cd[r] = v; }
            } else
                for (r = 0; r < n; r++) { gd[r] = src[r]; cd[r] = col[r]; }
        }
        rec += 8;
        if (bd->mobj >= 0) {
            *rec++ = (uint8_t)(bd->mobj + 2);
            place_n(bd->mx, A26_POS_BAND_M, 12, rec, rec + 1);
            rec += 2;
            pos[bd->mobj] = bd->mx;
        } else {
            *rec++ = 0;
        }
        bd->c = (int16_t)c;
        for (k = 0; k < 3; k++) bd->pos[k] = pos[k];
#if A26_ASYM
        {
            uint8_t *d0 = ram + DD_a26_pf0l, *d3 = ram + DD_a26_pf0r;
            uint8_t *d4 = ram + DD_a26_pf1r, *d5 = ram + DD_a26_pf2r;
            for (r = 0; r < h; r++) {
                const uint8_t *g = grid + ((bd->top + r) >> 1) * 6;
                d0[c + r] = g[0]; p1[c + r] = g[1]; p2[c + r] = g[2];
                d3[c + r] = g[3]; d4[c + r] = g[4]; d5[c + r] = g[5];
            }
        }
#else
        {
            const uint8_t *sa = pfa + bd->top, *sb = pfb + bd->top;
            uint8_t *da = p1 + c, *db = p2 + c;
            for (r = h; r >= 4; r -= 4, da += 4, db += 4, sa += 4, sb += 4) {
                da[0] = sa[0]; da[1] = sa[1]; da[2] = sa[2]; da[3] = sa[3];
                db[0] = sb[0]; db[1] = sb[1]; db[2] = sb[2]; db[3] = sb[3];
            }
            while (r-- > 0) { *da++ = *sa++; *db++ = *sb++; }
        }
#endif
#if A26_LINE_COLORS
        mem_copy32(ram + DD_a26_colpf + c, lpf + bd->top, h);
        mem_copy32(ram + DD_a26_colbk + c, lbk + bd->top, h);
#endif
        c += h;
    }
    *rec = 0;

#if A26_MISSILES
    for (int i = 0; i < nmd; i++) {
        const mdraw_t *d = &md[i];
        int o = d->obj;
        if (!d->ok) continue;
        /* enables written after the beam passed x show one line late:
         * start such objects one line earlier */
        int lag = d->x < lag_x[o];
        for (b = 0; b < nf; b++) {
            band_t *bd = &fin[b];
            int y0 = d->y - lag, y1 = d->y + d->h - lag;
            if (bd->bottom <= y0) continue;
            if (bd->top >= y1) break;               /* bands go down the screen */
            if (bd->text >= 0 || bd->pos[o] != d->x) continue;
            if (y0 < bd->top) y0 = bd->top;
            if (y1 > bd->bottom) y1 = bd->bottom;
            for (r = y0; r < y1; r++) e[o][bd->c + r - bd->top] = 2;
        }
    }
#endif

    for (k = 0; k < A26_DS_BANDS; k++) setPointer(k, 0);
    setPointer(A26_DS_GRP0, DD_a26_grp0);
    setPointer(A26_DS_GRP1, DD_a26_grp1);
    setPointer(A26_DS_COLUP0, DD_a26_col0);
    setPointer(A26_DS_PF1, DD_a26_pf1);
    setPointer(A26_DS_COLUP1, DD_a26_col1);
    setPointer(A26_DS_PF2, DD_a26_pf2);
#if A26_MISSILES
    setPointer(A26_DS_ENAM0, DD_a26_enam0);
    setPointer(A26_DS_ENAM1, DD_a26_enam1);
    setPointer(A26_DS_ENABL, DD_a26_enabl);
#endif
#if A26_LINE_COLORS
    setPointer(A26_DS_COLUPF, DD_a26_colpf);
    setPointer(A26_DS_COLUBK, DD_a26_colbk);
#endif
#if A26_ASYM
    setPointer(A26_DS_PF0L, DD_a26_pf0l);
    setPointer(A26_DS_PF0R, DD_a26_pf0r);
    setPointer(A26_DS_PF1R, DD_a26_pf1r);
    setPointer(A26_DS_PF2R, DD_a26_pf2r);
#endif
    setPointer(A26_DS_BANDS, DD_a26_bands);
    setPointer(A26_DS_TEXT48, DD_a26_text48);
    last_nf = nf;
    nspr = ntxt = nmd = tbytes = 0;
}

static void write_outputs(void)
{
    uint8_t *o = RAM + DD_a26_comm;
    o[A26_OUT_COLUBK] = colubk;
    o[A26_OUT_COLUPF] = colupf;
    o[A26_OUT_CTRLPF] = A26_ASYM ? (uint8_t)(ctrlpf & ~1) : ctrlpf;
    o[A26_OUT_PF0] = pf0;
    a26_sound_out(o + A26_OUT_AUDC0);
    a26_avox_out(o);
    place_n(vb_x[0], A26_POS_OBJ_M, 13, &o[A26_OUT_M0], &o[A26_OUT_M0 + 1]);
    place_n(vb_x[1], A26_POS_OBJ_M, 13, &o[A26_OUT_M1], &o[A26_OUT_M1 + 1]);
    place_n(vb_x[2], A26_POS_OBJ_BL, 13, &o[A26_OUT_BL], &o[A26_OUT_BL + 1]);
#if A26_PADDLES
    o[A26_OUT_PADPTR] = (uint8_t)(DD_a26_paddles >> 8);
    o[A26_OUT_PADPTR + 1] = (uint8_t)DD_a26_paddles;
#endif
    setPointer(A26_DS_COMM, DD_a26_comm + A26_OUT);
}

static void read_inputs(const uint8_t *in)
{
    prev_inpt4 = in_inpt4; prev_inpt5 = in_inpt5; prev_swchb = in_swchb;
    in_swcha = in[A26_IN_SWCHA];
    in_inpt4 = in[A26_IN_INPT4];
    in_inpt5 = in[A26_IN_INPT5];
    in_swchb = in[A26_IN_SWCHB];
    keys_prev[0] = keys_now[0]; keys_prev[1] = keys_now[1];
    keys_now[0] = in[A26_IN_KEYPAD]; keys_now[1] = in[A26_IN_KEYPAD + 1];
    a26_avox_in(in);
}

uint8_t *a26_user_ram(void) { return RAM + DD_a26_user; }

/* Open CDFJ identification block in the driver's flash (0x740):
 * "OCDJ", version, capabilities, free RAM start and size */
#define OCDJ_MAGIC 0x4A44434Fu

static const volatile uint32_t *ocdj_block(void)
{
    uintptr_t a = 0x740;
    __asm__("" : "+r"(a));     /* a real flash address, not an object */
    return (const volatile uint32_t *)a;
}

int a26_driver_version(void)
{
    const volatile uint32_t *OCDJ_ID = ocdj_block();
    return OCDJ_ID[0] == OCDJ_MAGIC ? (int)(OCDJ_ID[1] & 0xFFFF) : 0;
}

void *a26_extra_ram(int *size)
{
#if A26_DRIVER_OPEN
    const volatile uint32_t *OCDJ_ID = ocdj_block();
    if (OCDJ_ID[0] == OCDJ_MAGIC && (OCDJ_ID[1] >> 16 & 1)) {
        if (size) *size = (int)OCDJ_ID[3];
        return (void *)OCDJ_ID[2];
    }
#endif
    if (size) *size = 0;
    return 0;
}
void ds_point(int ds, int dd) { setPointer(ds, (unsigned)dd); }

int main(void)
{
    uint8_t *comm = RAM + DD_a26_comm;
    switch (comm[A26_IN_FN]) {
    case A26_FN_INIT:
        /* display RAM and datastream increments are random at power-up */
        mem_set32(RAM, 0, 4096);
        for (int i = 0; i <= 34; i++) setIncrement(i, 1, 0);
        in_inpt4 = in_inpt5 = 0x80;
        in_swchb = prev_swchb = 0xFF;
        keys_now[0] = keys_now[1] = keys_prev[0] = keys_prev[1] = 0xFF;
        a26_util_init();
        a26_avox_init();
        a26_voice_init();
        pf_clear();
        on_init();
        build_display();
        write_outputs();
        break;
    case A26_FN_VBLANK:
        read_inputs(comm);
        on_vblank();
        a26_sound_frame();
        build_display();
        write_outputs();
        break;
    case A26_FN_OVERSCAN:
        read_inputs(comm);
        read_paddles();
        on_overscan();
        a26_frame++;
        break;
    }
    return 0;
}
