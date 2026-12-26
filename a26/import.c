/*
 * import.c - turns PNG images and MIDI files into VCS Studio assets.
 *
 *   sprite     PNG strip of frames (frame width 8 by default), pixels that are
 *              transparent or have the top-left color are clear; each row
 *              gets the nearest NTSC color of its most common pixel color
 *   playfield  PNG 16 cells wide (or a multiple: 32, 64...; 40-wide images
 *              use columns 4-19, the PF1/PF2 part of the left half); with
 *              wide, 40 cells (or a multiple) for the asymmetric playfield
 *   logo       PNG 48 pixels wide (or a multiple), up to 48 rows, one color
 *              per row (LOGO segment)
 *   song       MIDI file: the highest voice becomes the melody, the lowest
 *              the bass, quantized to frames through the tempo map
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_FALLBACK
#include "stb_image.h"
#include "a26emu.h"
#include "import.h"

/* ---- images --------------------------------------------------------------- */
static int is_set(const unsigned char *px, const unsigned char *bg)
{
    if (px[3] < 128) return 0;
    return bg[3] < 128 || memcmp(px, bg, 3) != 0;
}

static int nearest_color(const unsigned char *rgb)
{
    const uint32_t *pal = a26emu_palette();
    int best = 0;
    long bd = 1L << 30;
    for (int i = 0; i < 128; i++) {
        long dr = (long)((pal[i] >> 16) & 255) - rgb[0], dg = (long)((pal[i] >> 8) & 255) - rgb[1], db = (long)(pal[i] & 255) - rgb[2];
        long d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < bd) { bd = d; best = i; }
    }
    return best << 1;
}

static void row_string(char *out, uint64_t bits, int width)
{
    for (int i = 0; i < width; i++) out[i] = (bits >> (width - 1 - i)) & 1 ? 'X' : '.';
    out[width] = 0;
}

/* nearest color of the most common set pixel color in row y, columns x0..x1 */
static int row_color(const unsigned char *img, int w, int y, int x0, int x1)
{
    int best = -1, best_n = 0;
    for (int x = x0; x < x1 && x < w; x++) {
        const unsigned char *p = img + 4 * (y * w + x);
        if (!is_set(p, img)) continue;
        int cnt = 0;
        for (int k = x0; k < x1 && k < w; k++) cnt += !memcmp(p, img + 4 * (y * w + k), 3);
        if (cnt > best_n) { best_n = cnt; best = x; }
    }
    return best < 0 ? 0x0E : nearest_color(img + 4 * (y * w + best));
}

int import_png_logo(const char *png, const char *name, const char *out, char *err, size_t errlen)
{
    int w, h, comp;
    unsigned char *img = stbi_load(png, &w, &h, &comp, 4);
    if (!img) { snprintf(err, errlen, "%s: %s", png, stbi_failure_reason()); return -1; }
    if (w % 48) { stbi_image_free(img); snprintf(err, errlen, "%s: width must be 48 or a multiple of 48", png); return -1; }
    int step = w / 48, rows = h > 48 ? 48 : h;
    FILE *f = fopen(out, "w");
    if (!f) { stbi_image_free(img); snprintf(err, errlen, "cannot write %s", out); return -1; }
    fprintf(f, "{\n  \"type\": \"logo\",\n  \"name\": \"%s\",\n  \"rows\": [\n", name);
    for (int y = 0; y < rows; y++) {
        uint64_t bits = 0;
        char row[49];
        for (int c = 0; c < 48; c++) bits = bits << 1 | (uint64_t)is_set(img + 4 * (y * w + c * step + step / 2), img);
        row_string(row, bits, 48);
        fprintf(f, "    \"%s\"%s\n", row, y + 1 < rows ? "," : "");
    }
    fprintf(f, "  ],\n  \"colors\": [");
    for (int y = 0; y < rows; y++) fprintf(f, "%s\"0x%02X\"", y ? ", " : "", row_color(img, w, y, 0, w));
    fprintf(f, "]\n}\n");
    fclose(f);
    stbi_image_free(img);
    return 0;
}

int import_png_sprite(const char *png, const char *name, int frame_w, const char *out, char *err, size_t errlen)
{
    int w, h, comp;
    unsigned char *img = stbi_load(png, &w, &h, &comp, 4);
    if (!img) { snprintf(err, errlen, "%s: %s", png, stbi_failure_reason()); return -1; }
    if (frame_w <= 0) frame_w = w < 8 ? w : 8;
    int frames = w / frame_w, height = h > 64 ? 64 : h;
    if (frames < 1) frames = 1;
    if (frames > 16) frames = 16;
    const unsigned char *bg = img;
    FILE *f = fopen(out, "w");
    if (!f) { stbi_image_free(img); snprintf(err, errlen, "cannot write %s", out); return -1; }
    fprintf(f, "{\n  \"type\": \"sprite\",\n  \"name\": \"%s\",\n  \"nusiz\": 0,\n  \"frames\": [\n", name);
    for (int fr = 0; fr < frames; fr++) {
        fprintf(f, "    [");
        for (int y = 0; y < height; y++) {
            uint32_t bits = 0;
            char row[16];
            for (int x = 0; x < 8; x++) {
                bits <<= 1;
                if (x < frame_w && fr * frame_w + x < w && is_set(img + 4 * (y * w + fr * frame_w + x), bg)) bits |= 1;
            }
            row_string(row, bits, 8);
            fprintf(f, "%s\"%s\"", y ? ",\n     " : "", row);
        }
        fprintf(f, "]%s\n", fr + 1 < frames ? "," : "");
    }
    fprintf(f, "  ],\n  \"colors\": [");
    for (int y = 0; y < height; y++) {
        /* most common set color of the row, over all frames */
        int best = -1, best_n = 0;
        for (int x = 0; x < frames * frame_w && x < w; x++) {
            const unsigned char *p = img + 4 * (y * w + x);
            if (!is_set(p, bg)) continue;
            int cnt = 0;
            for (int k = 0; k < frames * frame_w && k < w; k++) cnt += !memcmp(p, img + 4 * (y * w + k), 3);
            if (cnt > best_n) { best_n = cnt; best = x; }
        }
        int c = best < 0 ? 0x0E : nearest_color(img + 4 * (y * w + best));
        fprintf(f, "%s\"0x%02X\"", y ? ", " : "", c);
    }
    fprintf(f, "]\n}\n");
    fclose(f);
    stbi_image_free(img);
    return 0;
}

int import_png_playfield(const char *png, const char *name, int row_height, int wide, const char *out, char *err, size_t errlen)
{
    int w, h, comp, x0 = 0, step, cols = wide == 32 ? 32 : wide ? 40 : 16;
    unsigned char *img = stbi_load(png, &w, &h, &comp, 4);
    if (!img) { snprintf(err, errlen, "%s: %s", png, stbi_failure_reason()); return -1; }
    if (wide) {
        if (w % cols) { stbi_image_free(img); snprintf(err, errlen, "%s: width must be %d or a multiple of %d", png, cols, cols); return -1; }
        step = w / cols;
    }
    else if (w == 40) { x0 = 4; step = 1; }
    else if (w % 16 == 0) step = w / 16;
    else { stbi_image_free(img); snprintf(err, errlen, "%s: width must be 16, a multiple of 16, or 40", png); return -1; }
    int rows = h > 64 ? 64 : h;
    FILE *f = fopen(out, "w");
    if (!f) { stbi_image_free(img); snprintf(err, errlen, "cannot write %s", out); return -1; }
    fprintf(f, "{\n  \"type\": \"playfield\",\n  \"name\": \"%s\",\n%s  \"row_height\": %d,\n  \"rows\": [\n",
            name, wide == 32 ? "  \"width\": 32,\n" : wide ? "  \"width\": 40,\n" : "", row_height > 0 ? row_height : 8);
    for (int y = 0; y < rows; y++) {
        uint64_t bits = 0;
        char row[44];
        for (int c = 0; c < cols; c++) {
            int x = x0 + c * step + step / 2;
            bits = bits << 1 | (uint64_t)is_set(img + 4 * (y * w + x), img);
        }
        row_string(row, bits, cols);
        fprintf(f, "    \"%s\"%s\n", row, y + 1 < rows ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    fclose(f);
    stbi_image_free(img);
    return 0;
}

/* ---- MIDI ---------------------------------------------------------------------- */
typedef struct { uint32_t on, off; uint8_t note, ch; } mnote;
typedef struct { uint32_t tick, us; } tempo_t;      /* microseconds per quarter from tick */

/* Ticks to frames through the tempo map (all tempo changes of the file). */
static double tick_frames(uint32_t tick, const tempo_t *tm, int nt, int division, int fps)
{
    double us = 0;
    uint32_t last = 0, cur = 500000;
    for (int i = 0; i < nt && tm[i].tick < tick; i++) {
        us += (double)(tm[i].tick - last) * cur / division;
        last = tm[i].tick;
        cur = tm[i].us;
    }
    us += (double)(tick - last) * cur / division;
    return us * fps / 1e6;
}

static const tempo_t *g_tm;
static int g_nt, g_div, g_fps;
static int frames_at(uint32_t tick) { return (int)(tick_frames(tick, g_tm, g_nt, g_div, g_fps) + 0.5); }

static int cmp_tempo(const void *a, const void *b)
{
    const tempo_t *x = a, *y = b;
    return x->tick < y->tick ? -1 : x->tick > y->tick;
}

static uint32_t vlq(const unsigned char **p, const unsigned char *end)
{
    uint32_t v = 0;
    while (*p < end) {
        unsigned char b = *(*p)++;
        v = v << 7 | (b & 0x7F);
        if (!(b & 0x80)) break;
    }
    return v;
}

static int cmp_on(const void *a, const void *b)
{
    const mnote *x = a, *y = b;
    if (x->on != y->on) return x->on < y->on ? -1 : 1;
    return (int)y->note - (int)x->note;
}

static const char *note_str(int n, char *buf)
{
    static const char *nm[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (!n) return "-";
    sprintf(buf, "%s%d", nm[n % 12], n / 12 - 1);
    return buf;
}

/* One voice from the notes of channel ch: notes are cut where the next one
 * starts (monophonic), gaps become rests. Times in frames. */
static void write_voice(FILE *f, const char *key, mnote *ns, int n, int ch, int last)
{
    int first = 1, t = 0;
    char buf[8];
    fprintf(f, "  \"%s\": [", key);
    for (int i = 0; i < n; i++) {
        if (ns[i].ch != ch) continue;
        int j = i + 1;
        while (j < n && (ns[j].ch != ch || ns[j].on == ns[i].on)) j++;   /* chords: keep the first (highest for melody order) */
        int start = frames_at(ns[i].on), end = frames_at(ns[i].off);
        if (j < n) { int next = frames_at(ns[j].on); if (end > next) end = next; }
        if (start < t) continue;
        if (start > t) { fprintf(f, "%s[\"-\", %d]", first ? "" : ", ", start - t); first = 0; }
        if (end <= start) end = start + 1;
        fprintf(f, "%s[\"%s\", %d]", first ? "" : ", ", note_str(ns[i].note, buf), end - start);
        first = 0;
        t = end;
        while (i + 1 < n && ns[i + 1].on == ns[i].on) i++;
    }
    fprintf(f, "]%s\n", last ? "" : ",");
}

int import_midi(const char *mid, const char *name, int melody_ch, int bass_ch, int fps, const char *out, char *err, size_t errlen)
{
    size_t len;
    FILE *in = fopen(mid, "rb");
    if (!in) { snprintf(err, errlen, "cannot read %s", mid); return -1; }
    fseek(in, 0, SEEK_END);
    len = (size_t)ftell(in);
    fseek(in, 0, SEEK_SET);
    unsigned char *d = malloc(len);
    if (fread(d, 1, len, in) != len) len = 0;
    fclose(in);
    if (len < 14 || memcmp(d, "MThd", 4)) { free(d); snprintf(err, errlen, "%s: not a MIDI file", mid); return -1; }
    int ntracks = d[10] << 8 | d[11], division = d[12] << 8 | d[13];
    if (division & 0x8000) { free(d); snprintf(err, errlen, "%s: SMPTE timing is not supported", mid); return -1; }
    tempo_t *tm = NULL;
    int ntm = 0;
    mnote *ns = NULL;
    int nn = 0, cap = 0;
    double sum[16] = { 0 };
    int cnt[16] = { 0 };
    size_t pos = 8 + (size_t)(d[4] << 24 | d[5] << 16 | d[6] << 8 | d[7]);
    for (int t = 0; t < ntracks && pos + 8 <= len; t++) {
        uint32_t tl = (uint32_t)(d[pos + 4] << 24 | d[pos + 5] << 16 | d[pos + 6] << 8 | d[pos + 7]);
        const unsigned char *p = d + pos + 8, *end = p + tl;
        if (end > d + len) end = d + len;
        uint32_t tick = 0;
        unsigned char status = 0;
        int open[16][128];
        memset(open, -1, sizeof open);
        while (p < end) {
            tick += vlq(&p, end);
            if (p >= end) break;
            unsigned char b = *p;
            if (b & 0x80) { status = b; p++; }
            if (status == 0xFF) {
                unsigned char type = *p++;
                uint32_t l = vlq(&p, end);
                if (type == 0x51 && l == 3) {
                    tm = realloc(tm, sizeof *tm * (size_t)(ntm + 1));
                    tm[ntm++] = (tempo_t){ tick, (uint32_t)(p[0] << 16 | p[1] << 8 | p[2]) };
                }
                p += l;
                continue;
            }
            if (status == 0xF0 || status == 0xF7) { p += vlq(&p, end); continue; }
            int ch = status & 15, kind = status & 0xF0;
            unsigned char a1 = *p++, a2 = (kind == 0xC0 || kind == 0xD0) ? 0 : *p++;
            if (kind == 0x90 && a2) {
                if (open[ch][a1] >= 0) ns[open[ch][a1]].off = tick;
                if (nn == cap) ns = realloc(ns, sizeof *ns * (size_t)(cap = cap ? cap * 2 : 256));
                ns[nn] = (mnote){ tick, tick, a1, (uint8_t)ch };
                open[ch][a1] = nn++;
                sum[ch] += a1;
                cnt[ch]++;
            } else if (kind == 0x80 || (kind == 0x90 && !a2)) {
                if (open[ch][a1] >= 0) { ns[open[ch][a1]].off = tick; open[ch][a1] = -1; }
            }
        }
        pos += 8 + tl;
    }
    free(d);
    if (!nn) { snprintf(err, errlen, "%s: no notes", mid); free(ns); free(tm); return -1; }
    qsort(tm, (size_t)ntm, sizeof *tm, cmp_tempo);
    g_tm = tm; g_nt = ntm; g_div = division; g_fps = fps;
    /* default voices: highest and lowest average pitch, drums (channel 10) aside */
    double hi = -1, lo = 999;
    int hi_ch = 0, lo_ch = 0;
    for (int c = 0; c < 16; c++) {
        if (!cnt[c] || c == 9) continue;
        double avg = sum[c] / cnt[c];
        if (avg > hi) { hi = avg; hi_ch = c + 1; }
        if (avg < lo) { lo = avg; lo_ch = c + 1; }
    }
    if (melody_ch < 1) melody_ch = hi_ch;
    if (bass_ch < 1) bass_ch = lo_ch;
    if (bass_ch == melody_ch) bass_ch = 0;
    qsort(ns, (size_t)nn, sizeof *ns, cmp_on);
    FILE *f = fopen(out, "w");
    if (!f) { free(ns); snprintf(err, errlen, "cannot write %s", out); return -1; }
    fprintf(f, "{\n  \"type\": \"song\",\n  \"name\": \"%s\",\n  \"volume\": 8,\n  \"loop\": true,\n  \"envelope\": [15, 13, 11, 10, 9, 8],\n", name);
    write_voice(f, "melody", ns, nn, melody_ch - 1, 0);
    if (bass_ch > 0) {
        /* lowest note first for the bass */
        for (int i = 0; i + 1 < nn; i++)
            for (int j = i + 1; j < nn && ns[j].on == ns[i].on; j++)
                if (ns[j].note < ns[i].note) { mnote t = ns[i]; ns[i] = ns[j]; ns[j] = t; }
        write_voice(f, "bass", ns, nn, bass_ch - 1, 1);
    } else {
        fprintf(f, "  \"bass\": []\n");
    }
    fprintf(f, "}\n");
    fclose(f);
    free(ns);
    free(tm);
    return 0;
}
