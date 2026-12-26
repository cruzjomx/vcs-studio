/*
 * pftemplates.c - ready-made playfields and generators.
 *
 * Each template draws into a grid of 16 columns (PF1/PF2 of the left half,
 * the right half repeats or mirrors it) or 40 columns (asymmetric
 * playfield). Sizes are chosen for 8x8 sprites: corridors are 3 columns
 * (12 pixels) by 3 rows of 4 lines, walls 1 column by 1 row.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "pftemplates.h"

#define MAXW 41
#define MAXH 64

static const pft_info infos[] = {
    { "empty",     "nothing: draw your own", 4, 8 },
    { "border",    "a frame around the screen", 8, 21 },
    { "arena",     "frame with four pillars for cover", 8, 21 },
    { "rooms",     "four rooms joined by doors", 8, 21 },
    { "maze",      "random maze, corridors fit 8x8 sprites (seed)", 4, 41 },
    { "platforms", "ledges with gaps for a platform game", 8, 21 },
    { "ledges",    "random ledges, each one a jump above the last (seed)", 8, 21 },
    { "bricks",    "rows of bricks for a breakout game", 4, 42 },
    { "court",     "top and bottom walls, dashed center line (pong)", 4, 42 },
    { "road",      "road edges and lane marks for vertical scrolling", 8, 21 },
    { "cave",      "rough ceiling and floor (seed)", 8, 21 },
    { "city",      "skyline along the bottom (seed)", 8, 21 },
    { "hud",       "a bar for score and lives at the top", 8, 21 },
};

int pft_count(void) { return (int)(sizeof infos / sizeof infos[0]); }
const pft_info *pft_get(int i) { return i >= 0 && i < pft_count() ? &infos[i] : NULL; }
int pft_find(const char *name)
{
    for (int i = 0; i < pft_count(); i++) if (!strcmp(infos[i].name, name)) return i;
    return -1;
}

static unsigned rng;
static unsigned rnd(void) { rng = rng * 1103515245u + 12345u; return (rng >> 16) & 0x7FFF; }

static unsigned char g[MAXH][MAXW];
static int W, H;

static void set(int x, int y, int v) { if (x >= 0 && x < W && y >= 0 && y < H) g[y][x] = (unsigned char)v; }
static void hline(int y, int x0, int x1) { for (int x = x0; x <= x1; x++) set(x, y, 1); }
static void vline(int x, int y0, int y1) { for (int y = y0; y <= y1; y++) set(x, y, 1); }
static void rect(int x0, int y0, int x1, int y1) { for (int y = y0; y <= y1; y++) hline(y, x0, x1); }

/* Maze on a grid of cells cw x ch with 1-cell walls, depth-first. gw is
 * the generation width: 17 for the symmetric playfield, so the last cell
 * column touches the mirrored half (open across the center). */
static void maze(int gw, int cw, int ch, int ox)
{
    int ncx = (gw - 1) / (cw + 1), ncy = (H - 1) / (ch + 1);
    static unsigned char seen[16][16];
    static int stack[256][2];
    int sp = 0;
    if (ncx > 16) ncx = 16;
    if (ncy > 16) ncy = 16;
    for (int y = 0; y < H; y++) for (int x = ox; x < ox + gw && x < W; x++) g[y][x] = 1;
    memset(seen, 0, sizeof seen);
    for (int cy = 0; cy < ncy; cy++)
        for (int cx = 0; cx < ncx; cx++)
            for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) set(ox + 1 + cx * (cw + 1) + x, 1 + cy * (ch + 1) + y, 0);
    stack[sp][0] = 0; stack[sp][1] = 0; sp++;
    seen[0][0] = 1;
    while (sp) {
        int cx = stack[sp - 1][0], cy = stack[sp - 1][1], opts[4], n = 0;
        static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) {
            int nx = cx + d[k][0], ny = cy + d[k][1];
            if (nx >= 0 && ny >= 0 && nx < ncx && ny < ncy && !seen[ny][nx]) opts[n++] = k;
        }
        if (!n) { sp--; continue; }
        int k = opts[rnd() % n], nx = cx + d[k][0], ny = cy + d[k][1];
        /* open the wall between the two cells */
        if (d[k][0]) {
            int wx = ox + 1 + (d[k][0] > 0 ? cx : nx) * (cw + 1) + cw;
            for (int y = 0; y < ch; y++) set(wx, 1 + cy * (ch + 1) + y, 0);
        } else {
            int wy = 1 + (d[k][1] > 0 ? cy : ny) * (ch + 1) + ch;
            for (int x = 0; x < cw; x++) set(ox + 1 + cx * (cw + 1) + x, wy, 0);
        }
        seen[ny][nx] = 1;
        stack[sp][0] = nx; stack[sp][1] = ny; sp++;
    }
    /* a few extra openings so there is more than one way around */
    for (int i = 0; i < ncx * ncy / 6; i++) {
        int cx = (int)(rnd() % (unsigned)(ncx > 1 ? ncx - 1 : 1)), cy = (int)(rnd() % (unsigned)ncy);
        int wx = ox + 1 + cx * (cw + 1) + cw;
        for (int y = 0; y < ch; y++) set(wx, 1 + cy * (ch + 1) + y, 0);
    }
}

static int draw(int t, int wide, unsigned seed, uint64_t *rows, int *row_height)
{
    const pft_info *in = pft_get(t);
    if (!in) return -1;
    H = in->rows;
    if (wide >= 16 && !strcmp(in->name, "maze")) H = 21;    /* the 22 rows of Classic: twice as thick */
    if (wide == 16) wide = 0;
    W = wide ? 40 : 16;
    rng = seed ? seed : 2600;
    memset(g, 0, sizeof g);
    int sym = !wide, last = W - 1;          /* sym: last column meets the mirror */
    int lx = wide ? 1 : 0;                  /* left wall (40 columns: col 0 is under the HMOVE bar) */
    const char *n = in->name;
    if (!strcmp(n, "border") || !strcmp(n, "arena") || !strcmp(n, "rooms") || !strcmp(n, "hud")) {
        hline(0, lx, last);
        hline(H - 1, lx, last);
        vline(lx, 0, H - 1);
        if (wide) vline(38, 0, H - 1);
    }
    if (!strcmp(n, "arena")) {
        int px = wide ? 9 : 5, py = H / 4;
        rect(px, py, px + 1, py + 2);
        rect(px, H - 1 - py - 2, px + 1, H - 1 - py);
        if (wide) { rect(29, py, 30, py + 2); rect(29, H - 1 - py - 2, 30, H - 1 - py); }
    } else if (!strcmp(n, "rooms")) {
        int my = H / 2;
        hline(my, lx, last);
        for (int x = wide ? 6 : 5; x <= (wide ? 8 : 7); x++) set(x, my, 0);   /* door */
        if (wide) {
            vline(19, 0, H - 1);
            for (int y = 3; y <= 5; y++) set(19, y, 0);
            for (int y = H - 6; y <= H - 4; y++) set(19, y, 0);
            for (int x = 30; x <= 32; x++) set(x, my, 0);
        } else {
            vline(last, 0, H - 1);
            for (int y = 3; y <= 5; y++) set(last, y, 0);         /* doors across the mirror */
            for (int y = H - 6; y <= H - 4; y++) set(last, y, 0);
        }
    } else if (!strcmp(n, "maze")) {
        maze(sym ? 17 : wide == 32 ? 29 : 37, 3, 3, wide == 32 ? 5 : wide ? 1 : 0);   /* 40 columns: cols 1-37, centered */
        if (wide == 32) { vline(4, 0, H - 1); vline(34, 0, H - 1); vline(35, 0, H - 1); }
    } else if (!strcmp(n, "platforms")) {
        hline(H - 1, 0, last);
        for (int y = H - 4, k = 0; y > 2; y -= 3, k++) {
            int x0 = (k & 1) ? 0 : (wide ? 12 : 6), len = wide ? 14 : 7;
            hline(y, x0, x0 + len - 1 > last ? last : x0 + len - 1);
            if (wide) { int x1 = (k & 1) ? 24 : 2; hline(y, x1, x1 + 10); }
        }
    } else if (!strcmp(n, "ledges")) {
        /* the mirrored half doubles every ledge; 40 columns: one per side */
        hline(H - 1, 0, last);
        int prev = -1;
        for (int y = H - 4; y > 3; y -= 3) {
            static const int from[4] = { 0, 3, 6, 9 };
            int k;
            do k = (int)(rnd() & 3); while (k == prev);
            prev = k;
            hline(y, from[k] + (wide ? 2 : 0), from[k] + (wide ? 2 : 0) + 6);
            if (wide) { int q = 31 - from[(k + 1 + (int)(rnd() % 3)) & 3]; hline(y, q, q + 6); }
        }
    } else if (!strcmp(n, "bricks")) {
        hline(0, 0, last);
        vline(lx, 0, H - 1);
        if (wide) vline(38, 0, H - 1);
        for (int y = 3; y < 13; y += 2)
            for (int x = lx + 1; x <= (wide ? 37 : last); x++) set(x, y, 1);
    } else if (!strcmp(n, "court")) {
        hline(0, 0, last);
        hline(1, 0, last);
        hline(H - 2, 0, last);
        hline(H - 1, 0, last);
        for (int y = 3; y < H - 3; y += 3) {
            if (sym) { set(last, y, 1); set(last, y + 1, 1); }
            else { set(19, y, 1); set(20, y, 1); set(19, y + 1, 1); set(20, y + 1, 1); }
        }
    } else if (!strcmp(n, "road")) {
        int edge = wide ? 8 : 2;
        vline(edge, 0, H - 1);
        if (wide) vline(31, 0, H - 1);
        for (int y = 0; y < H; y += 4) {
            if (sym) { set(9, y, 1); set(9, y + 1, 1); }
            else { set(15, y, 1); set(15, y + 1, 1); set(24, y, 1); set(24, y + 1, 1); }
        }
    } else if (!strcmp(n, "cave")) {
        int top = 2, bot = 2;
        for (int x = 0; x < W; x++) {
            top += (int)(rnd() % 3) - 1; bot += (int)(rnd() % 3) - 1;
            top = top < 1 ? 1 : top > 5 ? 5 : top;
            bot = bot < 1 ? 1 : bot > 5 ? 5 : bot;
            vline(x, 0, top - 1);
            vline(x, H - bot, H - 1);
        }
    } else if (!strcmp(n, "city")) {
        for (int x = 0; x < W;) {
            int w = 2 + (int)(rnd() % 3), h = 3 + (int)(rnd() % 6);
            for (int i = 0; i < w && x < W; i++, x++) vline(x, H - h, H - 1);
            x++;
        }
    }
    if (!strcmp(n, "hud")) hline(2, lx, last);
    for (int y = 0; y < H; y++) {
        uint64_t v = 0;
        for (int x = 0; x < W; x++) v = v << 1 | g[y][x];
        rows[y] = v;
    }
    *row_height = H == in->rows ? in->row_height : 8;
    return H;
}

int pft_make(int t, int wide, unsigned seed, uint64_t *rows, int *row_height)
{
    int n = draw(t, wide, seed, rows, row_height);
    /* 32 columns: what is between the margins of the 40, with the side walls */
    if (wide == 32) for (int y = 0; y < n; y++)
        rows[y] = (rows[y] >> 4 & 0xFFFFFFFFu) | (rows[y] >> 38 & 1) << 31 | (rows[y] >> 1 & 1);
    return n;
}

int pft_write_json(const char *path, const char *name, int wide, const uint64_t *rows, int nrows, int row_height)
{
    FILE *f = fopen(path, "w");
    int w = wide >= 16 ? wide : wide ? 40 : 16;
    if (!f) return -1;
    fprintf(f, "{\n  \"type\": \"playfield\",\n  \"name\": \"%s\",\n", name);
    if (w != 16) fprintf(f, "  \"width\": %d,\n", w);
    fprintf(f, "  \"row_height\": %d,\n  \"rows\": [\n", row_height);
    for (int y = 0; y < nrows; y++) {
        char s[41];
        for (int x = 0; x < w; x++) s[x] = (rows[y] >> (w - 1 - x)) & 1 ? 'X' : '.';
        s[w] = 0;
        fprintf(f, "    \"%s\"%s\n", s, y + 1 < nrows ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    return fclose(f);
}

void pft_render(const uint64_t *rows, int nrows, int row_height, int wide, int reflect,
                unsigned char *rgb, int img_h, const unsigned char bg[3], const unsigned char fg[3])
{
    for (int y = 0; y < img_h; y++)
        for (int x = 0; x < 160; x++) {
            int r = y / row_height, on = 0;
            if (r < nrows) {
                if (wide) on = (int)(rows[r] >> (39 - x / 4)) & 1;
                else {
                    int px = x >= 80 ? (reflect ? 159 - x : x - 80) : x;
                    if (px >= 16) on = (int)(rows[r] >> (15 - (px - 16) / 4)) & 1;
                }
            }
            memcpy(rgb + 3 * (y * 160 + x), on ? fg : bg, 3);
        }
}
