/*
 * a26_voice.c - digital speech with the CDFJ sample mode, the fallback for
 * consoles without an AtariVox.
 *
 * The CDFJ driver advances a 32-bit counter by the note frequency at 20 kHz;
 * in sample mode AMPLITUDE is the 4-bit sample at WAVEFORM[0] + (counter
 * >> 21), high nibble first. The kernel copies AMPLITUDE to AUDV0 on every
 * body line and while it waits for the timers. The counter covers only 2 KB,
 * so every frame the bytes played are added to the pointer and the counter
 * restarts (the method Space Hive v5 proved on a Harmony).
 *
 * Between phrases WAVEFORM[0] points at volblk, four bytes holding the music
 * volume of channel 0 in both nibbles: AMPLITUDE then returns that volume
 * and the same kernel code keeps the melody at the right level. Pointer and
 * mode changes happen in VBLANK, so they do not click.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"

#define WAVEFORM0  (*(volatile uint32_t *)0x400001B0)
#define DRV_SET_NOTE    0x751
#define DRV_RESET_WAVE  0x755
#define DRV_WAVE_PTR    0x759
#define TAIL            64          /* stop inside the silent tail */

__attribute__((weak)) const a26_sample *const a26_phrase_samples[] = { 0 };

static uint8_t volblk[4] __attribute__((aligned(4)));
static const a26_sample *next;
static uint32_t ptr, end;
static uint8_t active, start, stop;

/* CDFJ driver entry points: r2 = voice, r3 = value, return to lr */
static void set_note(int v, uint32_t f)
{
    __asm__ volatile("mov r2, %0\n\tmov r3, %1\n\tmov r4, %2\n\tmov lr, pc\n\tbx r4\n\t"
                     : : "r"(v), "r"(f), "r"(DRV_SET_NOTE) : "r2", "r3", "r4", "lr", "cc", "memory");
}

static void reset_wave(int v)
{
    __asm__ volatile("mov r2, %0\n\tmov r4, %1\n\tmov lr, pc\n\tbx r4\n\t"
                     : : "r"(v), "r"(DRV_RESET_WAVE) : "r2", "r4", "lr", "cc", "memory");
}

static uint32_t wave_ptr(int v)
{
    uint32_t r;
    __asm__ volatile("mov r2, %1\n\tmov r4, %2\n\tmov lr, pc\n\tbx r4\n\tmov %0, r2\n\t"
                     : "=r"(r) : "r"(v), "r"(DRV_WAVE_PTR) : "r2", "r4", "lr", "cc", "memory");
    return r;
}

static void idle(void)
{
    set_note(0, 0);
    WAVEFORM0 = (uint32_t)volblk;
    reset_wave(0);
    active = 0;
}

void a26_voice_init(void) { idle(); }

void voice_play(const a26_sample *s)
{
    if (!s) return;
    next = s;
    start = 1;
    stop = 0;
}

int voice_busy(void) { return active || start; }
void voice_stop(void) { start = 0; stop = active; }

void speak(int id)
{
    if (avox_present()) avox_say(id);
    else voice_play(a26_phrase_samples[id]);
}

int a26_voice_frame(uint8_t music_volume)
{
    uint8_t v = (uint8_t)((music_volume & 15) * 0x11);
    volblk[0] = volblk[1] = volblk[2] = volblk[3] = v;
    if (stop) { stop = 0; idle(); }
    if (start) {
        start = 0;
        ptr = (uint32_t)next->data;
        end = ptr + next->len - TAIL;
        WAVEFORM0 = ptr;
        reset_wave(0);
        set_note(0, next->freq);
        active = 1;
        return 1;
    }
    if (!active) return 0;
    uint32_t bytes = wave_ptr(0) >> 21;
    if (bytes) {
        ptr += bytes;
        WAVEFORM0 = ptr;
        reset_wave(0);
    }
    if (ptr >= end) { idle(); return 0; }
    return 1;
}
