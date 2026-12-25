/*
 * a26_kernel.c - 6507 side of every VCS Studio cartridge (compiled by cc2600).
 *
 * The 6507 does only what the ARM cannot: it races the beam, positions the
 * objects, writes the audio registers and talks to the AtariVox through the
 * joystick port. Everything else (game logic, drawing, sound sequencing,
 * band allocation) runs in the ARM runtime (sdk/arm).
 *
 * Frame layout (NTSC values, PAL in a26_config.h):
 *   3 lines VSYNC, VBLANK (timer), 1 + A26_ROWS kernel lines, OVERSCAN (timer)
 *   The kernel is a list of bands: 3 header lines (setup, P0, P1) + body.
 *
 * Kernel body line, cycle of the last write (HMOVE every line, Activision
 * style, so the left 8 pixels are always blanked):
 *   WSYNC 0  HMOVE 3  GRP0 8  GRP1 13  COLUP0 18  PF1 23  COLUP1 28  PF2 33
 *   [ENAM0 38  ENAM1 43  ENABL 48]  HMCLR  AUDV0  DEY/BNE   -> 46..61 cycles
 * AUDV0 receives AMPLITUDE on every body line and in the timer waits: the
 * CDFJ sample mode plays digital speech, and between phrases the ARM points
 * the sample at a constant block holding the music volume of channel 0.
 * Bands (normal and 48-pixel text) are drawn by a26_kernel.asm.
 * The P1 color for x < 16 and the missile/ball enables left of their write
 * point show the previous line's value; the runtime keeps that in mind.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "vcs.h"
#include "cdfj.h"
#include "a26_comm.h"
#include "a26_config.h"

/* Display data shared with the ARM. a26_comm must stay first (offset 0). */
display unsigned char a26_comm[A26_COMM_SIZE];
display unsigned char a26_bands[A26_MAX_BANDS * A26_BAND_FIELDS + 1];
display unsigned char a26_text48[A26_TEXT48_LINES * 7];
display unsigned char a26_grp0[A26_ROWS];
display unsigned char a26_grp1[A26_ROWS];
display unsigned char a26_col0[A26_ROWS];
display unsigned char a26_pf1[A26_ROWS];
display unsigned char a26_col1[A26_ROWS];
display unsigned char a26_pf2[A26_ROWS];
#if A26_MISSILES
display unsigned char a26_enam0[A26_ROWS];
display unsigned char a26_enam1[A26_ROWS];
display unsigned char a26_enabl[A26_ROWS];
#endif
#if A26_LINE_COLORS
display unsigned char a26_colpf[A26_ROWS];     /* streams */
display unsigned char a26_colbk[A26_ROWS];
display unsigned char a26_lpf[A26_ROWS];       /* ARM grid, not streamed */
display unsigned char a26_lbk[A26_ROWS];
#endif
#if A26_ASYM
display unsigned char a26_pf0l[A26_ROWS];      /* streams */
display unsigned char a26_pf0r[A26_ROWS];
display unsigned char a26_pf1r[A26_ROWS];
display unsigned char a26_pf2r[A26_ROWS];
display unsigned char a26_grid[A26_GRID_ROWS * 6];   /* ARM grid, 2 lines per row */
#endif
#if A26_PAD_ON
display unsigned char a26_paddles[A26_ROWS * A26_PADDLES];
#endif
#if !A26_ASYM
display unsigned char a26_pfa[A26_ROWS];       /* ARM playfield grid, not streamed */
display unsigned char a26_pfb[A26_ROWS];
#endif
display unsigned char a26_bandwork[A26_MAX_BANDS * 20 + 4];   /* ARM scratch */
#ifdef A26_HAS_SCENES
display unsigned char a26_actors[A26_ACTORS_SIZE];            /* scene engine */
#ifdef A26_SCROLLS
display unsigned char a26_clips[A26_CLIPS_SIZE];              /* sprites cut at the edges */
#endif
#ifdef A26_SAVES_SCORES
display unsigned char a26_best[A26_TABLE_SIZE];               /* best scores */
#endif
#endif
display unsigned char a26_user[A26_USER_DISPLAY];

unsigned char X, Y;
unsigned char a26_fn, a26_h, a26_t0, a26_t1, a26_c0, a26_c1;
unsigned char a26_pf0;                  /* PF0 of the frame, back after a text band */
unsigned char a26_avflags, a26_avspeech, a26_avstatus;
unsigned char a26_eehi, a26_eelo, a26_eelen;
unsigned char a26_avbuf[A26_EE_MAX];
unsigned char a26_key0, a26_key1;

/* Sends the input block and runs the ARM function in a26_fn. On return the
 * ARM has pointed DSCOMM at the output block. */
void a26_call_arm()
{
    CDFJ_SET_POINTER(0);
    *DSWRITE = a26_fn;
    *DSWRITE = *SWCHA;
    *DSWRITE = *INPT4;
    *DSWRITE = *INPT5;
    *DSWRITE = *SWCHB;
    *DSWRITE = a26_avstatus;
    for (X = 0; X != A26_EE_MAX; X++) *DSWRITE = a26_avbuf[X];
    *DSWRITE = a26_key0;
    *DSWRITE = a26_key1;
    a26_avstatus = a26_avstatus & A26_AVS_READY;
    CDFJ_CALL_ARM();
}

/* Reads the output block written by the ARM during VBLANK. */
void a26_read_outputs()
{
    *COLUBK = DSCOMM;
    *COLUPF = DSCOMM;
    *CTRLPF = DSCOMM;
    a26_pf0 = DSCOMM;
    *PF0 = a26_pf0;
    *AUDC0 = DSCOMM;
    *AUDF0 = DSCOMM;
    *AUDV0 = DSCOMM;
    *AUDC1 = DSCOMM;
    *AUDF1 = DSCOMM;
    *AUDV1 = DSCOMM;
    a26_avflags = DSCOMM;
    a26_avspeech = DSCOMM;
    a26_eehi = DSCOMM;
    a26_eelo = DSCOMM;
    a26_eelen = DSCOMM;
    for (X = 0; X != A26_EE_MAX; X++) a26_avbuf[X] = DSCOMM;
#if A26_MISSILES
    asm("jsr a26_pos_missiles");
#else
    asm("jsr a26_skip_missiles");
#endif
#if A26_PAD_ON
    asm("jsr a26_pad_pointer");
#endif
}

void main()
{
    CDFJ_FASTFETCH_ON();
    a26_fn = A26_FN_INIT;
    a26_call_arm();

    while (1) {
        strobe(WSYNC);
        *VBLANK = A26_VBLANK_ON;
        *VSYNC = 2;
        strobe(WSYNC);
        strobe(WSYNC);
        strobe(WSYNC);
        *VSYNC = 0;

        /* ---- VBLANK: game logic and display build on the ARM ---- */
        *TIM64T = A26_VBLANK_TIM;
        a26_fn = A26_FN_VBLANK;
        a26_call_arm();
        a26_read_outputs();
        strobe(WSYNC);
        strobe(HMOVE);
        asm("jsr a26_wait");
        strobe(HMCLR);

#if A26_AVOX
        if (a26_avflags & (A26_AV_EE_READ | A26_AV_EE_WRITE)) {
            /* EEPROM frame: screen stays blank, the transfer uses the
             * kernel time and the timer keeps the frame length. */
            strobe(WSYNC);
            *TIM64T = A26_KERNEL_TIM;
            asm("jsr a26_eeprom");
            while (*INTIM);
#ifdef A26_KERNEL_TIM2
            *TIM64T = A26_KERNEL_TIM2;
            while (*INTIM);
#endif
            strobe(WSYNC);
            asm("jsr a26_os_delay");     /* same overscan phase as the bands */
        } else
#endif
        {
            /* one blank visible line, then the bands start on a fresh line
             * (the setup of a band must not spill into a second line) */
            strobe(WSYNC);
            Y = 0;
            *VBLANK = Y;
            strobe(WSYNC);
            asm("jsr a26_draw_bands");   /* returns after the last WSYNC */
        }

        /* ---- OVERSCAN ---- */
        *VBLANK = A26_VBLANK_ON;
        *TIM64T = A26_OVERSCAN_TIM;
        Y = 0;
        *GRP0 = Y;
        *GRP1 = Y;
        *PF1 = Y;
        *PF2 = Y;
        *ENAM0 = Y;
        *ENAM1 = Y;
        *ENABL = Y;
#if A26_AVOX
        asm("jsr a26_speech");
#endif
#if A26_KEYPAD
        asm("jsr a26_keypad");
#endif
        a26_fn = A26_FN_OVERSCAN;
        a26_call_arm();
        asm("jsr a26_wait");
    }
}

#include "a26_kernel.asm"
