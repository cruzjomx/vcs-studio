/*
 * emu_test.c - runs a ROM on the emulator and checks the frame length and,
 * with --avox, the AtariVox test cartridge results.
 *   emu_test rom.bin [--avox] [--pal] [--frames n] [--voice] [--pixel x y color]...
 *            [--paddle n value] [--keys mask] [--ppm file]
 *            [--input from to keys1 keys2]... [--eep file]
 *   --input   joysticks held from one frame to another: U D L R F, - for none,
 *             and S (SELECT) in keys1
 *   --eep     the EEPROM is read from the file, if it exists, and saved there
 *   --say     the AtariVox must receive n bytes at least
 *   --rows    file with 22 rows of 32 columns: the Classic playfield must be
 *             exactly that in every frame
 *   --voice   the audio must change while the cartridge shows a red background
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a26emu.h"

static char rows[22][40];
static int nrows;

/* pixels of the wide playfield that are wrong if it begins in line y0 */
static int rows_wrong(int y0)
{
    int n = 0, ink = a26emu_framebuffer()[y0 * 160 + 16];    /* the first row is full */
    if (!ink) return 128 * 8;
    for (int y = 0; y < nrows * 8; y++)
        for (int x = 0; x < 128; x++)
            n += (a26emu_framebuffer()[(y0 + y) * 160 + 16 + x] == ink) != (rows[y / 8][x / 4] == 'X');
    return n;
}

int main(int argc, char **argv)
{
    static unsigned char rom[32768];
    int frames = 240, avox = 0, bad = 0, want = 262, voice = 0, voiced = 0, npix = 0, say = 0;
    int pix[8][3], keys = -1, pad[2] = { 128, 128 };
    const char *ppm = 0, *eep = 0;
    struct { int from, to; const char *k[2]; } in[24];
    int nin = 0, top = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--avox")) avox = 1;
        if (!strcmp(argv[i], "--pal")) want = 312;
        if (!strcmp(argv[i], "--voice")) voice = 1;
        if (!strcmp(argv[i], "--pixel") && i + 3 < argc && npix < 8) {
            pix[npix][0] = atoi(argv[i + 1]);
            pix[npix][1] = atoi(argv[i + 2]);
            pix[npix][2] = (int)strtol(argv[i + 3], NULL, 0);
            npix++;
            i += 3;
        }
        if (!strcmp(argv[i], "--rows") && i + 1 < argc) {
            FILE *r = fopen(argv[++i], "r");
            while (r && nrows < 22 && fscanf(r, "%39s", rows[nrows]) == 1) nrows++;
            if (r) fclose(r);
        }
        if (!strcmp(argv[i], "--say") && i + 1 < argc) say = atoi(argv[++i]);
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        if (!strcmp(argv[i], "--eep") && i + 1 < argc) eep = argv[++i];
        if (!strcmp(argv[i], "--ppm") && i + 1 < argc) ppm = argv[++i];
        if (!strcmp(argv[i], "--input") && i + 4 < argc && nin < 24) {
            in[nin].from = atoi(argv[i + 1]);
            in[nin].to = atoi(argv[i + 2]);
            in[nin].k[0] = argv[i + 3];
            in[nin++].k[1] = argv[i + 4];
            i += 4;
        }
        if (!strcmp(argv[i], "--keys") && i + 1 < argc) keys = (int)strtol(argv[++i], NULL, 0);
        if (!strcmp(argv[i], "--paddle") && i + 2 < argc) { pad[atoi(argv[i + 1]) & 1] = atoi(argv[i + 2]); i += 2; }
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (a26emu_load(rom, n)) return 2;
    if (eep && (f = fopen(eep, "rb"))) {
        if (fread(a26emu_eeprom(), 1, 32768, f) != 32768) return 2;
        fclose(f);
    }
    a26emu_paddle(0, pad[0]);
    a26emu_paddle(1, pad[1]);
    if (keys >= 0) a26emu_keypad(1, (uint16_t)keys);
    unsigned char speech[256];
    int ns = 0;
    for (int i = 0; i < frames; i++) {
        if (nin) {
            int sw = 0xFF, fire[2] = { 0, 0 }, con = 0x0B;
            for (int k = 0; k < nin; k++)
                for (int p = 0; p < 2 && i >= in[k].from && i < in[k].to; p++)
                    for (const char *q = in[k].k[p]; *q; q++) {
                        const char *d = strchr("UDLR", *q);
                        if (d) sw &= ~((0x10 << (d - "UDLR")) >> (p * 4));
                        if (*q == 'F') fire[p] = 1;
                        if (*q == 'S') con &= ~2;
                    }
            a26emu_input((uint8_t)sw, fire[0], fire[1], (uint8_t)con);
        }
        int l = a26emu_frame();
        if (i > 1 && l != want) { printf("frame %d: %d lines\n", i, l); bad++; }
        if (nrows && i == 5) for (top = 40; top < 110 && rows_wrong(top); top++) ;
        if (nrows && i >= 5 && rows_wrong(top)) { if (!bad++) printf("frame %d: playfield, %d pixels wrong\n", i, rows_wrong(top)); }
        ns += a26emu_speech(speech + ns, (int)sizeof speech - ns);
        static short au[4096];
        int na = a26emu_audio(au, 4096), changes = 0;
        for (int k = 1; k < na; k++) changes += au[k] != au[k - 1];
        if (voice && a26emu_framebuffer()[160 * 120 + 100] == 0x44 && changes > 10) voiced++;
    }
    if (a26emu_faults(0)) { printf("ARM faults: %u\n", a26emu_faults(0)); bad++; }
    if (eep && (f = fopen(eep, "wb"))) { fwrite(a26emu_eeprom(), 1, 32768, f); fclose(f); }
    if (ppm) a26emu_screenshot(ppm);
    if (voice && voiced < 10) { printf("digital speech: %d frames with sound\n", voiced); bad++; }
    for (int k = 0; k < npix; k++) {
        int c = a26emu_framebuffer()[160 * pix[k][1] + pix[k][0]];
        if (c != pix[k][2]) { printf("pixel %d,%d: %02X, want %02X\n", pix[k][0], pix[k][1], c, pix[k][2]); bad++; }
    }
    if (avox) {
        static const unsigned char want[] = { 183, 131, 146, 164 };
        unsigned char *ee = a26emu_eeprom() + 0x3000 + 50;
        for (int i = 0; i < 40; i++) if (ee[i] != (unsigned char)(i * 7 + 3)) { printf("EEPROM byte %d wrong\n", i); bad++; break; }
        if (ns != 4 || memcmp(speech, want, 4)) { printf("speech: %d bytes\n", ns); bad++; }
        int bg = a26emu_framebuffer()[160 * 120 + 100];
        if (bg != 0xC6) { printf("cartridge reports a mismatch (background %02X)\n", bg); bad++; }
    }
    if (ns < say) { printf("speech: %d bytes, want %d\n", ns, say); bad++; }
    if (a26emu_superchip_faults()) { printf("reads of write addresses of the Superchip: %d\n", a26emu_superchip_faults()); bad++; }
    printf("%s: %s\n", argv[1], bad ? "FAIL" : "ok");
    return bad != 0;
}
