/*
 * hw.c - TIA and RIOT (6532) emulation.
 *
 * The TIA is rendered lazily: every register access first brings the beam
 * up to the current CPU cycle (cycles * 3 color clocks) and then applies the
 * write. Port A is routed through the AtariVox model (avox.c).
 *
 * Originally written for Space Hive (JCV) and adapted for VCS Studio.
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <string.h>
#include "cpu.h"
#include "hw.h"
#include "avox.h"
#define ST __attribute__((section("emust")))
#ifdef TIA_LOG
#include <stdio.h>
#include <stdlib.h>
#endif

/* ------------------------------------------------------------ CPU/memory */
ST uint8_t A, X, Y, S;
ST uint16_t PC;
ST uint8_t fN, fV, fD, fI, fZ, fC;
ST uint64_t cycles, yield_at;
ST uint8_t ram[128];
ST int bank = 1;
uint8_t rom_data[8][4096];
int nbanks = 2, hot_lo = 0x1FF8;
uint32_t cov_read[8][4096], cov_exec[8][4096], ram_reads[128];
int hot_log;

/* ------------------------------------------------------------ inputs */
uint8_t in_swcha = 0xFF, in_swchb = 0x0B, in_fire0 = 1, in_fire1 = 1;

/* ------------------------------------------------------------ TIA */
uint8_t frame_out[FB_H][FB_W];
int frame_lines;
ST uint64_t frame_count;
uint8_t frame_ram[128];
static uint8_t fb[FB_H][FB_W];
static uint8_t ob[FB_H][FB_W];
uint8_t frame_obj[FB_H][FB_W];
uint8_t frame_colp0[FB_H];

ST static uint64_t tclk;            /* color clocks already rendered */
ST static int line;                 /* current line since VSYNC */
int emu_cur_line(void) { tia_sync(); return line; }
ST static int hmove_blank;
ST static uint8_t vsync, vblank;
ST static uint8_t nusiz[2], colup[2], colupf, colubk, ctrlpf, refp[2];
ST static uint8_t pf0, pf1, pf2;
ST static uint32_t pfmask;          /* 20 bits: bit i = playfield pixel i */
ST static uint8_t grp_new[2], grp_old[2], vdelp[2];
ST static uint8_t enam[2], resmp[2], enabl_new, enabl_old, vdelbl;
ST static uint8_t hm[5];            /* P0 P1 M0 M1 BL */
ST static int pos[5];
ST static uint8_t cx[8];

static const int copy_off[8][3] = {
    {0, -1, -1}, {0, 16, -1}, {0, 32, -1}, {0, 16, 32},
    {0, 64, -1}, {0, -1, -1}, {0, 32, 64}, {0, -1, -1}};

/* audio */
#define ABUF 16384
static int16_t abuf[ABUF];
static int a_head, a_tail;
ST static uint8_t audc[2], audf[2], audv[2];
ST static int adiv[2], aout[2], acnt[2];
ST static unsigned poly4[2] = {0xF, 0xF}, poly5[2] = {0x1F, 0x1F}, poly9[2] = {0x1FF, 0x1FF};

static void pf_update(void)
{
    uint32_t m = 0;
    for (int i = 0; i < 4; i++) if (pf0 & (0x10 << i)) m |= 1u << i;
    for (int i = 0; i < 8; i++) if (pf1 & (0x80 >> i)) m |= 1u << (4 + i);
    for (int i = 0; i < 8; i++) if (pf2 & (0x01 << i)) m |= 1u << (12 + i);
    pfmask = m;
}

static inline int player_px(int p, int x)
{
    int d = x - pos[p];
    if (d < 0) d += 160;
    int n = nusiz[p] & 7;
    int w = (n == 5) ? 2 : (n == 7) ? 4 : 1;
    uint8_t g = vdelp[p] ? grp_old[p] : grp_new[p];
    if (!g) return 0;
    for (int c = 0; c < 3; c++) {
        int o = copy_off[n][c];
        if (o < 0) break;
        int dd = d - o - (w > 1 ? 1 : 0);
        if (dd < 0) dd += 160;
        if (dd < 8 * w) {
            int bit = dd / w;
            return (refp[p] & 8) ? (g >> bit) & 1 : (g >> (7 - bit)) & 1;
        }
    }
    return 0;
}

static inline int missile_px(int m, int x)
{
    if (!(enam[m] & 2) || (resmp[m] & 2)) return 0;
    int d = x - pos[2 + m];
    if (d < 0) d += 160;
    int n = nusiz[m] & 7;
    int sz = 1 << ((nusiz[m] >> 4) & 3);
    for (int c = 0; c < 3; c++) {
        int o = copy_off[n][c];
        if (o < 0) break;
        int dd = d - o;
        if (dd < 0) dd += 160;
        if (dd < sz) return 1;
    }
    return 0;
}

static inline int ball_px(int x)
{
    uint8_t e = vdelbl ? enabl_old : enabl_new;
    if (!(e & 2)) return 0;
    int d = x - pos[4];
    if (d < 0) d += 160;
    return d < (1 << ((ctrlpf >> 4) & 3));
}

static void audio_tick(void);

static int line_count;              /* unclamped, for frame_lines */

/* Beam position for the debugger: scanline since VSYNC, CPU cycle in line. */
void hw_beam(int *l, int *cyc)
{
    tia_sync();
    *l = line_count;
    *cyc = (int)((tclk % 228) / 3);
}

static void new_line(void)
{
    line++;
    line_count++;
    if (line >= FB_H) line = FB_H - 1;
    hmove_blank = 0;
}

/* combined mask per pixel: b0 P0, b1 P1, b2 M0, b3 M1, b4 BL, b5 PF.
   Only the object whose register changed is recomputed. */
static uint8_t comb[160];
int render_on = 1;
int tia_dirty = 0x3F;
static uint8_t cxtab[64][8];
static void cxtab_init(void)
{
    for (int v = 0; v < 64; v++) {
        int p0 = v & 1, p1 = (v >> 1) & 1, m0 = (v >> 2) & 1, m1 = (v >> 3) & 1, bl = (v >> 4) & 1, pf = (v >> 5) & 1;
        uint8_t *c = cxtab[v];
        memset(c, 0, 8);
        if (m0) { c[0] |= (p1 << 7) | (p0 << 6); c[4] |= (pf << 7) | (bl << 6); }
        if (m1) { c[1] |= (p0 << 7) | (p1 << 6); c[5] |= (pf << 7) | (bl << 6); }
        if (p0) { c[2] |= (pf << 7) | (bl << 6); }
        if (p1) { c[3] |= (pf << 7) | (bl << 6); }
        if (bl) { c[6] |= (pf << 7); }
        c[7] |= ((p0 & p1) << 7) | ((m0 & m1) << 6);
    }
}
static inline void setbit(int x, uint8_t m) { comb[x % 160] |= m; }
static void build_masks(void)
{
    static int inited;
    if (!inited) { cxtab_init(); inited = 1; }
    int d = tia_dirty;
    uint8_t keep = (uint8_t)~d;
    for (int x = 0; x < 160; x++) comb[x] &= keep;
    for (int p = 0; p < 2; p++) {
        int n = nusiz[p] & 7, w = (n == 5) ? 2 : (n == 7) ? 4 : 1;
        if (d & (1 << p)) {
            uint8_t g = vdelp[p] ? grp_old[p] : grp_new[p];
            if (g) for (int c = 0; c < 3; c++) {
                int o = copy_off[n][c];
                if (o < 0) break;
                for (int b = 0; b < 8; b++) {
                    int on = (refp[p] & 8) ? (g >> b) & 1 : (g >> (7 - b)) & 1;
                    if (!on) continue;
                    for (int k = 0; k < w; k++) setbit(pos[p] + o + (w > 1) + b * w + k, (uint8_t)(1 << p));
                }
            }
        }
        if ((d & (4 << p)) && (enam[p] & 2) && !(resmp[p] & 2)) {
            int sz = 1 << ((nusiz[p] >> 4) & 3);
            for (int c = 0; c < 3; c++) {
                int o = copy_off[n][c];
                if (o < 0) break;
                for (int k = 0; k < sz; k++) setbit(pos[2 + p] + o + k, (uint8_t)(4 << p));
            }
        }
    }
    if ((d & 16) && ((vdelbl ? enabl_old : enabl_new) & 2)) {
        int sz = 1 << ((ctrlpf >> 4) & 3);
        for (int k = 0; k < sz; k++) setbit(pos[4] + k, 16);
    }
    if (d & 32) for (int x = 0; x < 160; x++) {
        int pfi = x < 80 ? (x >> 2) : ((ctrlpf & 1) ? 19 - ((x - 80) >> 2) : ((x - 80) >> 2));
        if ((pfmask >> pfi) & 1) comb[x] |= 32;
    }
    tia_dirty = 0;
}

static void pixel(int x)
{
    int l = line;
    if (hmove_blank && x < 8) { fb[l][x] = 0; return; }
    if (tia_dirty) build_masks();
    int v = comb[x];
    int pf = (v >> 5) & 1, p0 = v & 1, p1 = (v >> 1) & 1, m0 = (v >> 2) & 1, m1 = (v >> 3) & 1, bl = (v >> 4) & 1;
    if (v & 0x1F) {
        const uint8_t *t = cxtab[v];
        cx[0] |= t[0]; cx[1] |= t[1]; cx[2] |= t[2]; cx[3] |= t[3];
        cx[4] |= t[4]; cx[5] |= t[5]; cx[6] |= t[6]; cx[7] |= t[7];
    }
    if (!render_on) return;

#ifdef TIA_LOG
    { static long want = -2; if (want == -2) want = getenv("TIALOG") ? atol(getenv("TIALOG")) : -1;
      if ((long)frame_count == want && x < 40 && l >= 182 && l <= 184)
        fprintf(stderr, "PX L%d x%d p0=%d p1=%d m0=%d m1=%d bl=%d pf=%d pos=%d,%d,%d,%d,%d nus=%02X,%02X ctrl=%02X colp=%02X,%02X pf=%02X bk=%02X\n",
          l, x, p0, p1, m0, m1, bl, pf, pos[0], pos[1], pos[2], pos[3], pos[4], nusiz[0], nusiz[1], ctrlpf, colup[0], colup[1], colupf, colubk); }
#endif
    uint8_t c;
    if (vblank & 2) c = 0;
    else {
        uint8_t pfc = (ctrlpf & 2) ? colup[x < 80 ? 0 : 1] : colupf;
        if (ctrlpf & 4) {   /* priority: playfield/ball in front */
            if (pf) c = pfc;
            else if (bl) c = colupf;
            else if (p0 | m0) c = colup[0];
            else if (p1 | m1) c = colup[1];
            else c = colubk;
        } else {
            if (p0 | m0) c = colup[0];
            else if (p1 | m1) c = colup[1];
            else if (pf) c = pfc;
            else if (bl) c = colupf;
            else c = colubk;
        }
    }
    fb[l][x] = c;
    ob[l][x] = (uint8_t)v;
    if (p0) frame_colp0[l] = colup[0];
}


static int beam_x(void)
{
    return (int)((cycles * 3) % 228) - 68;
}

/* delay (color clocks) before each write affects the picture */
static const uint8_t write_delay[64] = {
    [0x0B] = 1, [0x0C] = 1,                       /* REFP0/1 */
    [0x0D] = 2, [0x0E] = 2, [0x0F] = 2,           /* PF0/1/2 */
    [0x1B] = 1, [0x1C] = 1, [0x1D] = 1, [0x1E] = 1, [0x1F] = 1,  /* GRP, ENAM, ENABL */
    [0x25] = 1, [0x26] = 1, [0x27] = 1,           /* VDEL */
};

static void sync_to(uint64_t target)
{
    if (tclk >= target) return;
    int hp = (int)(tclk % 228);
    while (tclk < target) {
        if (hp == 0) { new_line(); audio_tick(); }
        else if (hp == 114) audio_tick();
        int stop = hp < 68 ? 68 : hp < 114 ? 114 : 228;
        uint64_t n = target - tclk;
        int run = stop - hp;
        if ((uint64_t)run > n) run = (int)n;
        if (hp >= 68) for (int i = 0; i < run; i++) pixel(hp - 68 + i);
        tclk += run; hp += run;
        if (hp >= 228) hp = 0;
    }
}

void tia_sync(void)
{
    sync_to(cycles * 3);
}

static void end_frame(void)
{
    memcpy(frame_out, fb, sizeof(fb));
    memcpy(frame_obj, ob, sizeof(ob)); memset(ob, 0, sizeof(ob));
    memcpy(frame_ram, ram, sizeof(ram));
    /* counted from VSYNC start to VSYNC start; adjusted to report the
     * same scanline count as Stella and the hardware */
    frame_lines = line_count - 2;
    frame_count++;
    memset(fb, 0, sizeof(fb));
    line = 0;
    line_count = 0;
    yield_at = cycles;        /* cpu_run() returns to the host */
}

/* Paddles: VBLANK bit 7 grounds the capacitors; once released, INPT0/1
 * bit 7 rises after a number of scanlines set by the knob position.
 * Keyboard controller: SWCHA bits 4-7 drive the rows, INPT0/1/4 read the
 * columns (0 = key down in a driven row). */
ST static int pad_release, pad_on;
int hw_pad_lines[2] = { 100, 100 };
int hw_keypad_on;
uint16_t hw_keypad_keys;               /* bit i = key i down, 1 2 3 4 5 6 7 8 9 * 0 # */
static int keypad_column(int col);

static uint8_t paddle_read(int n)
{
    if (!pad_on) return 0x80;          /* no paddle reading ever started */
    if (vblank & 0x80) return 0x00;
    return line_count - pad_release >= hw_pad_lines[n] ? 0x80 : 0x00;
}

uint8_t tia_read(uint16_t a)
{
    tia_sync();
    int r = a & 0x0F;
    if (r < 8) return cx[r];
    if (hw_keypad_on && (r == 0x08 || r == 0x09 || r == 0x0C))
        return keypad_column(r == 0x08 ? 0 : r == 0x09 ? 1 : 2) ? 0x00 : 0x80;
    if (r == 0x08) return paddle_read(0);
    if (r == 0x09) return paddle_read(1);
    if (r == 0x0C) return in_fire0 ? 0x80 : 0x00;
    if (r == 0x0D) return in_fire1 ? 0x80 : 0x00;
    return 0x00;
}

void tia_write(uint16_t a, uint8_t v)
{
    /* The TIA reads the playfield every four pixels: a new value shows from the
     * next group on. Asymmetric playfields depend on it. */
    int late = 0;
    if ((a & 0x3F) >= 0x0D && (a & 0x3F) <= 0x0F) late = (int)(-(cycles * 3 + write_delay[a & 0x3F]) & 3);
    sync_to(cycles * 3 + write_delay[a & 0x3F] + (unsigned)late);
    { static const uint64_t rel = (1ull<<0x04)|(1ull<<0x05)|(1ull<<0x0A)|(1ull<<0x0B)|(1ull<<0x0C)|(1ull<<0x0D)|(1ull<<0x0E)|(1ull<<0x0F)
        |(1ull<<0x10)|(1ull<<0x11)|(1ull<<0x12)|(1ull<<0x13)|(1ull<<0x14)|(1ull<<0x1B)|(1ull<<0x1C)|(1ull<<0x1D)|(1ull<<0x1E)|(1ull<<0x1F)
        |(1ull<<0x25)|(1ull<<0x26)|(1ull<<0x27)|(1ull<<0x28)|(1ull<<0x29)|(1ull<<0x2A);
      static const uint8_t dmask[64] = { [0x04]=1|4, [0x05]=2|8, [0x0A]=16|32, [0x0B]=1, [0x0C]=2, [0x0D]=32, [0x0E]=32, [0x0F]=32,
        [0x10]=1, [0x11]=2, [0x12]=4, [0x13]=8, [0x14]=16, [0x1B]=1|2, [0x1C]=1|2|16, [0x1D]=4, [0x1E]=8, [0x1F]=16,
        [0x25]=1, [0x26]=2, [0x27]=16, [0x28]=4, [0x29]=8, [0x2A]=31 };
      (void)rel;
      int r_ = a & 0x3F;
      if (r_ == 0x2A) { if (hm[0]|hm[1]|hm[2]|hm[3]|hm[4]) tia_dirty |= 31; }
      else tia_dirty |= dmask[r_]; }
#ifdef TIA_LOG
    { static long want = -2; if (want == -2) want = getenv("TIALOG") ? atol(getenv("TIALOG")) : -1;
      if ((long)frame_count == want) fprintf(stderr, "L%3d h%3d c%2d W %02X=%02X\n", line, (int)(tclk % 228) - 68, (int)((tclk % 228)/3), a & 0x3F, v); }
#endif
    int r = a & 0x3F;
    int x;
    switch (r) {
    case 0x00:
        if ((v & 2) && !(vsync & 2)) end_frame();
        vsync = v; break;
    case 0x01:
        if ((vblank & 0x80) && !(v & 0x80)) { pad_release = line_count; pad_on = 1; }
        vblank = v;
        break;
    case 0x02: {                                  /* WSYNC */
        uint64_t l = (cycles + 75) / 76 * 76;
        cycles = l;
        break;
    }
    case 0x03: break;
    case 0x04: case 0x05: nusiz[r - 4] = v; break;
    case 0x06: case 0x07: colup[r - 6] = v; break;
    case 0x08: colupf = v; break;
    case 0x09: colubk = v; break;
    case 0x0A: ctrlpf = v; break;
    case 0x0B: case 0x0C: refp[r - 0x0B] = v; break;
    case 0x0D: pf0 = v; pf_update(); break;
    case 0x0E: pf1 = v; pf_update(); break;
    case 0x0F: pf2 = v; pf_update(); break;
    case 0x10: case 0x11:
        x = beam_x();
        pos[r - 0x10] = x < 0 ? 3 : (x + 5) % 160;
        break;
    case 0x12: case 0x13: case 0x14:
        x = beam_x();
        pos[r - 0x10] = x < 0 ? 2 : (x + 4) % 160;
        break;
    case 0x15: case 0x16: audc[r - 0x15] = v & 0x0F; break;
    case 0x17: case 0x18: audf[r - 0x17] = v & 0x1F; break;
    case 0x19: case 0x1A: audv[r - 0x19] = v & 0x0F; break;
    case 0x1B: grp_new[0] = v; grp_old[1] = grp_new[1]; break;
    case 0x1C: grp_new[1] = v; grp_old[0] = grp_new[0]; enabl_old = enabl_new; break;
    case 0x1D: case 0x1E: enam[r - 0x1D] = v; break;
    case 0x1F: enabl_new = v; break;
    case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: hm[r - 0x20] = v; break;
    case 0x25: case 0x26: vdelp[r - 0x25] = v & 1; break;
    case 0x27: vdelbl = v & 1; break;
    case 0x28: case 0x29: {
        int m = r - 0x28;
        if ((resmp[m] & 2) && !(v & 2)) {
            int n = nusiz[m] & 7;
            int off = n == 5 ? 6 : n == 7 ? 10 : 3;
            pos[2 + m] = (pos[m] + off) % 160;
        }
        resmp[m] = v;
        break;
    }
    case 0x2A:                                     /* HMOVE */
        for (int i = 0; i < 5; i++) {
            int mv = ((int8_t)hm[i]) >> 4;
            pos[i] = ((pos[i] - mv) % 160 + 160) % 160;
        }
        if (beam_x() < 0) hmove_blank = 1;
        break;
    case 0x2B: memset(hm, 0, sizeof(hm)); break;
    case 0x2C: memset(cx, 0, sizeof(cx)); break;
    default: break;
    }
}

/* ------------------------------------------------------------ TIA audio */
static inline unsigned lfsr(unsigned *p, int bits, int tap)
{
    unsigned b = ((*p >> 0) ^ (*p >> tap)) & 1;
    *p = (*p >> 1) | (b << (bits - 1));
    return *p & 1;
}

static void chan_step(int c)
{
    switch (audc[c]) {
    case 0: case 11: aout[c] = 1; break;
    case 1: aout[c] = lfsr(&poly4[c], 4, 1); break;
    case 2: if (++acnt[c] >= 15) { acnt[c] = 0; aout[c] = lfsr(&poly4[c], 4, 1); } break;
    case 3: if (lfsr(&poly5[c], 5, 2)) aout[c] = lfsr(&poly4[c], 4, 1); break;
    case 4: case 5: aout[c] ^= 1; break;
    case 6: case 10: acnt[c] = (acnt[c] + 1) % 31; aout[c] = acnt[c] < 18; break;
    case 7: case 9: aout[c] = lfsr(&poly5[c], 5, 2); break;
    case 8: aout[c] = lfsr(&poly9[c], 9, 4); break;
    case 12: case 13: if (++acnt[c] >= 3) { acnt[c] = 0; aout[c] ^= 1; } break;
    case 14: acnt[c] = (acnt[c] + 1) % 93; aout[c] = acnt[c] < 46; break;
    case 15: if (lfsr(&poly5[c], 5, 2)) { if (++acnt[c] >= 3) { acnt[c] = 0; aout[c] ^= 1; } } break;
    }
}

static void audio_tick(void)
{
    int s = 0;
    for (int c = 0; c < 2; c++) {
        if (++adiv[c] > audf[c]) { adiv[c] = 0; chan_step(c); }
        s += aout[c] * audv[c];
    }
    int n = (a_head + 1) % ABUF;
    if (n != a_tail) { abuf[a_head] = (int16_t)(s * 700); a_head = n; }
}

int audio_take(int16_t *dst, int max)
{
    int k = 0;
    while (a_tail != a_head && k < max) { dst[k++] = abuf[a_tail]; a_tail = (a_tail + 1) % ABUF; }
    return k;
}

/* ------------------------------------------------------------ RIOT 6532 */
ST static uint8_t tim_val = 0xFF;
ST static int tim_shift = 10;
ST static uint64_t tim_set;
ST static uint8_t swacnt, swbcnt, outb, outa;

static uint8_t intim(int *expired)
{
    uint64_t d = cycles - tim_set;
    uint64_t k = d >> tim_shift;
    if (k <= tim_val) { *expired = 0; return (uint8_t)(tim_val - k); }
    *expired = 1;
    uint64_t u = d - ((uint64_t)(tim_val + 1) << tim_shift);
    return (uint8_t)(0xFF - (u & 0xFF));
}

static int keypad_column(int col)
{
    for (int row = 0; row < 4; row++) {
        int bit = 0x10 << row;
        if ((swacnt & bit) && !(outa & bit) && (hw_keypad_keys >> (row * 3 + col) & 1)) return 1;
    }
    return 0;
}

uint8_t riot_read(uint16_t a)
{
    int e;
    if (a & 4) {
        if (a & 1) { intim(&e); return e ? 0xC0 : 0x00; }
        return intim(&e);
    }
    switch (a & 3) {
    case 0: return avox_swcha((uint8_t)((in_swcha & ~swacnt) | (outa & swacnt)), swacnt, outa);
    case 1: return swacnt;
    case 2: return (uint8_t)((in_swchb & ~swbcnt) | (outb & swbcnt));
    default: return swbcnt;
    }
}

void riot_write(uint16_t a, uint8_t v)
{
    if (a & 4) {
        if (a & 0x10) {
            static const int sh[4] = {0, 3, 6, 10};
            tim_shift = sh[a & 3];
            tim_val = v;
            tim_set = cycles;
        }
        return;
    }
    if ((a & 3) == 0) { outa = v; avox_port(swacnt, outa); }
    else if ((a & 3) == 1) { swacnt = v; avox_port(swacnt, outa); }
    else if ((a & 3) == 3) swbcnt = v;
    else if ((a & 3) == 2) outb = v;
}

/* ------------------------------------------------------------ reset */
int start_bank = 0;
void hw_reset(void)
{
    memset(ram, 0, sizeof(ram));
    bank = start_bank;
    swacnt = swbcnt = outb = outa = 0;
    avox_reset();
    cycles = 0; tclk = 0; line = 0;
    PC = (uint16_t)(rom_data[bank][0xFFC] | (rom_data[bank][0xFFD] << 8));
    A = X = Y = 0; S = 0xFD;
    fN = fV = fD = fZ = fC = 0; fI = 1;
}

/* NTSC palette (RGB) indexed by color >> 1 */
const uint32_t ntsc_palette[128] = {
    0x000000, 0x404040, 0x6C6C6C, 0x909090, 0xB0B0B0, 0xC8C8C8, 0xDCDCDC, 0xECECEC,
    0x444400, 0x646410, 0x848424, 0xA0A034, 0xB8B840, 0xD0D050, 0xE8E85C, 0xFCFC68,
    0x702800, 0x844414, 0x985C28, 0xAC783C, 0xBC8C4C, 0xCCA05C, 0xDCB468, 0xECC878,
    0x841800, 0x983418, 0xAC5030, 0xC06848, 0xD0805C, 0xE09470, 0xECA880, 0xFCBC94,
    0x880000, 0x9C2020, 0xB03C3C, 0xC05858, 0xD07070, 0xE08888, 0xECA0A0, 0xFCB4B4,
    0x78005C, 0x8C2074, 0xA03C88, 0xB0589C, 0xC070B0, 0xD084C0, 0xDC9CD0, 0xECB0E0,
    0x480078, 0x602090, 0x783CA4, 0x8C58B8, 0xA070CC, 0xB484DC, 0xC49CEC, 0xD4B0FC,
    0x140084, 0x302098, 0x4C3CAC, 0x6858C0, 0x7C70D0, 0x9488E0, 0xA8A0EC, 0xBCB4FC,
    0x000088, 0x1C209C, 0x3840B0, 0x505CC0, 0x6874D0, 0x7C8CE0, 0x90A4EC, 0xA4B8FC,
    0x00187C, 0x1C3890, 0x3854A8, 0x5070BC, 0x6888CC, 0x7C9CDC, 0x90B4EC, 0xA4C8FC,
    0x002C5C, 0x1C4C78, 0x386890, 0x5084AC, 0x689CC0, 0x7CB4D4, 0x90CCE8, 0xA4E0FC,
    0x003C2C, 0x1C5C48, 0x387C64, 0x509C80, 0x68B494, 0x7CD0AC, 0x90E4C0, 0xA4FCD4,
    0x003C00, 0x205C20, 0x407C40, 0x5C9C5C, 0x74B474, 0x8CD08C, 0xA4E4A4, 0xB8FCB8,
    0x143800, 0x345C1C, 0x507C38, 0x6C9850, 0x84B468, 0x9CCC7C, 0xB4E490, 0xC8FCA4,
    0x2C3000, 0x4C501C, 0x687034, 0x848C4C, 0x9CA864, 0xB4C078, 0xCCD488, 0xE0EC9C,
    0x442800, 0x644818, 0x846830, 0xA08444, 0xB89C58, 0xD0B46C, 0xE8CC7C, 0xFCE08C};

/* ---- save states ---- */
extern char __start_emust[], __stop_emust[];
int state_size(void) { return (int)(__stop_emust - __start_emust); }
void state_save(void *p) { memcpy(p, __start_emust, state_size()); }
void state_load(const void *p) { memcpy(__start_emust, p, state_size()); tia_dirty = 0x3F; }
