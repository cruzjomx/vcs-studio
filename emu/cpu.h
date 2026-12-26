/*
 * cpu.h - 6502 CPU state, Atari 2600 memory map and the primitives used by
 * the interpreter (gen_interp.c).
 *
 * Originally written for Space Hive (JCV) and adapted for VCS Studio.
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef CPU_H
#define CPU_H
#include <stdint.h>

/* ---- registers ---- */
extern uint8_t A, X, Y, S;
extern uint16_t PC;
extern uint8_t fN, fV, fD, fI, fZ, fC;   /* fN keeps bit 7; the others are 0/1 */

/* ---- clock ---- */
extern uint64_t cycles;      /* elapsed CPU cycles */
extern uint64_t yield_at;    /* cpu_run() returns when cycles >= yield_at */
#define CYC(n) (cycles += (n))
#define YIELD (cycles >= yield_at)

/* ---- memory ---- */
extern uint8_t ram[128];
extern int bank;                         /* active bank */
extern uint8_t rom_data[8][4096];
extern int nbanks, hot_lo;              /* F8: 2 banks, $1FF8; F6: 4, $1FF6 */
extern uint32_t cov_read[8][4096], cov_exec[8][4096], ram_reads[128];
extern int hot_log;
void hot_hit(uint16_t a, int rw);
#define ROM(off) (rom_data[bank][(off)])

/* ---- Superchip: 128 bytes, written at $1000-$107F and read at $1080-$10FF.
 * The cartridge does not see the read/write line, so reading a write address
 * stores whatever is on the bus: sc_faults counts those mistakes. */
extern int sc_on, sc_faults;
extern uint8_t sc_ram[128];

/* ---- DPC+ ---- */
extern int dpc_on, dpc_ff;           /* dpc_on: 1 = DPC+, 2 = CDFJ */
void cdfj_hot(uint16_t o);
void cdfj_write(uint16_t o, uint8_t v);
uint8_t cdfj_fetch(uint8_t i);
uint8_t dpc_read(uint16_t off);
void dpc_write(uint16_t off, uint8_t v);
uint8_t tia_read(uint16_t a);
void tia_write(uint16_t a, uint8_t v);
uint8_t riot_read(uint16_t a);
void riot_write(uint16_t a, uint8_t v);

static inline uint8_t RD(uint16_t a)
{
    a &= 0x1FFF;
    if (dpc_on == 2 && (a & 0x1000)) {
        uint16_t o = a & 0xFFF;
        uint8_t v = rom_data[bank][o];
        if (o >= 0xFF4 && o <= 0xFFB) cdfj_hot(o);
        return v;
    }
    if (dpc_on && (a & 0x1000)) {
        uint16_t o = a & 0xFFF;
        if (o >= 0xFF6 && o <= 0xFFB) bank = o - 0xFF6;
        if (o < 0x28) return dpc_read(o);
        return rom_data[bank][o];
    }
    if (a & 0x1000) {
        if (a >= hot_lo && a < hot_lo + nbanks) { if (hot_log) hot_hit(a, 0); bank = a - hot_lo; }
        if (sc_on && a < 0x1100) {
            if (a >= 0x1080) return sc_ram[a & 0x7F];
            sc_faults++;
            return sc_ram[a & 0x7F] = 0xFF;
        }
        cov_read[bank][a & 0xFFF]++;
        return rom_data[bank][a & 0xFFF];
    }
    if (!(a & 0x80)) return tia_read(a);
    if (!(a & 0x200)) { ram_reads[a & 0x7F]++; return ram[a & 0x7F]; }
    return riot_read(a);
}

static inline void WR(uint16_t a, uint8_t v)
{
    a &= 0x1FFF;
    if (dpc_on == 2 && (a & 0x1000)) {
        uint16_t o = a & 0xFFF;
        if (o >= 0xFF0 && o <= 0xFF3) cdfj_write(o, v);
        else if (o >= 0xFF4 && o <= 0xFFB) cdfj_hot(o);
        return;
    }
    if (dpc_on && (a & 0x1000)) {
        uint16_t o = a & 0xFFF;
        if (o >= 0xFF6 && o <= 0xFFB) bank = o - 0xFF6;
        else if (o >= 0x28 && o < 0x80) dpc_write(o, v);
        return;
    }
    if (a & 0x1000) {
        if (a >= hot_lo && a < hot_lo + nbanks) { if (hot_log) hot_hit(a, 1); bank = a - hot_lo; }
        if (sc_on && a < 0x1080) sc_ram[a & 0x7F] = v;
        return;
    }
    if (!(a & 0x80)) { tia_write(a, v); return; }
    if (!(a & 0x200)) { ram[a & 0x7F] = v; return; }
    riot_write(a, v);
}

/* Address of an indexed access. When the index crosses a page the 6507 first
 * reads the address without the carry: that read is real, so it can switch
 * banks or destroy a byte of the Superchip. */
static inline uint16_t INDEXED(uint16_t base, uint8_t i)
{
    uint16_t ea = (uint16_t)(base + i);
    if (!dpc_on && ((base ^ ea) & 0xFF00)) {
        uint16_t a = (uint16_t)((base & 0x1F00) | (ea & 0xFF));
        if (a >= 0x1000) {
            if (a >= hot_lo && a < hot_lo + nbanks) bank = a - hot_lo;
            else if (sc_on && a < 0x1080) { sc_faults++; sc_ram[a & 0x7F] = 0xFF; }
        }
    }
    return ea;
}

/* opcode/operand fetch (does not trigger bank switching) */
static inline uint8_t FETCH(uint16_t a)
{
    a &= 0x1FFF;
    if (dpc_on && (a & 0x1000)) {
        uint16_t o = a & 0xFFF;
        if (dpc_on == 2) { if (o >= 0xFF4 && o <= 0xFFB) cdfj_hot(o); }
        else if (o >= 0xFF6 && o <= 0xFFB) bank = o - 0xFF6;
        cov_exec[bank][o]++;
        return rom_data[bank][o];
    }
    if (a & 0x1000) {
        /* on real hardware the operand read also switches banks */
        if (a >= hot_lo && a < hot_lo + nbanks) { if (hot_log) hot_hit(a, 2); bank = a - hot_lo; }
        cov_exec[bank][a & 0xFFF]++;
        return rom_data[bank][a & 0xFFF];
    }
    return RD(a);
}

/* ---- flags and stack ---- */
#define NZ(v) (fN = (uint8_t)((v) & 0x80), fZ = (uint8_t)(((v) & 0xFF) == 0))
#define PUSH(v) (WR((uint16_t)(0x100 | S), (uint8_t)(v)), S--)
#define PULL() (S++, RD((uint16_t)(0x100 | S)))

static inline uint8_t GETP(void)
{
    return (uint8_t)((fN ? 0x80 : 0) | (fV << 6) | 0x20 | (fD << 3) | (fI << 2) | ((fZ ? 1 : 0) << 1) | fC);
}
static inline void SETP(uint8_t p)
{
    fN = p & 0x80; fV = (p >> 6) & 1; fD = (p >> 3) & 1; fI = (p >> 2) & 1; fZ = (p >> 1) & 1; fC = p & 1;
}

static inline void op_cmp(uint8_t r, uint8_t v)
{
    unsigned t = (unsigned)r - v;
    fC = r >= v; NZ(t);
}

static inline void op_adc(uint8_t v)
{
    if (fD) {   /* NMOS decimal mode */
        int lo = (A & 0x0F) + (v & 0x0F) + fC;
        int hi = (A & 0xF0) + (v & 0xF0);
        fZ = ((A + v + fC) & 0xFF) == 0;
        if (lo > 0x09) { hi += 0x10; lo += 0x06; }
        fN = hi & 0x80;
        fV = ((~(A ^ v) & (A ^ hi)) & 0x80) != 0;
        if (hi > 0x90) hi += 0x60;
        fC = hi > 0xFF;
        A = (uint8_t)((lo & 0x0F) | (hi & 0xF0));
    } else {
        unsigned s = A + v + fC;
        fV = ((~(A ^ v) & (A ^ s)) & 0x80) != 0;
        fC = s > 0xFF;
        A = (uint8_t)s; NZ(A);
    }
}

static inline void op_sbc(uint8_t v)
{
    unsigned t = (unsigned)A - v - (fC ? 0 : 1);
    if (fD) {
        int lo = (A & 0x0F) - (v & 0x0F) - (fC ? 0 : 1);
        int hi = (A & 0xF0) - (v & 0xF0);
        if (lo & 0x10) { lo -= 6; hi -= 0x10; }
        if (hi & 0x100) hi -= 0x60;
        fV = (((A ^ v) & (A ^ t)) & 0x80) != 0;
        fC = t < 0x100; NZ(t);
        A = (uint8_t)((lo & 0x0F) | (hi & 0xF0));
    } else {
        fV = (((A ^ v) & (A ^ t)) & 0x80) != 0;
        fC = t < 0x100;
        A = (uint8_t)t; NZ(A);
    }
}

/* ---- debugging: per-instruction trace (make CFLAGS+=-DTRACE_STEPS) ---- */
#ifdef TRACE_STEPS
void step_hook(uint16_t pc);
#define HOOK(pc) step_hook(pc)
#else
#define HOOK(pc) ((void)0)
#endif

/* ---- core entry points ---- */
void cpu_reset(void);
void cpu_run(void);          /* runs until yield_at */
void interp_step(void);      /* one interpreted instruction (gen_interp.c) */
void interp_run(void);       /* interpreter loop */
void bad_opcode(uint8_t op, uint16_t pc);
extern uint64_t interp_count;
extern const int recomp_instr_count;
extern int trace_enabled;

#endif
