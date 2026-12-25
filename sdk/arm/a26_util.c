/*
 * a26_util.c - random numbers, fixed point, word-wide memory helpers and
 * the 3x5 playfield font.
 *
 * The ARM7TDMI of the Harmony has no divide instruction: a software
 * division costs hundreds of cycles, which Space Hive v5.1 measured as the
 * difference between a stable and a jumping screen on real hardware. Hence
 * the reciprocal table (built once at power-up) and no '/' or '%' in code
 * that runs every frame.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"

static uint32_t seed = 0x2B435044u;
/* 2^32 / n for n = 2..255, computed by the compiler (ROM, no runtime division) */
#define R(n)    ((n) < 2 ? 0xFFFFFFFFu : (uint32_t)(0x100000000ull / (n)))
#define R4(n)   R(n), R(n + 1), R(n + 2), R(n + 3)
#define R16(n)  R4(n), R4(n + 4), R4(n + 8), R4(n + 12)
#define R64(n)  R16(n), R16(n + 16), R16(n + 32), R16(n + 48)
static const uint32_t recip[256] = { R64(0), R64(64), R64(128), R64(192) };

void a26_util_init(void) {}

uint16_t rand16(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (uint16_t)(seed >> 8);
}

uint8_t rand8(void) { return (uint8_t)rand16(); }

fx fx_mul(fx a, fx b) { return (fx)(((int64_t)a * b) >> 16); }

fx fx_div8(fx a, int b)
{
    if (b <= 1) return b == 1 ? a : 0;
    if (b > 255) b = 255;
    return (fx)(((int64_t)a * recip[b]) >> 32);
}

int collide(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* The ARM7TDMI ignores the low address bits of word accesses (a misaligned
 * store writes the wrong bytes; Stella stops with a fatal error). Display
 * data arrays laid out by cc2600 are byte aligned, so both helpers handle
 * the unaligned head and tail bytewise and use words in between. */
void mem_set32(void *dst, uint32_t v, int n)
{
    uint8_t *d = dst;
    while (n > 0 && ((uintptr_t)d & 3)) { *d++ = (uint8_t)v; n--; }
    uint32_t *w = (uint32_t *)d;
    for (; n >= 16; n -= 16) { w[0] = v; w[1] = v; w[2] = v; w[3] = v; w += 4; }
    for (; n >= 4; n -= 4) *w++ = v;
    d = (uint8_t *)w;
    while (n-- > 0) *d++ = (uint8_t)v;
}

void mem_copy32(void *dst, const void *src, int n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    if ((((uintptr_t)d ^ (uintptr_t)s) & 3) == 0) {
        while (n > 0 && ((uintptr_t)d & 3)) { *d++ = *s++; n--; }
        uint32_t *wd = (uint32_t *)d;
        const uint32_t *ws = (const uint32_t *)s;
        for (; n >= 4; n -= 4) *wd++ = *ws++;
        d = (uint8_t *)wd;
        s = (const uint8_t *)ws;
    }
    while (n-- > 0) *d++ = *s++;
}

/* ---- 3x5 font: 5 rows of 3 bits (bit 2 = left) per glyph ---------------- */
static const uint8_t font_digits[10][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,3,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},{7,5,7,5,7},{7,5,7,1,7}
};
static const uint8_t font_alpha[26][5] = {
    {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},
    {3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
    {5,7,7,5,5},{6,5,5,5,5},{2,5,5,5,2},{6,5,6,4,4},{2,5,5,6,3},{6,5,6,5,5},
    {3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
    {5,5,2,2,2},{7,1,2,4,7}
};

const uint8_t *a26_glyph(char ch)
{
    static const uint8_t blank[5] = {0,0,0,0,0}, dash[5] = {0,0,7,0,0},
        colon[5] = {0,2,0,2,0}, bang[5] = {2,2,2,0,2}, dot[5] = {0,0,0,0,2};
    if (ch >= '0' && ch <= '9') return font_digits[ch - '0'];
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch >= 'A' && ch <= 'Z') return font_alpha[ch - 'A'];
    switch (ch) {
    case '-': return dash;
    case ':': return colon;
    case '!': return bang;
    case '.': return dot;
    default:  return blank;
    }
}

static void draw_char(int col, int y, char ch, int scale)
{
    const uint8_t *g = a26_glyph(ch);
    int shift = 13 - col;                  /* 3 columns, bit 15 = column 0 */
    uint16_t mask;
    if (col < 0 || col > 13) return;
    mask = (uint16_t)(7 << shift);
    for (int r = 0; r < 5; r++) {
        uint16_t v = (uint16_t)(g[r] << shift);
        for (int s = 0; s < scale; s++, y++) a26_pf_apply(y, mask, v);
    }
}

void text_print(int col, int y, const char *s, int scale)
{
    if (scale < 1) scale = 1;
    for (; *s && col < 16; s++, col += 4) draw_char(col, y, *s, scale);
}

void score_print(int col, int y, uint32_t value, int digits, int scale)
{
    char buf[5];
    if (digits < 1) digits = 1;
    if (digits > 4) digits = 4;
    buf[digits] = 0;
    /* repeated subtraction: no division in the frame */
    for (int i = 0; i < digits; i++) {
        static const uint32_t pow10[4] = { 1000, 100, 10, 1 };
        uint32_t p = pow10[4 - digits + i];
        char d = '0';
        while (value >= p && d < '9') { value -= p; d++; }
        buf[i] = d;
    }
    text_print(col, y, buf, scale);
}
