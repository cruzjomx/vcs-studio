/*
 * avox.c - AtariVox / SaveKey model: SpeakJet serial receiver and a 24LC256
 * I2C EEPROM, both sampled against the CPU cycle counter.
 *
 * The serial receiver keeps the edges seen on bit 0 since the last start
 * bit and decodes a 8N1 frame at 19200 baud (62.15 CPU cycles per bit) once
 * the frame time has elapsed. The EEPROM is a plain I2C slave state machine
 * driven by SCL rising/falling edges.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <string.h>
#include "cpu.h"
#include "avox.h"

#define BIT_CYCLES  (1193182.0 / 19200.0)
#define MAX_EDGES   32
#define SPEECH_MAX  1024

static int attached = 1;

/* ---- SpeakJet serial ---- */
static int rx_level = 1, rx_busy;
static uint64_t rx_start;
static uint64_t edge_t[MAX_EDGES];
static uint8_t edge_v[MAX_EDGES];
static int edge_n;
static uint8_t speech[SPEECH_MAX];
static int speech_n;

/* ---- 24LC256 ---- */
enum { I2C_IDLE, I2C_DEV, I2C_ADDR_HI, I2C_ADDR_LO, I2C_WRITE, I2C_READ };
static uint8_t eeprom[32768];
static int scl = 1, sda_m = 1, sda_s = 1;
static int i2c_state, bitn, ack_phase;
static uint8_t shreg;
static uint16_t eaddr;

static int level_at(uint64_t t)
{
    int v = 0, i;
    for (i = 0; i < edge_n && edge_t[i] <= t; i++) v = edge_v[i];
    return v;
}

static void rx_poll(void)
{
    uint8_t b = 0;
    int i;
    if (!rx_busy || cycles < rx_start + (uint64_t)(BIT_CYCLES * 9.6)) return;
    for (i = 0; i < 8; i++)
        if (level_at(rx_start + (uint64_t)(BIT_CYCLES * (1.5 + i))))
            b |= (uint8_t)(1 << i);
    if (speech_n < SPEECH_MAX) speech[speech_n++] = b;
    rx_busy = 0;
    edge_n = 0;
}

static void rx_line(int level)
{
    rx_poll();
    if (level == rx_level) return;
    rx_level = level;
    if (!rx_busy) {
        if (level) return;
        rx_busy = 1;
        rx_start = cycles;
        edge_n = 0;
    }
    if (edge_n < MAX_EDGES) { edge_t[edge_n] = cycles; edge_v[edge_n++] = (uint8_t)level; }
}

static void i2c_byte_done(void)
{
    switch (i2c_state) {
    case I2C_DEV:
        if ((shreg & 0xFE) != 0xA0) { i2c_state = I2C_IDLE; return; }
        i2c_state = (shreg & 1) ? I2C_READ : I2C_ADDR_HI;
        break;
    case I2C_ADDR_HI: eaddr = (uint16_t)((shreg & 0x7F) << 8); i2c_state = I2C_ADDR_LO; break;
    case I2C_ADDR_LO: eaddr |= shreg; i2c_state = I2C_WRITE; break;
    case I2C_WRITE:
        eeprom[eaddr] = shreg;
        /* page write: the low 6 bits wrap inside a 64 byte page */
        eaddr = (uint16_t)((eaddr & 0x7FC0) | ((eaddr + 1) & 0x3F));
        break;
    default: break;
    }
}

static void drive_bit(void)
{
    sda_s = i2c_state == I2C_READ ? (eeprom[eaddr] >> (7 - bitn)) & 1 : 1;
}

/* ack_phase: 0 data bits, 1 master ACK clock (read), 2 slave ACK pending,
 * 3 slave ACK driven, 4 master ACK received */
static void i2c_lines(int new_scl, int new_sda)
{
    int old_sda = sda_m;
    sda_m = new_sda;
    if (scl && new_scl) {
        if (old_sda && !new_sda) { i2c_state = I2C_DEV; bitn = 0; ack_phase = 0; sda_s = 1; }
        else if (!old_sda && new_sda) { i2c_state = I2C_IDLE; sda_s = 1; }
        return;
    }
    if (!scl && new_scl) {
        scl = 1;
        if (i2c_state == I2C_IDLE || ack_phase == 3) return;
        if (ack_phase == 1) {
            if (!sda_m) ack_phase = 4; else { i2c_state = I2C_IDLE; ack_phase = 0; }
            return;
        }
        if (i2c_state == I2C_READ) {
            if (++bitn == 8) { bitn = 0; ack_phase = 1; eaddr = (eaddr + 1) & 0x7FFF; }
        } else {
            shreg = (uint8_t)((shreg << 1) | (sda_m ? 1 : 0));
            if (++bitn == 8) { bitn = 0; i2c_byte_done(); if (i2c_state != I2C_IDLE) ack_phase = 2; }
        }
        return;
    }
    if (scl && !new_scl) {
        scl = 0;
        switch (ack_phase) {
        case 2: sda_s = 0; ack_phase = 3; break;
        case 3: ack_phase = 0; drive_bit(); break;
        case 1: sda_s = 1; break;
        case 4: ack_phase = 0; drive_bit(); break;
        default: drive_bit(); break;
        }
        return;
    }
    scl = new_scl;
}

void avox_reset(void)
{
    rx_level = 1; rx_busy = 0; edge_n = 0;
    scl = sda_m = sda_s = 1; i2c_state = I2C_IDLE; ack_phase = 0;
}

void avox_attach(int on) { attached = on; }

void avox_port(uint8_t ddr, uint8_t out)
{
    if (!attached) return;
    rx_line(!((ddr & 1) && !(out & 1)));
    i2c_lines(!((ddr & 8) && !(out & 8)), !((ddr & 4) && !(out & 4)));
}

uint8_t avox_swcha(uint8_t value, uint8_t ddr, uint8_t out)
{
    (void)out;
    if (!attached) return value;
    rx_poll();
    /* Always READY (bit 1 stays high). The lines are pulled down by whoever
     * wants a 0, so a second joystick on the same port goes on working: the
     * player does not have to choose between them. */
    if (!(ddr & 4) && !(sda_m && sda_s)) value &= (uint8_t)~4;
    return value;
}

int avox_take_speech(uint8_t *dst, int max)
{
    int n;
    rx_poll();
    n = speech_n < max ? speech_n : max;
    memcpy(dst, speech, (size_t)n);
    memmove(speech, speech + n, (size_t)(speech_n - n));
    speech_n -= n;
    return n;
}

uint8_t *avox_eeprom(void) { return eeprom; }
