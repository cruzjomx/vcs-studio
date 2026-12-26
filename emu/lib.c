/*
 * lib.c - cartridge glue of the emulator core: bank switching, DPC+ and
 * CDFJ datastreams, frame stepping and framebuffer access.
 *
 * Originally written for Space Hive (JCV) and adapted for VCS Studio.
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "hw.h"
#include "a26emu.h"
uint64_t interp_count;
int trace_enabled;
extern int start_bank;
void bad_opcode(uint8_t op, uint16_t pc) { (void)op; (void)pc; }
void hot_hit(uint16_t a, int rw) { (void)a; (void)rw; }
void interp_run(void) { while (!YIELD) interp_step(); }
void cpu_run(void) { interp_run(); }
const int recomp_instr_count = 0;
int state_size(void); void state_save(void *p); void state_load(const void *p);

#define STD __attribute__((section("emust")))
int dpc_on;
STD int dpc_ff;
int sc_on, sc_faults;
STD uint8_t sc_ram[128];               /* Superchip */
STD uint8_t dpc_mem[8192];             /* Harmony RAM at 0x40000000 (display data at 0x800 for CDFJ) */
STD uint16_t dpc_cnt[8];
STD uint8_t dpc_top[8], dpc_bot[8];
STD uint32_t dpc_rnd = 0x2B435044;
typedef void (*armcb_t)(void);
static armcb_t dpc_cb;
void emu_set_armcb(armcb_t f) { dpc_cb = f; }
uint8_t *emu_dpc_mem(void) { return dpc_mem; }
int emu_dpc_cnt(int i) { return dpc_cnt[i]; }
uint8_t dpc_read(uint16_t o)
{
    int i = o & 7, f = o >> 3;
    if (f == 0) {
        if (i == 0) dpc_rnd = (dpc_rnd & (1u << 10) ? 0x10adab1eu : 0) ^ ((dpc_rnd >> 11) | (dpc_rnd << 21));
        return (uint8_t)(dpc_rnd >> (8 * (i < 2 ? 0 : i - 1)));
    }
    if (f == 1 || f == 2) {
        uint8_t v = dpc_mem[0xC00 + dpc_cnt[i]];
        if (f == 2) { uint8_t fl = ((dpc_top[i] - (dpc_cnt[i] & 0xFF)) & 0xFF) > ((dpc_top[i] - dpc_bot[i]) & 0xFF) ? 0xFF : 0; v &= fl; }
        dpc_cnt[i] = (dpc_cnt[i] + 1) & 0xFFF;
        return v;
    }
    return 0;
}
void dpc_write(uint16_t o, uint8_t v)
{
    int i = o & 7, f = (o - 0x28) >> 3;
    switch (f) {
    case 3: dpc_top[i] = v; break;
    case 4: dpc_bot[i] = v; break;
    case 5: dpc_cnt[i] = (uint16_t)((dpc_cnt[i] & 0xF00) | v); break;
    case 6:
        if (i == 0) dpc_ff = (v == 0);
        else if (i == 2 && v >= 254 && dpc_cb) dpc_cb();
        break;
    case 7: dpc_cnt[i] = (dpc_cnt[i] - 1) & 0xFFF; dpc_mem[0xC00 + dpc_cnt[i]] = v; break;
    case 8: dpc_cnt[i] = (uint16_t)(((v & 0x0F) << 8) | (dpc_cnt[i] & 0xFF)); break;
    case 10: dpc_mem[0xC00 + dpc_cnt[i]] = v; dpc_cnt[i] = (dpc_cnt[i] + 1) & 0xFFF; break;
    default: break;
    }
}
/* ---- CDFJ: 32-bit datastream registers in driver RAM (pointer PPPFF---, increment ----IIFF) */
static uint32_t rd32(int a) { return dpc_mem[a] | dpc_mem[a+1] << 8 | dpc_mem[a+2] << 16 | (uint32_t)dpc_mem[a+3] << 24; }
static void wr32(int a, uint32_t v) { dpc_mem[a] = v; dpc_mem[a+1] = v >> 8; dpc_mem[a+2] = v >> 16; dpc_mem[a+3] = v >> 24; }
/* ---- CDFJ audio. The driver advances three 32-bit counters by their note
 * frequency at 20 kHz. In sample mode (SETMODE high nibble 0) AMPLITUDE is
 * the 4-bit sample at WAVEFORM[0] + (counter0 >> 21), high nibble first.
 * The driver entry points the ARM calls (setNote 0x751, resetWave 0x755,
 * getWavePtr 0x759, setWaveSize 0x75D) are handled in a26emu.c. */
static uint8_t cdfj_rom[32768];
static uint32_t snd_freq[3], snd_count[3], snd_frac;
static uint64_t snd_last;
static int snd_sample_mode = 1;

static void snd_advance(void)
{
    uint64_t acc = snd_frac + (cycles - snd_last) * 20000u;
    uint32_t ticks = (uint32_t)(acc / 1193182u);
    snd_frac = (uint32_t)(acc % 1193182u);
    snd_last = cycles;
    for (int v = 0; v < 3; v++) snd_count[v] += snd_freq[v] * ticks;
}

void cdfj_set_note(int v, uint32_t f) { snd_advance(); snd_freq[v % 3] = f; }
void cdfj_reset_wave(int v) { snd_advance(); snd_count[v % 3] = 0; }
uint32_t cdfj_wave_ptr(int v) { snd_advance(); return snd_count[v % 3]; }

static uint8_t cdfj_amplitude(void)
{
    uint32_t addr, a;
    uint8_t b = 0;
    if (!snd_sample_mode) return 0;
    snd_advance();
    a = dpc_mem[0x1B0] | dpc_mem[0x1B1] << 8 | dpc_mem[0x1B2] << 16 | (uint32_t)dpc_mem[0x1B3] << 24;
    addr = a + (snd_count[0] >> 21);
    if (addr < 0x8000) b = cdfj_rom[addr];
    else if (addr >= 0x40000000u && addr < 0x40002000u) b = dpc_mem[addr - 0x40000000u];
    return (snd_count[0] & (1u << 20)) ? b & 0x0F : b >> 4;
}

uint8_t cdfj_fetch(uint8_t i)
{
    if (i == 0x23) return cdfj_amplitude();
    uint32_t p = rd32(0x98 + i * 4), inc = rd32(0x124 + i * 4) & 0xFFFF;
    uint8_t v = dpc_mem[0x800 + (p >> 20)];
    wr32(0x98 + i * 4, p + (inc << 12));
    return v;
}
void cdfj_hot(uint16_t o) { bank = o == 0xFF4 ? 6 : o - 0xFF5; }
void cdfj_write(uint16_t o, uint8_t v)
{
    uint32_t p = rd32(0x98 + 0x20 * 4);
    switch (o) {
    case 0xFF0: dpc_mem[0x800 + (p >> 20)] = v; wr32(0x98 + 0x20 * 4, p + 0x00100000); break;
    case 0xFF1: p = (p << 8) & 0xF0000000; p |= (uint32_t)v << 20; wr32(0x98 + 0x20 * 4, p); break;
    case 0xFF2: dpc_ff = (v & 0x0F) == 0; snd_sample_mode = (v & 0xF0) == 0; break;
    case 0xFF3: if (v >= 254 && dpc_cb) dpc_cb(); break;
    }
}
void emu_load_cdfj(const uint8_t *rom)
{
    sc_on = 0;
    dpc_on = 2; dpc_ff = 0;
    for (int b = 0; b < 7; b++) memcpy(rom_data[b], rom + 0x1000 + b * 4096, 4096);
    memset(dpc_mem, 0, sizeof dpc_mem);
    memcpy(dpc_mem, rom, 2048);
    memcpy(cdfj_rom, rom, sizeof cdfj_rom);
    memset(snd_freq, 0, sizeof snd_freq);
    memset(snd_count, 0, sizeof snd_count);
    snd_last = 0;
    nbanks = 7; hot_lo = 0x7FFF;
}
void emu_load_dpc(const uint8_t *rom)
{
    sc_on = 0;
    dpc_on = 1; dpc_ff = 0;
    for (int b = 0; b < 6; b++) memcpy(rom_data[b], rom + 0xC00 + b * 4096, 4096);
    memset(dpc_mem, 0, sizeof dpc_mem);
    memcpy(dpc_mem + 0xC00, rom + 0x6C00, 5 * 1024);
    nbanks = 6; hot_lo = 0x7FFF;
}
/* A bank switched cartridge has a Superchip when the first 256 bytes of every
 * bank are filler: the RAM hides them (the same test that Stella does). */
static int has_superchip(const uint8_t *rom, int len)
{
    if (len < 8192) return 0;
    for (int b = 0; b < len; b += 4096)
        for (int i = 1; i < 256; i++) if (rom[b + i] != rom[b]) return 0;
    return 1;
}
int emu_superchip(void) { return sc_on; }
int emu_superchip_faults(void) { return sc_faults; }
uint8_t *emu_superchip_ram(void) { return sc_ram; }
void emu_load(const uint8_t *rom, int len)
{
    dpc_on = 0;
    sc_on = has_superchip(rom, len);
    sc_faults = 0;
    for (int i = 0; i < 128; i++) sc_ram[i] = (uint8_t)(i * 37 + 11);   /* power-up garbage */
    memcpy(rom_data, rom, len);
    nbanks = len / 4096; hot_lo = nbanks == 8 ? 0x1FF4 : nbanks == 4 ? 0x1FF6 : 0x1FF8;
}
void emu_reset(int b) { start_bank = b; hw_reset(); }
void emu_input(int swcha, int fire, int swchb) { in_swcha = swcha; in_fire0 = fire; in_swchb = swchb; }
int emu_frame(void)
{
    uint64_t f0 = frame_count, limit = cycles + 76 * 400;
    while (frame_count == f0 && cycles < limit) { yield_at = limit; interp_run(); }
    return frame_count != f0;
}
int emu_frames(int n) { int ok = 1; while (n--) ok &= emu_frame(); return ok; }
uint8_t *emu_ram(void) { return ram; }
int emu_bank(void) { return bank; }
uint8_t *emu_fb(void) { return &frame_out[0][0]; }
void emu_shot(const char *fn)
{
    FILE *f = fopen(fn, "wb"); if (!f) return;
    fprintf(f, "P6 %d %d 255\n", FB_W * 2, 262);
    for (int y = 0; y < 262; y++) for (int x = 0; x < FB_W * 2; x++) {
        uint32_t c = a26emu_palette()[frame_out[y][x / 2] >> 1];
        fputc(c >> 16, f); fputc((c >> 8) & 255, f); fputc(c & 255, f); }
    fclose(f);
}
extern int render_on;
void emu_render(int on) { render_on = on; }
extern uint32_t ram_reads[128];
extern int frame_lines;
uint32_t *emu_ram_reads(void) { return ram_reads; }
int emu_lines(void) { return frame_lines; }
int emu_pc(void) { return PC; }
extern uint8_t frame_obj[FB_H][FB_W];
extern uint8_t frame_colp0[FB_H];
uint8_t *emu_obj(void) { return &frame_obj[0][0]; }
uint8_t *emu_colp0(void) { return frame_colp0; }
uint8_t riot_read(uint16_t a);
int emu_riot(int a) { return riot_read((uint16_t)a); }
void emu_trace(int n) {
    for (int i = 0; i < n; i++) {
        fprintf(stderr, "%d:%04X A=%02X X=%02X Y=%02X S=%02X cyc=%llu tim=%d\n", bank, PC, A, X, Y, S, (unsigned long long)cycles, riot_read(0x284));
        yield_at = cycles + 1; interp_step();
    }
}
void riot_write(uint16_t a, uint8_t v);
void emu_riot_w(int a, int v) { riot_write((uint16_t)a, (uint8_t)v); }
void emu_poke(int a, int v) { ram[a & 0x7F] = (uint8_t)v; }
void emu_step1(void) { yield_at = cycles + 1; interp_step(); }
extern uint32_t cov_read[8][4096];
uint32_t *emu_cov(int b) { return cov_read[b]; }

int emu_state_size(void) { return state_size(); }
void emu_state_save(void *p) { state_save(p); }
void emu_state_load(const void *p) { state_load(p); }
void emu_fire1(int f) { in_fire1 = (uint8_t)f; }
