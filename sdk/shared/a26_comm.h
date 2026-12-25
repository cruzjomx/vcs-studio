/*
 * a26_comm.h - contract between the 6507 kernel (cc2600) and the ARM
 * runtime (arm-none-eabi-gcc). Only #define lines: both compilers read it.
 *
 * Frame protocol
 *   VBLANK    6507 writes the input block through DSWRITE, calls the ARM
 *             (A26_FN_VBLANK), then reads the output block through DSCOMM
 *             and the band list through datastream A26_DS_BANDS.
 *   kernel    bands of body lines; each body line fetches one byte per
 *             register from datastreams A26_DS_GRP0..A26_DS_ENABL.
 *   OVERSCAN  6507 sends at most one SpeakJet byte, then calls the ARM
 *             (A26_FN_OVERSCAN).
 *   EEPROM    when the output block requests an EEPROM transfer, the 6507
 *             keeps VBLANK on for the kernel time of that frame and runs the
 *             I2C transfer instead of drawing (one black frame).
 *
 * Band stream, one record per band, terminated by a height of 0:
 *   normal: height, 0, NUSIZ0, NUSIZ1, REFP0, REFP1, coarse0, HMP0, coarse1,
 *           HMP1, object, [coarse, HM]       (object 0 none, 2 M0, 3 M1, 4 BL)
 *   text:   height, 1, color                 (48-pixel line, 6 bytes per line from DS10)
 *   logo:   height, 2, color                 (as text, 7 bytes per line: color + 6)
 * A normal band costs 3 header lines (setup, P0, P1), 4 with an object to
 * reposition; a text band costs 3 header lines and 1 trailer line. Bodies
 * plus headers and trailers add up to A26_ROWS (= kernel lines).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_COMM_H
#define A26_COMM_H

/* ARM functions selected by the 6507 */
#define A26_FN_INIT        0
#define A26_FN_VBLANK      1
#define A26_FN_OVERSCAN    2

/* input block, written by the 6507 (offsets inside a26_comm) */
#define A26_IN_FN          0
#define A26_IN_SWCHA       1
#define A26_IN_INPT4       2
#define A26_IN_INPT5       3
#define A26_IN_SWCHB       4
#define A26_IN_AVSTATUS    5
#define A26_IN_AVDATA      6     /* 16 bytes: EEPROM read result */
#define A26_IN_KEYPAD      22    /* 2 bytes: keypad rows, bit clear = pressed */
#define A26_IN_SIZE        24

/* output block, read by the 6507 in this order */
#define A26_OUT            24
#define A26_OUT_COLUBK     24
#define A26_OUT_COLUPF     25
#define A26_OUT_CTRLPF     26
#define A26_OUT_PF0        27
#define A26_OUT_AUDC0      28
#define A26_OUT_AUDF0      29
#define A26_OUT_AUDV0      30
#define A26_OUT_AUDC1      31
#define A26_OUT_AUDF1      32
#define A26_OUT_AUDV1      33
#define A26_OUT_AVFLAGS    34
#define A26_OUT_AVSPEECH   35
#define A26_OUT_EEHI       36
#define A26_OUT_EELO       37
#define A26_OUT_EELEN      38
#define A26_OUT_EEDATA     39    /* 16 bytes */
#define A26_OUT_M0         55    /* coarse, HM for M0, M1, BL */
#define A26_OUT_M1         57
#define A26_OUT_BL         59
#define A26_OUT_PADPTR     61    /* display data offset of the paddle samples, high, low */
#define A26_COMM_SIZE      64

/* AtariVox request flags (A26_OUT_AVFLAGS) */
#define A26_AV_SPEAK       0x01
#define A26_AV_EE_READ     0x10
#define A26_AV_EE_WRITE    0x20

/* AtariVox status (A26_IN_AVSTATUS) */
#define A26_AVS_ACK        0x01  /* EEPROM answered the last transfer */
#define A26_AVS_READY      0x02  /* SpeakJet READY line */
#define A26_AVS_SENT       0x04  /* a speech byte went out this frame */
#define A26_AVS_EE_DONE    0x80  /* an EEPROM transfer ran this frame */

#define A26_EE_MAX         16

/* datastreams */
#define A26_DS_GRP0        0
#define A26_DS_GRP1        1
#define A26_DS_COLUP0      2
#define A26_DS_PF1         3
#define A26_DS_COLUP1      4
#define A26_DS_PF2         5
#define A26_DS_ENAM0       6
#define A26_DS_ENAM1       7
#define A26_DS_ENABL       8
#define A26_DS_BANDS       9
#define A26_DS_COMM        32

#define A26_BAND_FIELDS    13
#define A26_MAX_BANDS      24
#define A26_DS_TEXT48      10
#define A26_DS_COLUPF      11    /* line colors option */
#define A26_DS_COLUBK      12
#define A26_DS_PF0L        13    /* asymmetric playfield option */
#define A26_DS_PF0R        14
#define A26_DS_PF1R        15
#define A26_DS_PF2R        16
/* A26_TEXT48_LINES (48-pixel text/logo lines per frame) is in a26_config.h */

#endif
