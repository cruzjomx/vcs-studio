/*
 * a26_avox.c - AtariVox speech queue and AtariVox/SaveKey EEPROM transfers.
 *
 * The ARM cannot reach the RIOT, so both features are requests in the
 * output block that the 6507 carries out (sdk/6507/a26_kernel.asm):
 *   speech  one byte per frame in OVERSCAN, only while READY is high
 *   EEPROM  one transfer of up to 16 bytes per frame, inside a blank frame
 *
 * EEPROM writes never cross a 64-byte page (the 24LC256 wraps inside the
 * page) and the next transfer waits a frame so the 5 ms write cycle ends.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"

#define QSIZE A26_SPEECH_QUEUE

__attribute__((weak)) const uint8_t *const a26_phrases[] = { 0 };

static uint8_t q[QSIZE];
static uint8_t qhead, qtail;
static uint8_t status, ready_seen, ack;

/* EEPROM job */
static uint8_t job;                 /* 0 none, A26_AV_EE_READ / WRITE */
static uint8_t job_buf[64];
static uint8_t *job_dst;
static int job_addr, job_left, job_pos, job_chunk, job_wait;

#define SPJ_RESET   31
#define SPJ_VOLUME  20
#define SPJ_SPEED   21
#define SPJ_PITCH   22

void a26_avox_init(void) { qhead = qtail = 0; job = 0; }

static void push(uint8_t b)
{
    uint8_t n = (uint8_t)((qtail + 1) & (QSIZE - 1));
    if (n == qhead) return;
    q[qtail] = b;
    qtail = n;
}

int avox_present(void) { return ready_seen; }
void avox_phonemes(const uint8_t *c) { while (c && *c != 0xFF) push(*c++); }
void avox_say(int id) { avox_phonemes(a26_phrases[id]); }
int avox_busy(void) { return qhead != qtail; }
void avox_stop(void) { qhead = qtail; push(SPJ_RESET); }
void avox_volume(int v) { push(SPJ_VOLUME); push((uint8_t)(v & 127)); }
void avox_speed(int v) { push(SPJ_SPEED); push((uint8_t)(v & 127)); }
void avox_pitch(int v) { push(SPJ_PITCH); push((uint8_t)v); }

/* ---- EEPROM ------------------------------------------------------------ */
static int start(uint8_t kind, int offset, int len)
{
    if (job || len <= 0 || len > 64) return -1;
    job = kind;
    job_addr = A26_SAVE_BASE + offset;
    job_left = len;
    job_pos = 0;
    job_chunk = 0;
    return 0;
}

int save_write(int offset, const void *src, int len)
{
    if (start(A26_AV_EE_WRITE, offset, len)) return -1;
    for (int i = 0; i < len; i++) job_buf[i] = ((const uint8_t *)src)[i];
    return 0;
}

int save_read(int offset, void *dst, int len)
{
    if (start(A26_AV_EE_READ, offset, len)) return -1;
    job_dst = dst;
    return 0;
}

int save_busy(void) { return job != 0; }
int save_ok(void) { return ack; }

int hiscore_load(int offset, uint32_t *t, int n) { return save_read(offset, t, n * 4); }
int hiscore_save(int offset, const uint32_t *t, int n) { return save_write(offset, t, n * 4); }

int hiscore_insert(uint32_t *t, int n, uint32_t score)
{
    int i, j;
    for (i = 0; i < n && t[i] >= score; i++) {}
    if (i == n) return -1;
    for (j = n - 1; j > i; j--) t[j] = t[j - 1];
    t[i] = score;
    return i;
}

void a26_avox_in(const uint8_t *in)
{
    uint8_t st = in[A26_IN_AVSTATUS];
    status = st;
    if (st & A26_AVS_READY) ready_seen = 1;
    if (st & A26_AVS_SENT) qhead = (uint8_t)((qhead + 1) & (QSIZE - 1));
    if ((st & A26_AVS_EE_DONE) && job && job_chunk) {
        ack = (st & A26_AVS_ACK) != 0;
        if (job == A26_AV_EE_READ)
            for (int i = 0; i < job_chunk; i++) job_dst[job_pos + i] = in[A26_IN_AVDATA + i];
        job_pos += job_chunk;
        job_left -= job_chunk;
        job_chunk = 0;
        job_wait = job == A26_AV_EE_WRITE;
        if (!ack || job_left <= 0) job = 0;
    }
}

void a26_avox_out(uint8_t *o)
{
    uint8_t flags = 0;
    if (qhead != qtail && (status & A26_AVS_READY)) {
        flags |= A26_AV_SPEAK;
        o[A26_OUT_AVSPEECH] = q[qhead];
    }
    if (job && !job_chunk && job_wait) {
        job_wait = 0;                   /* let the write cycle finish */
    } else if (job) {
        /* a pending chunk is issued again until the 6507 reports it: the
         * output block of the INIT call is never read by the kernel */
        int addr = job_addr + job_pos, n = job_left;
        if (n > A26_EE_MAX) n = A26_EE_MAX;
        if (job == A26_AV_EE_WRITE && (addr & 63) + n > 64) n = 64 - (addr & 63);
        o[A26_OUT_EEHI] = (uint8_t)(addr >> 8);
        o[A26_OUT_EELO] = (uint8_t)addr;
        o[A26_OUT_EELEN] = (uint8_t)n;
        for (int i = 0; i < n; i++) o[A26_OUT_EEDATA + i] = job_buf[job_pos + i];
        job_chunk = n;
        flags = job;                    /* one AtariVox job per frame */
    }
    o[A26_OUT_AVFLAGS] = flags;
}
