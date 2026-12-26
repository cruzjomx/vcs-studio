/**
 * @file a26emu.h
 * @brief Headless Atari 2600 emulator used by the a26 tools and VCS Studio.
 *
 * Wraps the 6507/TIA/RIOT core (hw.c, gen_interp.c, lib.c) and runs the
 * cartridge ARM code of CDFJ ROMs on a Unicorn ARM core. Besides frames and
 * audio it reports what real hardware cares about: scanlines per frame and
 * ARM instructions per call, so the tools can compare them with the Harmony
 * budget that Stella does not enforce.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26EMU_INCLUDED
#define A26EMU_INCLUDED
#include <stddef.h>
#include <stdint.h>

#define A26EMU_W 160
#define A26EMU_H 262

/** ARM calls recorded per frame (VBLANK, OVERSCAN, ...). */
#define A26EMU_MAX_CALLS 8

typedef struct {
    int      calls;                         /**< ARM calls during the frame */
    uint32_t instr[A26EMU_MAX_CALLS];       /**< instructions per call */
    uint32_t total;                         /**< instructions in the frame */
} a26emu_arm_stats;

/** Loads a 2K/4K/8K/16K/32K ROM. CDFJ is detected by its driver signature.
 *  @return 0 on success, -1 if the size or format is not supported. */
int  a26emu_load(const uint8_t *rom, size_t len);
/** Returns 1 if the loaded ROM is a CDFJ cartridge. */
int  a26emu_is_cdfj(void);
/** Returns 1 if the loaded ROM has a Superchip (128 more bytes of RAM). */
int  a26emu_superchip(void);
/** Its 128 bytes. */
uint8_t *a26emu_superchip_ram(void);
/** Reads of its write addresses since load: the console would destroy the
 *  byte, so any value but 0 is a bug of the game. */
int  a26emu_superchip_faults(void);
/** Power-on reset (same as reloading the ROM). */
void a26emu_reset(void);
/** Sets the inputs. Joystick bits are active low as on the console:
 *  b7 right, b6 left, b5 down, b4 up (player 0). fire: 1 = pressed.
 *  swchb: b0 RESET, b1 SELECT (active low), b3 color, b6/b7 difficulty. */
void a26emu_input(uint8_t swcha, int fire0, int fire1, uint8_t swchb);
/** Paddle knob, 0..255 (0 = charges at once). Read through INPT0/INPT1. */
void a26emu_paddle(int n, int value);
/** Keyboard controller on the left port: bit i = key i held, in the order
 *  1 2 3 4 5 6 7 8 9 * 0 #. Turning it on replaces INPT0/1/4. */
void a26emu_keypad(int on, uint16_t keys);
/** Runs one frame. @return scanlines of the frame (0 if no VSYNC seen). */
int  a26emu_frame(void);
/** Scanlines of the last complete frame, for a26emu_step(). */
int  a26emu_lines(void);
/** Last complete frame as TIA color indexes, A26EMU_W x 312 bytes. */
const uint8_t *a26emu_framebuffer(void);
/** Palette in use, 128 entries 0xRRGGBB (index = color >> 1). */
const uint32_t *a26emu_palette(void);
/** Selects the PAL palette (approximate) instead of NTSC. */
void a26emu_set_pal(int on);
/** Writes the last frame as a binary PPM (320x262, doubled width). */
int  a26emu_screenshot(const char *path);
/** Takes up to max mono samples at A26EMU_AUDIO_RATE Hz. */
int  a26emu_audio(int16_t *dst, int max);
#define A26EMU_AUDIO_RATE 31440
/** ARM statistics of the last frame. */
const a26emu_arm_stats *a26emu_arm(void);
/** Enables per-address ARM instruction counting (for a26 profile). */
void a26emu_profile(int on);
/** Instruction count of ARM address addr since profiling started. */
uint64_t a26emu_profile_count(uint32_t addr);
/** Attaches or removes the AtariVox/SaveKey on the right port. */
void a26emu_avox(int on);
/** SpeakJet bytes received since the last call. */
int  a26emu_speech(uint8_t *dst, int max);
/** 32 KB EEPROM image of the emulated AtariVox/SaveKey. */
uint8_t *a26emu_eeprom(void);
/** Misaligned ARM word/halfword accesses since load (fatal in Stella,
 *  silently wrong on hardware); pc/addr of the first one. */
uint32_t a26emu_faults(uint32_t *pc);           /* ARM calls that never returned */
uint32_t a26emu_misaligned(uint32_t *pc, uint32_t *addr);
/** 4 KB display data RAM of a CDFJ cartridge (offset 0 = DD offset 0). */
uint8_t *a26emu_display_data(void);

/* ---- debugging ---------------------------------------------------------- */
typedef struct {
    uint8_t a, x, y, s, p;      /**< registers; p = NV-BDIZC */
    uint16_t pc;
    int bank;                   /**< 6507 bank (CDFJ: 0..6) */
    int line, cycle;            /**< scanline since VSYNC, CPU cycle in the line */
    uint64_t cycles, frame;     /**< CPU cycles and frames since reset */
} a26emu_cpu;

/** Current 6507 state. */
void a26emu_cpu_state(a26emu_cpu *c);
/** Runs one 6507 instruction; returns 1 if a frame ended. */
int  a26emu_step(void);
/** Runs until the 6507 PC reaches one of the n addresses (compared in the
 *  13-bit cartridge space) or max_frames end; returns the index hit or -1. */
int  a26emu_run_to(const uint16_t *pcs, int n, int max_frames);
/** The 128 bytes of console RAM ($80-$FF). */
uint8_t *a26emu_ram(void);
/** Reads a byte as the 6507 would see it (RAM, ROM of the current bank). */
uint8_t a26emu_peek(uint16_t addr);
/** ARM breakpoints (thumb addresses from build/arm.elf); a hit records the
 *  registers and lets the call finish, so the 6507 stops right after it. */
void a26emu_arm_breakpoints(const uint32_t *addrs, int n);
/** 1 if an ARM breakpoint was hit since the last call; regs = r0-r12, sp,
 *  lr, pc. */
int  a26emu_arm_hit(uint32_t regs[16]);
/** Watches ARM writes to [addr, addr + len) (0x40000800 + DD offset for
 *  display data); len 0 turns the watch off. */
void a26emu_arm_watch(uint32_t addr, uint32_t len);
int  a26emu_arm_watch_hit(uint32_t *pc, uint32_t *addr, uint32_t *value);
/** Disassembles one instruction at pc; returns its length. name() may turn
 *  addresses into symbols (or return NULL). */
int  a26emu_disasm(uint16_t pc, char *out, int n, const char *(*name)(uint16_t addr));

#endif
