/*
 * assets.c - compiles the JSON assets of a project into C tables for the
 * ARM runtime, and writes the kernel configuration header.
 *
 * Output (build/):
 *   assets.h   SPR_*, PF_*, SFX_*, SONG_*, PHRASE_* ids and declarations
 *   assets.c   a26_sprites[], a26_logos[], pf_<name>[], a26_sfx[], a26_songs[],
 *              a26_phrases[], a26_notes[] (TIA tuning for the standard)
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assets.h"
#include "driver.h"
#include "speech.h"

/* ---- configuration ----------------------------------------------------- */
/* Resolves the kernel options that do not fit together in one scanline
 * and returns them; warnings go to stderr. */
static void kernel_options(const a26_project *p, int *m, int *c, int *a, int *pad, int *key)
{
    *m = p->missiles; *c = p->line_colors; *a = p->asym;
    *key = !strcmp(p->controllers, "keypad");
    *pad = !strcmp(p->controllers, "paddles") ? (p->paddles == 1 ? 1 : 2) : 0;
    if (*a && (*m || *c)) {
        fprintf(stderr, "a26: the asymmetric playfield uses the cycles of missiles and line colors: both are off\n");
        *m = *c = 0;
    }
    if (*a && *pad > 1) { fprintf(stderr, "a26: with the asymmetric playfield only one paddle is read\n"); *pad = 1; }
    if (*m && *c && *pad) { fprintf(stderr, "a26: paddles do not fit with missiles and line colors: paddles off\n"); *pad = 0; }
    if (*m && *pad > 1) { fprintf(stderr, "a26: with missiles only one paddle is read\n"); *pad = 1; }
}

/* The scene engine is built in (and its actors take display data) only
 * when the project has a scene. */
/* 0 = no scenes, else SCENES_ANY and what they use */
int project_has_scenes(const char *dir)
{
    char path[1100], e[256];
    snprintf(path, sizeof path, "%s/assets", dir);
    DIR *d = opendir(path);
    struct dirent *de;
    int found = 0;
    while (d && (de = readdir(d))) {
        size_t n = strlen(de->d_name);
        if (n < 6 || strcmp(de->d_name + n - 5, ".json")) continue;
        snprintf(path, sizeof path, "%s/assets/%s", dir, de->d_name);
        jval *j = json_load(path, e, sizeof e);
        if (j && !strcmp(json_str(j, "type", ""), "scene")) {
            found |= SCENES_ANY;
            const char *sl = json_str(j, "scroll", "none");
            if (!strcmp(sl, "right") || !strcmp(sl, "follow_side")) found |= SCENES_SIDE;
            else if (strcmp(sl, "none")) found |= SCENES_SCROLL;
            /* the ball, wherever it is named: an actor or a rule */
            const jval *lists[] = { json_get(j, "actors"), json_get(j, "rules") };
            for (int k = 0; k < 2; k++)
                for (int i = 0; lists[k] && lists[k]->type == J_ARR && i < lists[k]->n; i++) {
                    const char *b = json_str(&lists[k]->kids[i], k ? "name" : "behavior", "");
                    if (!strcmp(b, "ball") || !strcmp(b, "follow_ball") || !strcmp(b, "paddle_v")) found |= SCENES_BALL;
                }
            if (json_int(j, "save_scores", 0)) found |= SCENES_SAVE;
        }
        json_free(j);
    }
    if (d) closedir(d);
    return found;
}

/* TIM64T values of VBLANK and OVERSCAN for a frame with blank lines without
 * picture. Each wait ends at the first line edge after 64 cycles per unit
 * plus a fixed part (measured: 40 and -4 cycles), so the two values must add
 * up to the right number of lines and neither may end close to an edge,
 * where a few cycles of the program would make a line more or less. */
static void blank_timers(int blank, int spare, int *vb, int *os)
{
    int want = spare * 55 / 100, best = -1000;
    for (int v = want - 6; v <= want + 6; v++) {
        for (int o = 8; o < 200; o++) {
            int cv = 64 * v + 40, co = 64 * o - 4;
            if ((cv + 75) / 76 + (co + 75) / 76 != blank - 2) continue;
            int mv = cv % 76, mo = co % 76;
            if (mv > 38) mv = 76 - mv;
            if (mo > 38) mo = 76 - mo;
            int margin = mv < mo ? mv : mo, off = v > want ? v - want : want - v;
            int score = (margin > 16 ? 16 : margin) * 4 - off;
            if (score > best) { best = score; *vb = v; *os = o; }
        }
    }
}

/* Is there C code in src/? Without it nobody uses the display data that
 * user_display reserves, and scenes can have it. */
static int has_code(void)
{
    DIR *d = opendir("src");
    struct dirent *de;
    int found = 0;
    while (d && !found && (de = readdir(d))) {
        size_t n = strlen(de->d_name);
        found = n > 2 && !strcmp(de->d_name + n - 2, ".c");
    }
    if (d) closedir(d);
    return found;
}

int config_write(const char *path, const a26_project *p)
{
    char drv[1100], derr[512];
    driver_info di = { 0 };
    int sf = project_has_scenes(".");
    char scenes[320] = "";
    if (sf) snprintf(scenes, sizeof scenes, "#define A26_HAS_SCENES 1\n#define A26_ACTORS_SIZE 434\n%s%s#define A26_VSCROLL %d\n#define A26_SIDE %d\n#define A26_BALL %d\n",
                     sf & SCENES_SCROLL ? "#define A26_SCROLLS 1\n#define A26_CLIPS_SIZE 83\n" : "",
                     sf & SCENES_SAVE ? "#define A26_SAVES_SCORES 1\n" : "",
                     (sf & SCENES_SCROLL) != 0, (sf & SCENES_SIDE) != 0, (sf & SCENES_BALL) != 0);
    if (driver_resolve(p->driver, p->driver_file, drv, sizeof drv, derr, sizeof derr)) {
        fprintf(stderr, "a26: %s\n", derr);
        return -1;
    }
    {
        size_t dlen;
        unsigned char *img = (unsigned char *)file_read(drv, &dlen);
        if (!img || driver_identify(img, dlen, &di, derr, sizeof derr)) { free(img); fprintf(stderr, "a26: %s: %s\n", drv, derr); return -1; }
        free(img);
    }
    int pal = !strcmp(p->standard, "PAL");
    int total = pal ? 312 : 262, lines = p->lines, m, col, asym, pad, key;
    kernel_options(p, &m, &col, &asym, &pad, &key);
    /* Frame = VSYNC + timed VBLANK + kernel + timed OVERSCAN. The fixed
     * overhead (VSYNC, WSYNCs, timer polling) is 188 cycles, measured
     * against Stella's scanline counter for NTSC and PAL; the rest is split
     * 55/45 between the timers. */
    int spare = ((total - lines) * 76 - 188) / 64;
    /* EEPROM frames replace the kernel by a timed wait; TIM64T takes at
     * most 255, so the wait is split in two */
    int ktim = (lines * 76 + 40) / 64 - 1, ktim1 = ktim > 200 ? 200 : ktim, ktim2 = ktim - ktim1;
    int vb = spare * 55 / 100, os = spare - vb - 1;
    blank_timers(total - lines, spare, &vb, &os);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f,
        "/* Generated by a26 from project.toml - do not edit. %s */\n"
        "#ifndef A26_CONFIG_H\n#define A26_CONFIG_H\n"
        "#define A26_GAME_NAME \"%s\"\n"
        "#define A26_PAL %d\n#define A26_LINES %d\n#define A26_ROWS %d\n"
        "#define A26_VBLANK_TIM %d\n#define A26_OVERSCAN_TIM %d\n#define A26_KERNEL_TIM %d\n#define A26_KERNEL_TIM2 %d\n"
        "#define A26_MISSILES %d\n#define A26_LINE_COLORS %d\n#define A26_ASYM %d\n"
        "#define A26_PADDLES %d\n#define A26_PAD_ON %d\n#define A26_KEYPAD %d\n#define A26_VBLANK_ON %d\n"
        "#define A26_GRID_ROWS %d\n"
        "#define A26_TEXT48_LINES %d\n"
        "#define A26_AVOX %d\n#define A26_SPEECH_QUEUE %d\n#define A26_USER_DISPLAY %d\n"
        "#define A26_MAX_SPRITES %d\n#define A26_SAVE_BASE 0x%04X\n"
        "#define A26_DRIVER_OPEN %d\n#define A26_EXTRA_RAM 0x%08Xu\n#define A26_EXTRA_SIZE %u\n"
        "%s#define CDFJ_DRIVER \"%s\"\n"
        "#define CDFJ_ARM_BIN \"build/arm.bin\"\n#endif\n",
        A26_COPYRIGHT, p->name, pal, lines, lines - 1, vb, os, ktim1, ktim2,
        m, col, asym, pad, pad != 0, key, pad ? 0x82 : 2, lines / 2 + 1,
        sf && !has_code() ? 30 : 48,            /* the scene engine draws three large words at most */
        p->avox || (sf & SCENES_SAVE) ? 1 : 0, p->avox ? 128 : 8, sf && !has_code() ? 0 : p->user_display, p->max_sprites < 1 ? 1 : p->max_sprites > 48 ? 48 : p->max_sprites,
        p->save_base, di.open, di.extra_ram, di.extra_size,
        scenes, drv);
    fclose(f);
    /* the same options for the kernel assembly (build/a26_config.asm) */
    char apath[1100];
    snprintf(apath, sizeof apath, "%.*sasm", (int)(strlen(path) - 1), path);
    if (strstr(path, ".h.tmp")) snprintf(apath, sizeof apath, "%.*s.asm.tmp", (int)(strstr(path, ".h.tmp") - path), path);
    f = fopen(apath, "w");
    if (!f) return -1;
    fprintf(f, "; Generated by a26 from project.toml - do not edit.\n"
               "A26_MISSILES = %d\nA26_LINE_COLORS = %d\nA26_ASYM = %d\nA26_PADDLES = %d\nA26_KEYPAD = %d\n",
            m, col, asym, pad, key);
    return fclose(f);
}

/* ---- tuning ------------------------------------------------------------- */
double tia_freq(int pal, int audc, int audf)
{
    double clk = pal ? 3546894.0 / 114.0 : 3579545.0 / 114.0;
    int div = (audc & 0x0C) == 0x04 ? 2 : (audc & 0x0C) == 0x0C ? 6 : 31;
    return clk / (div * (audf + 1));
}

void tia_tuning(int pal, uint8_t notes[128][2])
{
    static const int modes[] = { 4, 12, 6 };
    notes[0][0] = notes[0][1] = 0;
    for (int n = 1; n < 128; n++) {
        double want = 440.0 * pow(2.0, (n - 69) / 12.0), best = 1e9;
        for (int m = 0; m < 3; m++)
            for (int f = 0; f < 32; f++) {
                double err = fabs(1200.0 * log2(tia_freq(pal, modes[m], f) / want));
                if (err < best) { best = err; notes[n][0] = (uint8_t)modes[m]; notes[n][1] = (uint8_t)f; }
            }
    }
}

int note_from_name(const char *s)
{
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };   /* A..G */
    int n, oct;
    if (!s || !*s || !strcmp(s, "-") || !strcmp(s, "---")) return 0;
    char c = (char)toupper((unsigned char)s[0]);
    if (c < 'A' || c > 'G') return -1;
    n = base[c - 'A'];
    s++;
    if (*s == '#') { n++; s++; } else if (*s == 'b') { n--; s++; }
    if (!isdigit((unsigned char)*s)) return -1;
    oct = atoi(s);
    n += (oct + 1) * 12;
    return n > 0 && n < 128 ? n : -1;
}


/* ---- digital voice ----------------------------------------------------- */
static int16_t rd16(const unsigned char *p) { return (int16_t)(p[0] | p[1] << 8); }
static uint32_t rd32le(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Reads a PCM WAV (8 or 16 bit, any channels) as mono floats. */
static float *wav_read(const char *path, int *rate, int *n, char *err, size_t errlen)
{
    size_t len;
    unsigned char *d = (unsigned char *)file_read(path, &len), *data = NULL;
    int ch = 0, bits = 0;
    uint32_t dlen = 0;
    float *out;
    if (!d || len < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) {
        snprintf(err, errlen, "%s: not a WAV file", path);
        free(d);
        return NULL;
    }
    for (size_t o = 12; o + 8 <= len;) {
        uint32_t sz = rd32le(d + o + 4);
        if (!memcmp(d + o, "fmt ", 4) && o + 24 <= len) {
            if (rd16(d + o + 8) != 1) { snprintf(err, errlen, "%s: only PCM WAV files", path); free(d); return NULL; }
            ch = rd16(d + o + 10);
            *rate = (int)rd32le(d + o + 12);
            bits = rd16(d + o + 22);
        } else if (!memcmp(d + o, "data", 4)) {
            data = d + o + 8;
            dlen = sz;
            if (data + dlen > d + len) dlen = (uint32_t)(d + len - data);
        }
        o += 8 + sz + (sz & 1);
    }
    if (!data || !ch || (bits != 8 && bits != 16)) { snprintf(err, errlen, "%s: unsupported WAV", path); free(d); return NULL; }
    int frame = ch * bits / 8;
    *n = (int)(dlen / (uint32_t)frame);
    out = malloc(sizeof(float) * (size_t)(*n > 0 ? *n : 1));
    for (int i = 0; i < *n; i++) {
        float v = 0;
        for (int c = 0; c < ch; c++) {
            const unsigned char *p = data + (size_t)i * (size_t)frame + (size_t)(c * bits / 8);
            v += bits == 8 ? (p[0] - 128) / 128.0f : rd16(p) / 32768.0f;
        }
        out[i] = v / (float)ch;
    }
    free(d);
    return out;
}

/* WAV -> 4-bit CDFJ sample, two per byte, high nibble first, with a silent
 * tail. Same chain as Space Hive's voice tool: trim, 180 Hz high-pass,
 * low-pass and resample, soft compression, quantization. */
int voice_encode(const char *path, int rate, uint8_t **out, size_t *out_len, char *err, size_t errlen)
{
    int sr = 0, n, first = 0, last;
    float *x = wav_read(path, &sr, &n, err, errlen), peak = 0;
    if (!x) return -1;
    for (int i = 0; i < n; i++) if (fabsf(x[i]) > peak) peak = fabsf(x[i]);
    if (peak <= 0) peak = 1;
    for (int i = 0; i < n; i++) x[i] /= peak;
    /* trim the silence around the phrase (256-sample envelope) */
    float env = 0;
    last = n - 1;
    for (int i = 0; i < n; i++) { env += (fabsf(x[i]) - env) / 256; if (env > 0.04f) { first = i > 456 ? i - 456 : 0; break; } }
    env = 0;
    for (int i = n - 1; i >= 0; i--) { env += (fabsf(x[i]) - env) / 256; if (env > 0.04f) { last = i + 400 < n ? i + 400 : n - 1; break; } }
    /* high-pass 180 Hz: the TIA DAC gives no lows, they only cost range */
    float rc = 1.0f / (2 * 3.14159265f * 180), dt = 1.0f / (float)sr, a = rc / (rc + dt), py = 0, px = x[first];
    for (int i = first; i <= last; i++) { float y = a * (py + x[i] - px); px = x[i]; py = y; x[i] = y; }
    /* resample with a box low-pass the width of one output sample */
    int m = (int)((double)(last - first + 1) * rate / sr);
    float *y = malloc(sizeof(float) * (size_t)(m + 2)), ypeak = 0;
    double step = (double)sr / rate;
    for (int i = 0; i < m; i++) {
        int a0 = first + (int)(i * step), a1 = first + (int)((i + 1) * step);
        float sum = 0;
        if (a1 > last) a1 = last;
        if (a1 <= a0) a1 = a0 + 1;
        for (int k = a0; k < a1; k++) sum += x[k];
        y[i] = sum / (float)(a1 - a0);
        if (fabsf(y[i]) > ypeak) ypeak = fabsf(y[i]);
    }
    if (ypeak <= 0) ypeak = 1;
    int tail = 192, total = m + (m & 1) + tail;
    uint8_t *q = malloc((size_t)total);
    for (int i = 0; i < total; i++) {
        float v = i < m ? tanhf(2.2f * y[i] / ypeak) / tanhf(2.2f) : 0;
        int s4 = (int)lroundf(7.5f + 7.5f * v);
        q[i] = (uint8_t)(s4 < 0 ? 0 : s4 > 15 ? 15 : s4);
        if (i >= m) q[i] = 8;
    }
    *out_len = (size_t)total / 2;
    *out = malloc(*out_len);
    for (size_t i = 0; i < *out_len; i++) (*out)[i] = (uint8_t)(q[2 * i] << 4 | q[2 * i + 1]);
    free(x);
    free(y);
    free(q);
    return 0;
}

/* Writes how the sample will sound (4-bit, at its rate) as a WAV. */
int voice_preview(const char *path, const uint8_t *d, size_t n, int rate)
{
    FILE *f = fopen(path, "wb");
    uint32_t samples = (uint32_t)n * 2, bytes = samples * 2;
    if (!f) return -1;
    unsigned char h[44] = "RIFF....WAVEfmt \x10\0\0\0\1\0\1\0........\2\0\x10\0data....";
    uint32_t v[] = { 36 + bytes, (uint32_t)rate, (uint32_t)rate * 2, bytes };
    memcpy(h + 4, &v[0], 4); memcpy(h + 24, &v[1], 4); memcpy(h + 28, &v[2], 4); memcpy(h + 40, &v[3], 4);
    fwrite(h, 1, 44, f);
    for (size_t i = 0; i < n; i++)
        for (int k = 0; k < 2; k++) {
            int16_t s = (int16_t)((((k ? d[i] & 15 : d[i] >> 4)) - 8) * 3500);
            fwrite(&s, 2, 1, f);
        }
    return fclose(f);
}

/* ---- compiler ----------------------------------------------------------- */
typedef struct { char kind[16]; char name[64]; int has_wav; } entry;

static void upper_id(char *dst, const char *src, size_t n)
{
    size_t i;
    for (i = 0; src[i] && i + 1 < n; i++)
        dst[i] = isalnum((unsigned char)src[i]) ? (char)toupper((unsigned char)src[i]) : '_';
    dst[i] = 0;
}

static void lower_id(char *dst, const char *src, size_t n)
{
    size_t i;
    for (i = 0; src[i] && i + 1 < n; i++)
        dst[i] = isalnum((unsigned char)src[i]) ? (char)tolower((unsigned char)src[i]) : '_';
    dst[i] = 0;
}

static int row_bits(const char *row, int width)
{
    int v = 0;
    for (int i = 0; i < width; i++) {
        v <<= 1;
        if (row[i] && row[i] != '.' && row[i] != ' ' && row[i] != '0') v |= 1;
        if (!row[i]) row--;           /* short rows: pad with clear bits */
    }
    return v;
}

static int emit_sprite(FILE *c, const jval *a, const char *id, char *err, size_t errlen)
{
    const jval *frames = json_get(a, "frames"), *colors = json_get(a, "colors");
    int h, nf, cf = 1;
    if (!frames || frames->type != J_ARR || !frames->n || frames->kids[0].type != J_ARR) {
        snprintf(err, errlen, "sprite %s: \"frames\" must be a list of row lists", id);
        return -1;
    }
    nf = frames->n;
    h = frames->kids[0].n;
    fprintf(c, "static const uint8_t %s_gfx[] = {", id);
    for (int f = 0; f < nf; f++) {
        const jval *fr = &frames->kids[f];
        if (fr->n != h) { snprintf(err, errlen, "sprite %s: frame %d has %d rows, expected %d", id, f, fr->n, h); return -1; }
        for (int r = 0; r < h; r++) fprintf(c, "%s0x%02X", r || f ? "," : "", row_bits(fr->kids[r].str ? fr->kids[r].str : "", 8));
    }
    fprintf(c, "};\nstatic const uint8_t %s_col[] = {", id);
    if (colors && colors->type == J_ARR && colors->n && colors->kids[0].type == J_ARR) {
        cf = colors->n;
        for (int f = 0; f < cf; f++)
            for (int r = 0; r < h; r++)
                fprintf(c, "%s0x%02X", r || f ? "," : "", json_as_int(r < colors->kids[f].n ? &colors->kids[f].kids[r] : NULL, 0x0E) & 0xFE);
    } else {
        int solid = json_int(a, "color", 0x0E);
        for (int r = 0; r < h; r++)
            fprintf(c, "%s0x%02X", r ? "," : "", (colors && colors->type == J_ARR && r < colors->n ? json_as_int(&colors->kids[r], solid) : solid) & 0xFE);
    }
    fprintf(c, "};\nstatic const a26_gfx %s = { %d, %d, 0x%02X, %d, %s_gfx, %s_col, %d };\n\n",
            id, h, nf, json_int(a, "nusiz", 0) & 0xFF, json_int(a, "width", 8), id, id, cf);
    return 0;
}

/* 8 cells of a row starting at column off (cells past the end are clear) */
static int row_bits_at(const char *row, int off)
{
    return (int)strlen(row) > off ? row_bits(row + off, 8) : 0;
}

/* Logo: 48-pixel rows ("#" set), one color per row (LOGO segment). */
static int emit_logo(FILE *c, const jval *a, const char *id, char *err, size_t errlen)
{
    const jval *rows = json_get(a, "rows"), *colors = json_get(a, "colors");
    int solid = json_int(a, "color", 0x0E);
    if (!rows || rows->type != J_ARR || !rows->n) { snprintf(err, errlen, "logo %s: missing \"rows\"", id); return -1; }
    if (rows->n > 48) { snprintf(err, errlen, "logo %s: %d rows, at most 48", id, rows->n); return -1; }
    fprintf(c, "static const uint8_t logo_%s_gfx[] = {", id);
    for (int r = 0; r < rows->n; r++) {
        const char *row = rows->kids[r].str ? rows->kids[r].str : "";
        for (int k = 0; k < 6; k++) fprintf(c, "%s0x%02X", r || k ? "," : "", row_bits_at(row, 8 * k));
    }
    fprintf(c, "};\nstatic const uint8_t logo_%s_col[] = {", id);
    for (int r = 0; r < rows->n; r++)
        fprintf(c, "%s0x%02X", r ? "," : "",
                (colors && colors->type == J_ARR && r < colors->n ? json_as_int(&colors->kids[r], solid) : solid) & 0xFE);
    fprintf(c, "};\nstatic const a26_logo logo_%s = { %d, logo_%s_gfx, logo_%s_col };\n\n", id, rows->n, id, id);
    return 0;
}

static int emit_playfield(FILE *c, FILE *h, const jval *a, const char *id, const char *ID, char *err, size_t errlen)
{
    const jval *rows = json_get(a, "rows");
    if (!rows || rows->type != J_ARR) { snprintf(err, errlen, "playfield %s: missing \"rows\"", id); return -1; }
    if (json_int(a, "width", 16) == 40) {
        /* asymmetric playfield: 5 bytes per row, column 0 = bit 7 */
        fprintf(c, "const uint8_t pf_%s[%d] = {", id, rows->n * 5);
        for (int r = 0; r < rows->n; r++) {
            const char *row = rows->kids[r].str ? rows->kids[r].str : "";
            for (int k = 0; k < 5; k++) fprintf(c, "%s0x%02X", r || k ? "," : "", row_bits_at(row, 8 * k));
        }
        fprintf(c, "};\n\n");
        fprintf(h, "extern const uint8_t pf_%s[%d];\n#define PF_%s_ROWS %d\n#define PF_%s_HEIGHT %d\n#define PF_%s_WIDTH 40\n",
                id, rows->n * 5, ID, rows->n, ID, json_int(a, "row_height", 8), ID);
        return 0;
    }
    fprintf(c, "const uint16_t pf_%s[%d] = {", id, rows->n);
    for (int r = 0; r < rows->n; r++) fprintf(c, "%s0x%04X", r ? "," : "", row_bits(rows->kids[r].str ? rows->kids[r].str : "", 16));
    fprintf(c, "};\n\n");
    fprintf(h, "extern const uint16_t pf_%s[%d];\n#define PF_%s_ROWS %d\n#define PF_%s_HEIGHT %d\n",
            id, rows->n, ID, rows->n, ID, json_int(a, "row_height", 8));
    return 0;
}

static int emit_sfx(FILE *c, const jval *a, const char *id, char *err, size_t errlen)
{
    const jval *fr = json_get(a, "frames");
    if (!fr || fr->type != J_ARR) { snprintf(err, errlen, "sfx %s: missing \"frames\"", id); return -1; }
    fprintf(c, "static const a26_sfx_frame sfx_%s[] = {", id);
    for (int i = 0; i < fr->n; i++) {
        const jval *t = &fr->kids[i];
        if (t->type != J_ARR || t->n < 3) { snprintf(err, errlen, "sfx %s: frame %d must be [AUDC, AUDF, AUDV]", id, i); return -1; }
        fprintf(c, "{%d,%d,%d},", json_as_int(&t->kids[0], 0) & 15, json_as_int(&t->kids[1], 0) & 31, json_as_int(&t->kids[2], 0) & 15);
    }
    fprintf(c, "{0xFF,0,0}};\n\n");
    return 0;
}

typedef struct { int *note, *dur, n, cap; } seq_t;

static void seq_add(seq_t *q, int note, int dur)
{
    if (q->n == q->cap) {
        q->cap = q->cap ? q->cap * 2 : 64;
        q->note = realloc(q->note, sizeof(int) * (size_t)q->cap);
        q->dur = realloc(q->dur, sizeof(int) * (size_t)q->cap);
    }
    q->note[q->n] = note;
    q->dur[q->n++] = dur;
}

/* Appends a list of [note, frames] events, transposed by tr semitones. */
static int seq_events(seq_t *q, const jval *list, int tr, const char *id, const char *part, char *err, size_t errlen)
{
    if (!list || list->type != J_ARR) return 0;
    for (int i = 0; i < list->n; i++) {
        const jval *ev = &list->kids[i];
        int note;
        if (ev->type != J_ARR || ev->n < 2) { snprintf(err, errlen, "song %s: %s event %d must be [note, frames]", id, part, i); return -1; }
        note = ev->kids[0].type == J_STR ? note_from_name(ev->kids[0].str) : json_as_int(&ev->kids[0], 0);
        if (note < 0) { snprintf(err, errlen, "song %s: bad note \"%s\"", id, ev->kids[0].str ? ev->kids[0].str : "?"); return -1; }
        if (note && tr) {
            note += tr;
            if (note < 1 || note > 127) { snprintf(err, errlen, "song %s: transposed note out of range", id); return -1; }
        }
        seq_add(q, note, json_as_int(&ev->kids[1], 1));
    }
    return 0;
}

static void emit_seq(FILE *c, const seq_t *q, const char *id, const char *part, int loop)
{
    fprintf(c, "static const uint8_t song_%s_%s[] = {", id, part);
    for (int i = 0; i < q->n; i++)
        for (int dur = q->dur[i]; dur > 0; dur -= 255) fprintf(c, "%d,%d,", q->note[i], dur > 255 ? 255 : dur);
    fprintf(c, "%s,0};\n", loop ? "0xFF" : "0xFE");
}

/* A song is either flat ("melody", "bass") or built from "patterns"
 * ({"A": {"melody": [...], "bass": [...]}, ...}) played in "order"
 * (["A", "A", "B+2", "A-12"]: name and optional transposition). */
static int emit_song(FILE *c, const jval *a, const char *id, char *err, size_t errlen)
{
    const jval *env = json_get(a, "envelope"), *pats = json_get(a, "patterns"), *order = json_get(a, "order");
    int loop = json_int(a, "loop", 1), rc = 0;
    seq_t mel = { 0 }, bass = { 0 };
    if (pats && order && order->type == J_ARR) {
        for (int i = 0; i < order->n && !rc; i++) {
            char nm[32] = "";
            int tr = 0;
            const char *o = order->kids[i].str ? order->kids[i].str : "";
            size_t k = strcspn(o, "+-");
            snprintf(nm, sizeof nm, "%.*s", (int)(k < 31 ? k : 31), o);
            if (o[k]) tr = atoi(o + k);
            const jval *pt = json_get(pats, nm);
            if (!pt) { snprintf(err, errlen, "song %s: order names unknown pattern \"%s\"", id, nm); rc = -1; break; }
            rc = seq_events(&mel, json_get(pt, "melody"), tr, id, "melody", err, errlen);
            if (!rc) rc = seq_events(&bass, json_get(pt, "bass"), tr, id, "bass", err, errlen);
        }
    } else {
        rc = seq_events(&mel, json_get(a, "melody"), 0, id, "melody", err, errlen);
        if (!rc) rc = seq_events(&bass, json_get(a, "bass"), 0, id, "bass", err, errlen);
    }
    if (!rc) {
        emit_seq(c, &mel, id, "melody", loop);
        emit_seq(c, &bass, id, "bass", loop);
        if (env && env->type == J_ARR) {
            fprintf(c, "static const uint8_t song_%s_env[] = {", id);
            for (int i = 0; i < env->n; i++) fprintf(c, "%d,", json_as_int(&env->kids[i], 15) & 15);
            fprintf(c, "0xFF};\n");
        }
        fprintf(c, "static const a26_song song_%s = { song_%s_melody, song_%s_bass, %d, ", id, id, id,
                json_int(a, "volume", 8) & 15);
        if (env && env->type == J_ARR) fprintf(c, "song_%s_env };\n\n", id);
        else fprintf(c, "0 };\n\n");
    }
    free(mel.note); free(mel.dur); free(bass.note); free(bass.dur);
    return rc;
}

static int emit_phrase(FILE *c, const jval *a, const char *id, const char *dir, char *err, size_t errlen)
{
    uint8_t codes[512];
    int n = 0;
    const jval *cl = json_get(a, "codes");
    if (cl && cl->type == J_ARR && cl->n) {
        for (int i = 0; i < cl->n && n < 511; i++) {
            const jval *v = &cl->kids[i];
            int code = v->type == J_STR && !isdigit((unsigned char)v->str[0]) ? speech_code(v->str) : json_as_int(v, -1);
            if (code < 0 || code > 255) { snprintf(err, errlen, "phrase %s: unknown code %s", id, v->str ? v->str : "?"); return -1; }
            codes[n++] = (uint8_t)code;
        }
    } else {
        n = speech_from_text(json_str(a, "text", ""), codes, 510);
    }
    fprintf(c, "static const uint8_t phrase_%s[] = {", id);
    for (int i = 0; i < n; i++) fprintf(c, "%d,", codes[i]);
    fprintf(c, "0xFF};\n\n");
    const char *wav = json_str(a, "wav", NULL);
    if (wav) {
        char path[1200];
        uint8_t *d;
        size_t len;
        int rate = json_int(a, "rate", 6000);
        snprintf(path, sizeof path, "%s/%s", dir, wav);
        if (voice_encode(path, rate, &d, &len, err, errlen)) return -1;
        fprintf(c, "static const uint8_t pcm_%s[%zu] = {", id, len);
        for (size_t i = 0; i < len; i++) fprintf(c, "%s%d", i ? "," : "", d[i]);
        /* the driver counter advances freq per 20 kHz tick, 2^20 per sample */
        fprintf(c, "};\nstatic const a26_sample sample_%s = { pcm_%s, %zu, %uu };\n\n",
                id, id, len, (unsigned)((uint64_t)rate * 1048576u / 20000u));
        free(d);
    }
    return 0;
}

static int cmp_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* ---- scenes (RAD) ------------------------------------------------------------ */
/* the values match the enums of sdk/arm/a26.h */
enum { SB_STATIC, SB_PLAYER, SB_PLAYER_H, SB_PLAYER_V, SB_PADDLE, SB_PATROL_H, SB_PATROL_V, SB_BOUNCE, SB_CHASE, SB_RANDOM, SB_FALL, SB_PLATFORM, SB_MARCH, SB_BALL, SB_FOLLOW_BALL, SB_PADDLE_V };
enum { SR_HERO, SR_ENEMY, SR_ITEM, SR_GOAL, SR_DECOR, SR_HERO2 };
enum { SS_NONE, SS_UP, SS_DOWN, SS_FOLLOW, SS_RIGHT, SS_SIDE };
#define SCENE_SCREENS 8
enum { SW_END = 6, SW_BRICKS };
#define SCENE_SOUNDS 6
const char *const scene_behaviors[] = { "static", "player", "player_h", "player_v", "paddle", "patrol_h", "patrol_v",
                                        "bounce", "chase", "random", "fall", "platform", "march", "ball", "follow_ball",
                                        "paddle_v", NULL };
const char *const scene_roles[] = { "hero", "enemy", "item", "goal", "decor", "hero2", NULL };
const char *const scene_wins[] = { "none", "collect_all", "destroy_all", "score", "time", "goal", "reach_end", "clear_bricks", NULL };
const char *const scene_players[] = { "one", "coop", "versus", NULL };
const char *const scene_scrolls[] = { "none", "up", "down", "follow", "right", "follow_side", NULL };
const char *const scene_shots[] = { "none", "up", "down", "facing", "aimed", "right", "left", NULL };
const char *const scene_sounds[] = { "shoot", "pickup", "hit", "die", "win", "start", NULL };
const char *const rule_whens[] = { "start", "touch", "shot", "fire", "die", "every", "score", "time_left", "left", NULL };
const char *const rule_dos[] = { "add_score", "add_lives", "add_time", "win", "lose_life", "go_to", "spawn", "destroy",
                                 "faster", "move_as", "look_like", "sound", "say", "music", "background", "walls", "message", NULL };

static int name_index(const char *const *names, const char *v)
{
    for (int i = 0; names[i]; i++) if (!strcmp(names[i], v)) return i;
    return -1;
}

static void list_names(char *out, size_t n, const char *const *names)
{
    out[0] = 0;
    for (int i = 0; names[i]; i++) snprintf(out + strlen(out), n - strlen(out), "%s%s", i ? ", " : "", names[i]);
}

/* index of an asset in the table of its kind (tables follow file order) */
static int ent_index(const entry *ents, int ne, const char *kind, const char *name, char *avail, size_t alen)
{
    char id[64];
    int idx = 0;
    lower_id(id, name, sizeof id);
    if (avail) avail[0] = 0;
    for (int i = 0; i < ne; i++) {
        if (strcmp(ents[i].kind, kind)) continue;
        if (!strcmp(ents[i].name, id)) return idx;
        if (avail) snprintf(avail + strlen(avail), alen - strlen(avail), "%s%s", idx ? ", " : "", ents[i].name);
        idx++;
    }
    return -1;
}

static int scene_enum(const jval *a, const char *key, const char *const *names, const char *def,
                      const char *where, char *err, size_t errlen)
{
    const char *v = json_str(a, key, def);
    int k = name_index(names, v);
    if (k < 0) {
        char l[256];
        list_names(l, sizeof l, names);
        snprintf(err, errlen, "%s: %s \"%s\" is not one of: %s", where, key, v, l);
    }
    return k;
}

/* "rules": [{ "when": "touch", "who": "key", "do": "destroy", "target": "door" }, ...]
 * n is the number of the condition, value (or name, for an asset, a scene
 * or a behavior; text for a message) the one of the action. */
enum { RW_START, RW_TOUCH, RW_SHOT, RW_FIRE, RW_DIE, RW_EVERY, RW_SCORE, RW_TIME, RW_LEFT };
enum { RD_SCORE, RD_LIVES, RD_TIME, RD_WIN, RD_LOSE, RD_GOTO, RD_SPAWN, RD_DESTROY, RD_SPEED, RD_MOVE, RD_SPRITE,
       RD_SOUND, RD_SAY, RD_MUSIC, RD_BG, RD_WALLS, RD_MESSAGE };

int rule_needs_who(int when) { return when == RW_TOUCH || when == RW_SHOT || when == RW_LEFT; }
int rule_needs_n(int when) { return when >= RW_EVERY; }
int rule_needs_target(int act) { return act >= RD_SPAWN && act <= RD_SPRITE; }

static int actor_index(const jval *a, const char *name)
{
    const jval *actors = json_get(a, "actors");
    for (int i = 0; i < actors->n; i++) if (!strcmp(json_str(&actors->kids[i], "name", ""), name)) return i;
    return -1;
}

static int emit_rules(FILE *c, const jval *a, const char *id, const entry *ents, int ne, char scenes[][64], int nscenes,
                      char *err, size_t errlen)
{
    const jval *rl = json_get(a, "rules");
    if (!rl || rl->type != J_ARR || !rl->n) return 0;
    if (rl->n > 16) { snprintf(err, errlen, "scene %s: %d rules, at most 16", id, rl->n); return -1; }
    fprintf(c, "static const a26_rule scene_%s_rules[] = {\n", id);
    for (int i = 0; i < rl->n; i++) {
        const jval *r = &rl->kids[i];
        char where[96], avail[512] = "", text[7] = "";
        snprintf(where, sizeof where, "scene %s, rule %d", id, i + 1);
        int when = scene_enum(r, "when", rule_whens, "", where, err, errlen);
        if (when < 0) return -1;
        int act = scene_enum(r, "do", rule_dos, "", where, err, errlen);
        if (act < 0) return -1;
        int who = 0xFF, target = 0, value = json_int(r, "value", act <= RD_TIME || act == RD_SPEED ? 1 : 0);
        const char *wn = json_str(r, "who", ""), *tn = json_str(r, "target", ""), *name = json_str(r, "name", "");
        if ((*wn || when == RW_LEFT) && rule_needs_who(when) && (who = actor_index(a, wn)) < 0) {
            snprintf(err, errlen, "%s: no actor named \"%s\"", where, wn);
            return -1;
        }
        if (rule_needs_target(act) && (target = actor_index(a, tn)) < 0) {
            snprintf(err, errlen, "%s: %s: no actor named \"%s\"", where, rule_dos[act], tn);
            return -1;
        }
        const char *kind = act == RD_SPRITE ? "sprite" : act == RD_SOUND ? "sfx" : act == RD_SAY ? "phrase" : act == RD_MUSIC ? "song" : NULL;
        if (kind) {
            value = ent_index(ents, ne, kind, name, avail, sizeof avail);
            if (value < 0 && !(act == RD_MUSIC && !*name)) {
                snprintf(err, errlen, "%s: no %s named \"%s\" (%s)", where, kind, name, avail[0] ? avail : "there are none");
                return -1;
            }
        } else if (act == RD_GOTO) {
            value = -1;
            for (int k = 0; k < nscenes; k++) if (!strcmp(scenes[k], name)) value = k;
            if (value < 0) { snprintf(err, errlen, "%s: no scene named \"%s\"", where, name); return -1; }
        } else if (act == RD_MOVE) {
            if ((value = name_index(scene_behaviors, name)) < 0) {
                snprintf(err, errlen, "%s: \"%s\" is not a way to move", where, name);
                return -1;
            }
        } else if (act == RD_MESSAGE) {
            const char *t = json_str(r, "text", "");
            for (int k = 0; k < 6 && t[k] && t[k] != '"' && t[k] != '\\'; k++) text[k] = (char)toupper((unsigned char)t[k]);
        }
        fprintf(c, "    { %d, %d, %d, %d, %d, %d, \"%s\" },\n", when, who, json_int(r, "n", 1), act, target, value, text);
    }
    fprintf(c, "};\n");
    return rl->n;
}

/* A level that scrolls sideways: "screens" lists playfields of 40 columns, the
 * same height, side by side. They become one map of rows * 5 * screens bytes. */
static int emit_screens(FILE *c, const jval *a, const char *id, const char *dir, int *rows, int *rh, char *err, size_t errlen)
{
    const jval *l = json_get(a, "screens");
    static uint8_t map[64][SCENE_SCREENS * 5];
    int n = l && l->type == J_ARR ? l->n : 0;
    if (n < 2 || n > SCENE_SCREENS) { snprintf(err, errlen, "scene %s: to scroll sideways, \"screens\" lists 2 to %d playfields", id, SCENE_SCREENS); return -1; }
    memset(map, 0, sizeof map);
    for (int s = 0; s < n; s++) {
        char pid[64], path[1100];
        lower_id(pid, l->kids[s].str ? l->kids[s].str : "", sizeof pid);
        snprintf(path, sizeof path, "%s/assets/%s.json", dir, pid);
        jval *pf = json_load(path, err, errlen);
        if (!pf) { snprintf(err, errlen, "scene %s: no playfield asset \"%s\" (assets/%s.json)", id, pid, pid); return -1; }
        const jval *pr = json_get(pf, "rows");
        int nr = pr && pr->type == J_ARR ? pr->n : 0, h = json_int(pf, "row_height", 8);
        const char *bad = json_int(pf, "width", 16) != 40 ? "needs 40 columns" : nr < 1 || nr > 64 ? "needs 1 to 64 rows" :
                          s && (nr != *rows || h != *rh) ? "needs the rows and the height of the first screen" : NULL;
        if (bad) { snprintf(err, errlen, "scene %s: playfield \"%s\" %s", id, pid, bad); json_free(pf); return -1; }
        *rows = nr;
        *rh = h;
        for (int r = 0; r < nr; r++) {
            const char *t = pr->kids[r].str ? pr->kids[r].str : "";
            for (int x = 0; x < 40 && t[x]; x++) if (t[x] != '.' && t[x] != ' ' && t[x] != '0') map[r][s * 5 + x / 8] |= (uint8_t)(0x80 >> (x & 7));
        }
        json_free(pf);
    }
    fprintf(c, "static const uint8_t scene_%s_map[] = {", id);
    for (int r = 0; r < *rows; r++)
        for (int k = 0; k < n * 5; k++) fprintf(c, "%s0x%02X", k ? "," : r ? ",\n    " : "\n    ", map[r][k]);
    fprintf(c, "\n};\n");
    return n;
}

static int emit_scene(FILE *c, FILE *h, const jval *a, const char *id, const char *ID, const char *dir,
                      const entry *ents, int ne, char scenes[][64], int nscenes, const a26_project *p,
                      char *err, size_t errlen)
{
    const jval *actors = json_get(a, "actors");
    char where[160], avail[512];
    int rows = p->lines - 1;
    if (!actors || actors->type != J_ARR || !actors->n) { snprintf(err, errlen, "scene %s: no \"actors\"", id); return -1; }
    if (actors->n > 24) { snprintf(err, errlen, "scene %s: %d actors, at most 24 kinds", id, actors->n); return -1; }
    /* without a playfield there is nothing to test */
    int scene_walls = json_int(a, "walls", json_str(a, "playfield", "")[0] || json_get(a, "screens") || json_int(a, "pf0", 0)), heroes[2] = { 0, 0 };

    fprintf(c, "static const a26_actor_def scene_%s_actors[] = {\n", id);
    for (int i = 0; i < actors->n; i++) {
        const jval *ac = &actors->kids[i];
        const char *aname = json_str(ac, "name", "");
        char aid[64], AID[64];
        snprintf(where, sizeof where, "scene %s, actor %d (%s)", id, i + 1, aname[0] ? aname : "no name");
        const char *spr = json_str(ac, "sprite", NULL);
        if (!spr) { snprintf(err, errlen, "%s: no \"sprite\"", where); return -1; }
        int si = ent_index(ents, ne, "sprite", spr, avail, sizeof avail);
        if (si < 0) { snprintf(err, errlen, "%s: no sprite named \"%s\" (sprites: %s)", where, spr, avail[0] ? avail : "none"); return -1; }
        int b = scene_enum(ac, "behavior", scene_behaviors, "static", where, err, errlen);
        if (b < 0) return -1;
        int r = scene_enum(ac, "role", scene_roles,
                           b == SB_PLAYER || b == SB_PLAYER_H || b == SB_PLAYER_V || b == SB_PADDLE || b == SB_PADDLE_V || b == SB_PLATFORM ? "hero" : b == SB_BALL ? "decor" : b == SB_FOLLOW_BALL ? "hero2" : "enemy", where, err, errlen);
        if (r < 0) return -1;
        heroes[0] += r == SR_HERO;
        heroes[1] += r == SR_HERO2;
        int sh = scene_enum(ac, "shoot", scene_shots, "none", where, err, errlen);
        if (sh < 0) return -1;
        int count = json_int(ac, "count", 1);
        if (count < 1 || count > 24) { snprintf(err, errlen, "%s: count %d, 1..24", where, count); return -1; }
        int speed = json_int(ac, "speed", 1);
        if (speed < 1 || speed > 8) { snprintf(err, errlen, "%s: speed %d, 1..8", where, speed); return -1; }
        int flags = (json_int(ac, "respawn", 0) ? 1 : 0) | (json_int(ac, "animate", 0) ? 2 : 0) |
                    (json_int(ac, "walls", scene_walls && b != SB_FALL && b != SB_PADDLE && b != SB_PADDLE_V && b != SB_PLATFORM && b != SB_MARCH) ? 4 : 0);
        fprintf(c, "    { %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, 0x%02X, %d, %d, %d },\n",
                si, b, r, count, json_int(ac, "x", 76), json_int(ac, "y", rows / 2),
                json_int(ac, "sx", json_int(ac, "spacing_x", 16)), json_int(ac, "sy", json_int(ac, "spacing_y", 0)),
                speed, sh, json_int(ac, "fire_rate", 4), json_int(ac, "color", 0) & 0xFE,
                json_int(ac, "points", r == SR_ITEM ? 10 : r == SR_ENEMY ? 50 : 0), flags, json_int(ac, "hits", 1));
        if (aname[0]) {
            lower_id(aid, aname, sizeof aid);
            upper_id(AID, aid, sizeof AID);
            fprintf(h, "#define ACTOR_%s_%s %d\n", ID, AID, i);
        }
    }
    fprintf(c, "};\n");

    snprintf(where, sizeof where, "scene %s", id);
    int scroll = scene_enum(a, "scroll", scene_scrolls, "none", where, err, errlen), sideways = scroll >= SS_RIGHT, screens = 1;
    if (scroll < 0) return -1;
    const char *pfn = sideways ? NULL : json_str(a, "playfield", NULL);
    char pf16[80] = "0", pf40[80] = "0";
    int pf_rows = 0, pf_rh = 8;
    if (pfn && *pfn) {
        char pid[64], path[1100];
        lower_id(pid, pfn, sizeof pid);
        snprintf(path, sizeof path, "%s/assets/%s.json", dir, pid);
        jval *pf = json_load(path, err, errlen);
        if (!pf) { snprintf(err, errlen, "scene %s: no playfield asset \"%s\" (assets/%s.json)", id, pfn, pid); return -1; }
        const jval *pr = json_get(pf, "rows");
        pf_rows = pr && pr->type == J_ARR ? pr->n : 0;
        pf_rh = json_int(pf, "row_height", 8);
        int wide = json_int(pf, "width", 16) == 40;
        json_free(pf);
        if (wide != p->asym) {
            snprintf(err, errlen, "scene %s: playfield \"%s\" has %d columns but the project uses the %s playfield",
                     id, pfn, wide ? 40 : 16, p->asym ? "asymmetric (40 columns)" : "symmetric (16 columns)");
            return -1;
        }
        snprintf(wide ? pf40 : pf16, 80, "pf_%s", pid);
    }
    if (sideways) {
        if (!p->asym) { snprintf(err, errlen, "%s: to scroll sideways the project needs playfield = \"asymmetric\" (40 columns)", where); return -1; }
        if ((screens = emit_screens(c, a, id, dir, &pf_rows, &pf_rh, err, errlen)) < 0) return -1;
        snprintf(pf40, sizeof pf40, "scene_%s_map", id);
        if (pf_rh < 2 || (pf_rh & (pf_rh - 1))) { snprintf(err, errlen, "%s: the screens need rows of 2, 4, 8, 16, 32 or 64 lines", where); return -1; }
    }
    int next = -1, music = -1;
    const char *nx = json_str(a, "next", "");
    if (*nx) {
        char nid[64];
        lower_id(nid, nx, sizeof nid);
        for (int i = 0; i < nscenes; i++) if (!strcmp(scenes[i], nid)) next = i;
        if (next < 0) { snprintf(err, errlen, "scene %s: next scene \"%s\" does not exist", id, nx); return -1; }
    }
    const char *mu = json_str(a, "music", "");
    if (*mu && (music = ent_index(ents, ne, "song", mu, avail, sizeof avail)) < 0) {
        snprintf(err, errlen, "scene %s: no song named \"%s\" (songs: %s)", id, mu, avail[0] ? avail : "none");
        return -1;
    }
    int sfx[SCENE_SOUNDS];
    const jval *sj = json_get(a, "sfx");
    for (int k = 0; k < SCENE_SOUNDS; k++) {
        const char *sn = sj ? json_str(sj, scene_sounds[k], "") : "";
        sfx[k] = -1;
        if (*sn && (sfx[k] = ent_index(ents, ne, "sfx", sn, avail, sizeof avail)) < 0) {
            snprintf(err, errlen, "scene %s: sfx.%s: no sound effect named \"%s\" (sfx: %s)", id, scene_sounds[k], sn, avail[0] ? avail : "none");
            return -1;
        }
    }
    int nrules = emit_rules(c, a, id, ents, ne, scenes, nscenes, err, errlen);
    if (nrules < 0) return -1;
    char rules[96] = "0";
    if (nrules) snprintf(rules, sizeof rules, "scene_%s_rules", id);
    snprintf(where, sizeof where, "scene %s", id);
    int win = scene_enum(a, "win", scene_wins, "none", where, err, errlen);
    if (win < 0) return -1;
    int players = scene_enum(a, "players", scene_players, "one", where, err, errlen);
    if (players < 0) return -1;
    if (players && !heroes[1]) {
        snprintf(err, errlen, "%s: players \"%s\" needs an actor with the role \"hero2\" for the second player", where, scene_players[players]);
        return -1;
    }
    if (players && !heroes[0]) { snprintf(err, errlen, "%s: two players, but no actor has the role \"hero\"", where); return -1; }
    int speed = json_int(a, "scroll_speed", 8), top = json_int(a, "top", 12), bottom = json_int(a, "bottom", rows - 12);
    if (speed < 1 || speed > 64) { snprintf(err, errlen, "%s: scroll_speed %d, 1..64 (lines or pixels per 16 frames)", where, speed); return -1; }
    if (scroll && !sideways) {
        if (!pf_rows) { snprintf(err, errlen, "%s: scrolling needs a playfield", where); return -1; }
        if (pf_rows > 255 || pf_rh > 64 || (pf_rh & (pf_rh - 1))) {
            snprintf(err, errlen, "%s: a scrolling playfield has rows of 2, 4, 8, 16, 32 or 64 lines (\"%s\" has %d) and at most 255 rows", where, pfn, pf_rh);
            return -1;
        }
        if (pf_rows * pf_rh <= bottom - top) {
            snprintf(err, errlen, "%s: \"%s\" is %d lines high and the arena %d: nothing to scroll, add rows to the playfield",
                     where, pfn, pf_rows * pf_rh, bottom - top);
            return -1;
        }
        if (p->asym && ((top & 1) || pf_rh < 2)) { snprintf(err, errlen, "%s: \"top\" must be even to scroll 40 columns", where); return -1; }
    }
    if (win == SW_END && scroll != SS_UP && scroll != SS_DOWN && scroll != SS_RIGHT) {
        snprintf(err, errlen, "%s: win \"reach_end\" is for scroll \"up\", \"down\" or \"right\"; use a goal actor instead", where);
        return -1;
    }
    int bricks = json_int(a, "bricks", win == SW_BRICKS ? 2 : 0), loop = json_int(a, "loop", 0) != 0;
    if (bricks && (!pf_rows || scroll || (bricks != 1 && bricks != 2 && bricks != 4 && bricks != 8))) {
        snprintf(err, errlen, "%s: \"bricks\" is how many columns one has, 1, 2, 4 or 8, in a playfield that does not scroll", where);
        return -1;
    }
    if (loop && scroll != SS_UP && scroll != SS_DOWN) { snprintf(err, errlen, "%s: \"loop\" is for scroll \"up\" or \"down\"", where); return -1; }
    const char *mode = json_str(a, "pf_mode", "reflect");
    char title[7] = { 0 };
    const char *tt = json_str(a, "title", id);
    for (int k = 0; k < 6 && tt[k]; k++) title[k] = (char)toupper((unsigned char)tt[k]);
    fprintf(c, "static const a26_scene scene_%s = {\n    scene_%s_actors, %d, 0x%02X, 0x%02X, %d, 0x%02X, %s, %s, %d, %d, %d,\n"
               "    %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d,\n    { %d, %d, %d, %d, %d, %d }, \"%s\", %s, %d, %d, %d, %d, %d, %d, %d, %d\n};\n\n",
            id, id, actors->n, json_int(a, "background", 0) & 0xFE, json_int(a, "pf_color", 0x0E) & 0xFE,
            strcmp(mode, "repeat") ? 1 : 0, json_int(a, "pf0", 0) & 0xF0, pf16, pf40, pf_rows, pf_rh, json_int(a, "pf_y", 0),
            top, bottom, json_int(a, "left", 8), json_int(a, "right", 152),
            json_int(a, "lives", 3), win, json_int(a, "hud", 1), next, music, json_int(a, "time", 0), json_int(a, "win_score", 100),
            sfx[0], sfx[1], sfx[2], sfx[3], sfx[4], sfx[5], title, rules, nrules, players, scroll, speed, screens * 5, bricks, loop, json_int(a, "pits", 0) != 0);
    return 0;
}

int assets_build(const char *dir, const a26_project *p, char *err, size_t errlen)
{
    char path[1024], *names[512];
    entry ents[512];
    char scenes[32][64];
    int scene_files[32], nsc = 0, first = 0;
    int nn = 0, ne = 0, rc = 0;
    uint8_t notes[128][2];
    DIR *d;
    struct dirent *e;
    FILE *c, *h;

    snprintf(path, sizeof path, "%s/assets", dir);
    if ((d = opendir(path))) {
        while ((e = readdir(d)) && nn < 512)
            if (strlen(e->d_name) > 5 && !strcmp(e->d_name + strlen(e->d_name) - 5, ".json"))
                names[nn++] = strdup(e->d_name);
        closedir(d);
    }
    qsort(names, (size_t)nn, sizeof *names, cmp_names);

    snprintf(path, sizeof path, "%s/build/assets.c", dir);
    c = fopen(path, "w");
    snprintf(path, sizeof path, "%s/build/assets.h", dir);
    h = fopen(path, "w");
    if (!c || !h) { snprintf(err, errlen, "cannot write build/assets.*"); return -1; }
    fprintf(h, "/* Generated by a26 assets - do not edit. %s */\n#ifndef ASSETS_H\n#define ASSETS_H\n#include \"a26.h\"\n\n", A26_COPYRIGHT);
    fprintf(c, "/* Generated by a26 assets - do not edit. %s */\n#include \"assets.h\"\n\n", A26_COPYRIGHT);

    for (int i = 0; i < nn && !rc; i++) {
        char id[64], ID[64];
        const char *type, *name;
        jval *a;
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[i]);
        if (!(a = json_load(path, err, errlen))) {
            char tmp[256];
            snprintf(tmp, sizeof tmp, "assets/%s: %s", names[i], err);
            snprintf(err, errlen, "%s", tmp);
            rc = -1;
            break;
        }
        type = json_str(a, "type", "");
        name = json_str(a, "name", names[i]);
        lower_id(id, name, sizeof id);
        if (strstr(id, "_json")) *strstr(id, "_json") = 0;
        upper_id(ID, id, sizeof ID);
        if (!strcmp(type, "sprite")) {
            char sid[80];
            snprintf(sid, sizeof sid, "spr_%s", id);
            rc = emit_sprite(c, a, sid, err, errlen);
        }
        else if (!strcmp(type, "playfield")) rc = emit_playfield(c, h, a, id, ID, err, errlen);
        else if (!strcmp(type, "sfx")) rc = emit_sfx(c, a, id, err, errlen);
        else if (!strcmp(type, "logo")) rc = emit_logo(c, a, id, err, errlen);
        else if (!strcmp(type, "song")) { rc = emit_song(c, a, id, err, errlen);
        } else if (!strcmp(type, "phrase")) rc = emit_phrase(c, a, id, dir, err, errlen);
        else if (!strcmp(type, "scene")) {
            /* compiled after every other asset: scenes refer to them by name */
            if (nsc < 32) { snprintf(scenes[nsc], 64, "%s", id); scene_files[nsc++] = i; }
            else { snprintf(err, errlen, "more than 32 scenes"); rc = -1; }
        }
        else { snprintf(err, errlen, "assets/%s: unknown type \"%s\"", names[i], type); rc = -1; }
        if (!rc && strcmp(type, "playfield") && strcmp(type, "scene")) {
            snprintf(ents[ne].kind, sizeof ents[ne].kind, "%s", type);
            snprintf(ents[ne].name, sizeof ents[ne].name, "%s", id);
            ents[ne].has_wav = json_str(a, "wav", NULL) != NULL;
            ne++;
        }
        json_free(a);
    }

    for (int k = 0; k < nsc && !rc; k++) {
        char ID[64];
        jval *a;
        snprintf(path, sizeof path, "%s/assets/%s", dir, names[scene_files[k]]);
        if (!(a = json_load(path, err, errlen))) { rc = -1; break; }
        upper_id(ID, scenes[k], sizeof ID);
        if (json_int(a, "start", 0)) first = k;
        rc = emit_scene(c, h, a, scenes[k], ID, dir, ents, ne, scenes, nsc, p, err, errlen);
        json_free(a);
    }
    if (!rc) {
        if (nsc) fprintf(c, "const a26_scene *const a26_scenes[] = {");
        fprintf(h, "enum {");
        for (int k = 0; k < nsc; k++) {
            char ID[64];
            upper_id(ID, scenes[k], sizeof ID);
            fprintf(c, "%s&scene_%s", k ? ", " : " ", scenes[k]);
            fprintf(h, "%sSCENE_%s", k ? ", " : " ", ID);
        }
        if (nsc) fprintf(c, " };\n");
        fprintf(h, "%sSCENE_COUNT };\n", nsc ? ", " : " ");
        if (nsc) fprintf(c, "const int a26_first_scene = %d;\n", first);
        /* a26 build --scene s: the first scene_start() goes to s */
        const char *ts = getenv("A26_TEST_SCENE");
        if (ts && *ts) {
            char tid[64];
            int k = -1;
            lower_id(tid, ts, sizeof tid);
            for (int i = 0; i < nsc; i++) if (!strcmp(scenes[i], tid)) k = i;
            if (k < 0) { snprintf(err, errlen, "--scene: no scene named \"%s\"", ts); rc = -1; }
            else fprintf(c, "const int a26_test_scene = %d;\n", k);
        }
    }
    if (!rc) {
        static const struct { const char *kind, *prefix, *table, *ctype, *var; } t[] = {
            { "sprite", "SPR", "a26_sprites", "a26_gfx", "spr_" },
            { "sfx", "SFX", "a26_sfx", "a26_sfx_frame", "sfx_" },
            { "song", "SONG", "a26_songs", "a26_song", "song_" },
            { "phrase", "PHRASE", "a26_phrases", "uint8_t", "phrase_" },
            { "logo", "LOGO", "a26_logos", "a26_logo", "logo_" },
        };
        for (int k = 0; k < 5; k++) {
            int idx = 0;
            fprintf(c, "const %s *const %s[] = {", t[k].ctype, t[k].table);
            fprintf(h, "enum {");
            for (int i = 0; i < ne; i++) {
                char ID[64];
                if (strcmp(ents[i].kind, t[k].kind)) continue;
                upper_id(ID, ents[i].name, sizeof ID);
                fprintf(c, "%s%s%s%s", idx ? ", " : " ", (k == 0 || k == 2 || k == 4) ? "&" : "", t[k].var, ents[i].name);
                fprintf(h, "%s%s_%s", idx ? ", " : " ", t[k].prefix, ID);
                idx++;
            }
            fprintf(c, "%s};\n", idx ? " " : " 0 ");
            fprintf(h, "%s%s_COUNT };\n", idx ? ", " : " ", t[k].prefix);
        }
        /* digital speech: one entry per phrase, NULL without a "wav" */
        fprintf(c, "const a26_sample *const a26_phrase_samples[] = {");
        int np = 0;
        for (int i = 0; i < ne; i++) {
            if (strcmp(ents[i].kind, "phrase")) continue;
            fprintf(c, "%s%s%s", np++ ? ", " : " ", ents[i].has_wav ? "&sample_" : "0", ents[i].has_wav ? ents[i].name : "");
        }
        fprintf(c, "%s};\n", np ? " " : " 0 ");
        tia_tuning(!strcmp(p->standard, "PAL"), notes);
        fprintf(c, "\n/* TIA tuning, %s: MIDI note -> AUDC, AUDF */\nconst uint8_t a26_notes[][2] = {", p->standard);
        for (int n = 0; n < 128; n++) fprintf(c, "%s{%d,%d}", n ? "," : "", notes[n][0], notes[n][1]);
        fprintf(c, "};\n");
    }
    fprintf(h, "\n#endif\n");
    fclose(c);
    fclose(h);
    for (int i = 0; i < nn; i++) free(names[i]);
    return rc;
}
