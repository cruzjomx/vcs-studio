/*
 * a26emu.c - emulator front end: ROM loading, ARM execution through Unicorn,
 * per-frame statistics and profiling.
 *
 * The Harmony/Melody memory map seen by the ARM:
 *   0x00000000  flash: the whole 32 KB ROM (driver, ARM code, 6507 banks)
 *   0x40000000  8 KB SRAM: driver state, datastream registers at +0x98,
 *               display data at +0x800, C variables and stack at the end
 * The SRAM is mapped straight onto the core's dpc_mem buffer, so the 6507
 * datastreams and the ARM code always see the same bytes.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicorn/unicorn.h>
#include "a26emu.h"
#include "avox.h"
#include "hw.h"
#include "cpu.h"

/* core entry points (lib.c) */
void emu_load_cdfj(const uint8_t *rom);
void emu_load(const uint8_t *rom, int len);
void emu_reset(int b);
void emu_input(int swcha, int fire, int swchb);
int  emu_frame(void);
int  emu_lines(void);
uint8_t *emu_dpc_mem(void);
uint8_t *emu_fb(void);
void emu_shot(const char *fn);
void emu_set_armcb(void (*f)(void));
extern uint8_t in_fire1;

#define ARM_RETURN  0x0000FFF0u
#define ARM_ENTRY   0x00000808u
#define ARM_LIMIT   3000000u

static uint8_t rom[32768];
static size_t rom_len;
static int cdfj;
static uc_engine *uc;
static uc_hook code_hook, mem_hook;
static uint32_t misaligned, misaligned_pc, misaligned_addr;
static uint32_t faults, fault_pc;       /* calls that did not return */
/* debugger: ARM breakpoints and a watched ARM address range */
static uint32_t arm_bp[8], arm_regs[16], watch_lo, watch_hi, watch_pc, watch_addr, watch_val;
static int narm_bp, arm_hit, watch_hit;
static uint32_t instr_now;
static a26emu_arm_stats stats, stats_frame;
static uint64_t *prof;
static int profiling;

void cdfj_set_note(int v, uint32_t f);
void cdfj_reset_wave(int v);
uint32_t cdfj_wave_ptr(int v);

/* CDFJ driver audio entry points, called with r2 = voice, r3 = value and
 * returning to lr: served here instead of running the driver's code. */
static void driver_call(uc_engine *u, uint32_t addr)
{
    uint32_t r2, r3, lr;
    uc_reg_read(u, UC_ARM_REG_R2, &r2);
    uc_reg_read(u, UC_ARM_REG_R3, &r3);
    uc_reg_read(u, UC_ARM_REG_LR, &lr);
    switch (addr) {
    case 0x750: cdfj_set_note((int)r2, r3); break;
    case 0x754: cdfj_reset_wave((int)r2); break;
    case 0x758: r2 = cdfj_wave_ptr((int)r2); uc_reg_write(u, UC_ARM_REG_R2, &r2); break;
    default: break;                       /* 0x75C setWaveSize: music mode only */
    }
    lr |= 1;
    uc_reg_write(u, UC_ARM_REG_PC, &lr);
}

static void on_code(uc_engine *u, uint64_t addr, uint32_t size, void *user)
{
    (void)size; (void)user;
    instr_now++;
    if (addr >= 0x750 && addr <= 0x75C && !(addr & 3)) { driver_call(u, (uint32_t)addr); return; }
    for (int i = 0; i < narm_bp; i++)
        if ((uint32_t)addr == (arm_bp[i] & ~1u) && !arm_hit) {
            static const int ids[16] = { UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
                UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R9,
                UC_ARM_REG_R10, UC_ARM_REG_R11, UC_ARM_REG_R12, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC };
            for (int k = 0; k < 16; k++) uc_reg_read(u, ids[k], &arm_regs[k]);
            arm_hit = 1;
        }
    if (profiling && addr < 0x8000) prof[addr >> 1]++;
}

/* Word and halfword accesses must be aligned on the ARM7TDMI: the hardware
 * drops the low address bits, Stella stops with a fatal error. */
static void on_mem(uc_engine *u, uc_mem_type type, uint64_t addr, int size, int64_t value, void *user)
{
    (void)user;
    if (type == UC_MEM_WRITE && addr < watch_hi && addr + (uint64_t)size > watch_lo && !watch_hit) {
        uc_reg_read(u, UC_ARM_REG_PC, &watch_pc);
        watch_addr = (uint32_t)addr;
        watch_val = (uint32_t)value;
        watch_hit = 1;
    }
    if (size > 1 && (addr & (uint64_t)(size - 1))) {
        if (!misaligned++) {
            uc_reg_read(u, UC_ARM_REG_PC, &misaligned_pc);
            misaligned_addr = (uint32_t)addr;
        }
    }
}

static void arm_call(void)
{
    uint32_t sp = 0x40001FDC, lr = ARM_RETURN;
    instr_now = 0;
    uc_reg_write(uc, UC_ARM_REG_SP, &sp);
    uc_reg_write(uc, UC_ARM_REG_LR, &lr);
    if (uc_emu_start(uc, ARM_ENTRY | 1, ARM_RETURN, 0, ARM_LIMIT) != UC_ERR_OK) {
        uint32_t pc = 0;
        uc_reg_read(uc, UC_ARM_REG_PC, &pc);
        if (!faults++) fprintf(stderr, "a26emu: ARM fault at 0x%08X after %u instructions\n", pc, instr_now);
        fault_pc = pc;
    }
    if (stats.calls < A26EMU_MAX_CALLS) stats.instr[stats.calls++] = instr_now;
    stats.total += instr_now;
}

static int arm_open(void)
{
    if (uc) { uc_close(uc); uc = NULL; }
    if (uc_open(UC_ARCH_ARM, UC_MODE_THUMB, &uc) != UC_ERR_OK) return -1;
    uc_mem_map_ptr(uc, 0, sizeof rom, UC_PROT_READ | UC_PROT_EXEC, rom);
    uc_mem_map_ptr(uc, 0x40000000, 0x2000, UC_PROT_ALL, emu_dpc_mem());
    uc_mem_map(uc, 0xE0000000, 0x10000, UC_PROT_ALL);        /* peripherals */
    uc_hook_add(uc, &code_hook, UC_HOOK_CODE, (void *)on_code, NULL, 1, 0);
    uc_hook_add(uc, &mem_hook, UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, (void *)on_mem, NULL, 1, 0);
    emu_set_armcb(arm_call);
    return 0;
}

int a26emu_load(const uint8_t *data, size_t len)
{
    if (len != 2048 && len != 4096 && len != 8192 && len != 16384 && len != 32768) return -1;
    memset(rom, 0, sizeof rom);
    if (len == 2048) { memcpy(rom, data, 2048); memcpy(rom + 2048, data, 2048); len = 4096; }
    else memcpy(rom, data, len);
    rom_len = len;
    cdfj = len == 32768 && memmem(rom, 2048, "CDFJ", 4) != NULL;
    a26emu_reset();
    return 0;
}

int a26emu_is_cdfj(void) { return cdfj; }
int emu_superchip(void);
int emu_superchip_faults(void);
uint8_t *emu_superchip_ram(void);
int a26emu_superchip(void) { return emu_superchip(); }
int a26emu_superchip_faults(void) { return emu_superchip_faults(); }
uint8_t *a26emu_superchip_ram(void) { return emu_superchip_ram(); }

void a26emu_reset(void)
{
    if (cdfj) {
        emu_load_cdfj(rom);
        if (arm_open()) fprintf(stderr, "a26emu: Unicorn not available\n");
        emu_reset(6);
    } else {
        emu_load(rom, (int)rom_len);
        emu_reset(rom_len == 4096 ? 0 : (int)(rom_len / 4096) - 1);
    }
    avox_reset();
}

void a26emu_input(uint8_t swcha, int fire0, int fire1, uint8_t swchb)
{
    emu_input(swcha, fire0 ? 0 : 1, swchb);
    in_fire1 = (uint8_t)(fire1 ? 0 : 1);
}

extern int hw_pad_lines[2], hw_keypad_on;
extern uint16_t hw_keypad_keys;

void a26emu_paddle(int n, int value)
{
    if (value < 0) value = 0;
    if (value > 255) value = 255;
    hw_pad_lines[n & 1] = 1 + value * 7 / 8;
}

void a26emu_keypad(int on, uint16_t keys)
{
    hw_keypad_on = on;
    hw_keypad_keys = keys;
}

int a26emu_frame(void)
{
    memset(&stats, 0, sizeof stats);
    if (!emu_frame()) return 0;
    stats_frame = stats;
    return emu_lines();
}

int a26emu_lines(void) { return emu_lines(); }
const uint8_t *a26emu_framebuffer(void) { return emu_fb(); }
/* PAL palette: same luminance steps as the NTSC table, PAL hues (2-13 in
 * the order of the PAL color burst; 0, 1, 14 and 15 are grays). An
 * approximation good for editing and previews. */
static uint32_t pal_palette[128];
static int use_pal;

static void build_pal(void)
{
    static const uint8_t base[16][3] = {
        { 0, 0, 0 }, { 0, 0, 0 }, { 128, 112, 0 }, { 88, 128, 0 }, { 152, 80, 24 }, { 24, 128, 24 },
        { 160, 40, 64 }, { 0, 120, 64 }, { 152, 32, 120 }, { 0, 104, 112 }, { 112, 40, 160 },
        { 16, 80, 160 }, { 80, 48, 184 }, { 32, 56, 192 }, { 0, 0, 0 }, { 0, 0, 0 } };
    for (int h = 0; h < 16; h++)
        for (int l = 0; l < 8; l++) {
            uint32_t g = ntsc_palette[l] & 0xFF;          /* gray ramp of the NTSC table */
            int gray = h < 2 || h > 13, rgb[3];
            for (int k = 0; k < 3; k++) {
                int v = gray ? (int)g : (int)(base[h][k] * (0.35 + 0.65 * l / 7.0) + g * 0.55);
                rgb[k] = v > 255 ? 255 : v;
            }
            pal_palette[h * 8 + l] = (uint32_t)(rgb[0] << 16 | rgb[1] << 8 | rgb[2]);
        }
}

void a26emu_set_pal(int on)
{
    if (on && !pal_palette[127]) build_pal();
    use_pal = on;
}

const uint32_t *a26emu_palette(void) { return use_pal ? pal_palette : ntsc_palette; }

int a26emu_screenshot(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fclose(f);
    emu_shot(path);
    return 0;
}

int a26emu_audio(int16_t *dst, int max) { return audio_take(dst, max); }
const a26emu_arm_stats *a26emu_arm(void) { return &stats_frame; }

void a26emu_profile(int on)
{
    profiling = on;
    if (on && !prof) prof = calloc(0x4000, sizeof *prof);
}

uint64_t a26emu_profile_count(uint32_t addr) { return prof && addr < 0x8000 ? prof[addr >> 1] : 0; }
void a26emu_avox(int on) { avox_attach(on); }
int a26emu_speech(uint8_t *dst, int max) { return avox_take_speech(dst, max); }
uint8_t *a26emu_eeprom(void) { return avox_eeprom(); }
uint8_t *a26emu_display_data(void) { return emu_dpc_mem() + 0x800; }

uint32_t a26emu_faults(uint32_t *pc)
{
    if (pc) *pc = fault_pc;
    return faults;
}

uint32_t a26emu_misaligned(uint32_t *pc, uint32_t *addr)
{
    if (pc) *pc = misaligned_pc;
    if (addr) *addr = misaligned_addr;
    return misaligned;
}

/* ---- debugging -------------------------------------------------------- */
void hw_beam(int *l, int *cyc);
extern uint64_t frame_count;

void a26emu_cpu_state(a26emu_cpu *c)
{
    c->a = A; c->x = X; c->y = Y; c->s = S;
    c->p = (uint8_t)((fN & 0x80) | (fV ? 0x40 : 0) | 0x20 | (fD ? 8 : 0) | (fI ? 4 : 0) | (fZ ? 2 : 0) | (fC ? 1 : 0));
    c->pc = PC;
    c->bank = bank;
    hw_beam(&c->line, &c->cycle);
    c->cycles = cycles;
    c->frame = frame_count;
}

int a26emu_step(void)
{
    uint64_t f0 = frame_count;
    void emu_step1(void);
    emu_step1();
    if (frame_count == f0) return 0;
    stats_frame = stats;
    memset(&stats, 0, sizeof stats);
    return 1;
}

int a26emu_run_to(const uint16_t *pcs, int n, int max_frames)
{
    int frames = 0;
    while (frames < max_frames) {
        frames += a26emu_step();
        for (int i = 0; i < n; i++)
            if ((PC & 0x1FFF) == (pcs[i] & 0x1FFF)) return i;
    }
    return -1;
}

uint8_t *a26emu_ram(void) { return ram; }

uint8_t a26emu_peek(uint16_t a)
{
    if (a & 0x1000) return rom_data[bank][a & 0xFFF];
    if ((a & 0x1280) == 0x80) return ram[a & 0x7F];
    return 0;
}

void a26emu_arm_breakpoints(const uint32_t *addrs, int n)
{
    narm_bp = n > 8 ? 8 : n;
    for (int i = 0; i < narm_bp; i++) arm_bp[i] = addrs[i];
    arm_hit = 0;
}

int a26emu_arm_hit(uint32_t regs[16])
{
    if (!arm_hit) return 0;
    if (regs) memcpy(regs, arm_regs, sizeof arm_regs);
    arm_hit = 0;
    return 1;
}

void a26emu_arm_watch(uint32_t addr, uint32_t len)
{
    watch_lo = addr;
    watch_hi = addr + len;
    watch_hit = 0;
}

int a26emu_arm_watch_hit(uint32_t *pc, uint32_t *addr, uint32_t *value)
{
    if (!watch_hit) return 0;
    if (pc) *pc = watch_pc;
    if (addr) *addr = watch_addr;
    if (value) *value = watch_val;
    watch_hit = 0;
    return 1;
}
