/*
 * emu_test.c - runs a ROM on the emulator and checks the frame length and,
 * with --avox, the AtariVox test cartridge results.
 *   emu_test rom.bin [--avox] [--pal] [--frames n] [--voice] [--pixel x y color]...
 *            [--paddle n value] [--keys mask] [--ppm file]
 *   --voice   the audio must change while the cartridge shows a red background
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a26emu.h"

int main(int argc, char **argv)
{
    static unsigned char rom[32768];
    int frames = 240, avox = 0, bad = 0, want = 262, voice = 0, voiced = 0, npix = 0;
    int pix[8][3], keys = -1, pad[2] = { 128, 128 };
    const char *ppm = 0;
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
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        if (!strcmp(argv[i], "--ppm") && i + 1 < argc) ppm = argv[++i];
        if (!strcmp(argv[i], "--keys") && i + 1 < argc) keys = (int)strtol(argv[++i], NULL, 0);
        if (!strcmp(argv[i], "--paddle") && i + 2 < argc) { pad[atoi(argv[i + 1]) & 1] = atoi(argv[i + 2]); i += 2; }
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (a26emu_load(rom, n)) return 2;
    a26emu_paddle(0, pad[0]);
    a26emu_paddle(1, pad[1]);
    if (keys >= 0) a26emu_keypad(1, (uint16_t)keys);
    unsigned char speech[256];
    int ns = 0;
    for (int i = 0; i < frames; i++) {
        int l = a26emu_frame();
        if (i > 1 && l != want) { printf("frame %d: %d lines\n", i, l); bad++; }
        ns += a26emu_speech(speech + ns, (int)sizeof speech - ns);
        static short au[4096];
        int na = a26emu_audio(au, 4096), changes = 0;
        for (int k = 1; k < na; k++) changes += au[k] != au[k - 1];
        if (voice && a26emu_framebuffer()[160 * 120 + 100] == 0x44 && changes > 10) voiced++;
    }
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
    printf("%s: %s\n", argv[1], bad ? "FAIL" : "ok");
    return bad != 0;
}
