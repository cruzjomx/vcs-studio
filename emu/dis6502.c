/*
 * dis6502.c - 6502 disassembler for the debugger (documented opcodes; the
 * others show as "???").
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "a26emu.h"

enum { IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL };
static const int mode_len[] = { 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 2, 2, 2 };

typedef struct { const char *m; unsigned char mode; } op;

#define O(n, md) { n, md }
static const op ops[256] = {
 O("BRK",IMP),O("ORA",IZX),O("???",IMP),O("???",IMP),O("???",IMP),O("ORA",ZP),O("ASL",ZP),O("???",IMP),
 O("PHP",IMP),O("ORA",IMM),O("ASL",ACC),O("???",IMP),O("???",IMP),O("ORA",ABS),O("ASL",ABS),O("???",IMP),
 O("BPL",REL),O("ORA",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("ORA",ZPX),O("ASL",ZPX),O("???",IMP),
 O("CLC",IMP),O("ORA",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("ORA",ABX),O("ASL",ABX),O("???",IMP),
 O("JSR",ABS),O("AND",IZX),O("???",IMP),O("???",IMP),O("BIT",ZP),O("AND",ZP),O("ROL",ZP),O("???",IMP),
 O("PLP",IMP),O("AND",IMM),O("ROL",ACC),O("???",IMP),O("BIT",ABS),O("AND",ABS),O("ROL",ABS),O("???",IMP),
 O("BMI",REL),O("AND",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("AND",ZPX),O("ROL",ZPX),O("???",IMP),
 O("SEC",IMP),O("AND",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("AND",ABX),O("ROL",ABX),O("???",IMP),
 O("RTI",IMP),O("EOR",IZX),O("???",IMP),O("???",IMP),O("???",IMP),O("EOR",ZP),O("LSR",ZP),O("???",IMP),
 O("PHA",IMP),O("EOR",IMM),O("LSR",ACC),O("???",IMP),O("JMP",ABS),O("EOR",ABS),O("LSR",ABS),O("???",IMP),
 O("BVC",REL),O("EOR",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("EOR",ZPX),O("LSR",ZPX),O("???",IMP),
 O("CLI",IMP),O("EOR",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("EOR",ABX),O("LSR",ABX),O("???",IMP),
 O("RTS",IMP),O("ADC",IZX),O("???",IMP),O("???",IMP),O("???",IMP),O("ADC",ZP),O("ROR",ZP),O("???",IMP),
 O("PLA",IMP),O("ADC",IMM),O("ROR",ACC),O("???",IMP),O("JMP",IND),O("ADC",ABS),O("ROR",ABS),O("???",IMP),
 O("BVS",REL),O("ADC",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("ADC",ZPX),O("ROR",ZPX),O("???",IMP),
 O("SEI",IMP),O("ADC",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("ADC",ABX),O("ROR",ABX),O("???",IMP),
 O("???",IMP),O("STA",IZX),O("???",IMP),O("???",IMP),O("STY",ZP),O("STA",ZP),O("STX",ZP),O("???",IMP),
 O("DEY",IMP),O("???",IMP),O("TXA",IMP),O("???",IMP),O("STY",ABS),O("STA",ABS),O("STX",ABS),O("???",IMP),
 O("BCC",REL),O("STA",IZY),O("???",IMP),O("???",IMP),O("STY",ZPX),O("STA",ZPX),O("STX",ZPY),O("???",IMP),
 O("TYA",IMP),O("STA",ABY),O("TXS",IMP),O("???",IMP),O("???",IMP),O("STA",ABX),O("???",IMP),O("???",IMP),
 O("LDY",IMM),O("LDA",IZX),O("LDX",IMM),O("???",IMP),O("LDY",ZP),O("LDA",ZP),O("LDX",ZP),O("???",IMP),
 O("TAY",IMP),O("LDA",IMM),O("TAX",IMP),O("???",IMP),O("LDY",ABS),O("LDA",ABS),O("LDX",ABS),O("???",IMP),
 O("BCS",REL),O("LDA",IZY),O("???",IMP),O("???",IMP),O("LDY",ZPX),O("LDA",ZPX),O("LDX",ZPY),O("???",IMP),
 O("CLV",IMP),O("LDA",ABY),O("TSX",IMP),O("???",IMP),O("LDY",ABX),O("LDA",ABX),O("LDX",ABY),O("???",IMP),
 O("CPY",IMM),O("CMP",IZX),O("???",IMP),O("???",IMP),O("CPY",ZP),O("CMP",ZP),O("DEC",ZP),O("???",IMP),
 O("INY",IMP),O("CMP",IMM),O("DEX",IMP),O("???",IMP),O("CPY",ABS),O("CMP",ABS),O("DEC",ABS),O("???",IMP),
 O("BNE",REL),O("CMP",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("CMP",ZPX),O("DEC",ZPX),O("???",IMP),
 O("CLD",IMP),O("CMP",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("CMP",ABX),O("DEC",ABX),O("???",IMP),
 O("CPX",IMM),O("SBC",IZX),O("???",IMP),O("???",IMP),O("CPX",ZP),O("SBC",ZP),O("INC",ZP),O("???",IMP),
 O("INX",IMP),O("SBC",IMM),O("NOP",IMP),O("???",IMP),O("CPX",ABS),O("SBC",ABS),O("INC",ABS),O("???",IMP),
 O("BEQ",REL),O("SBC",IZY),O("???",IMP),O("???",IMP),O("???",IMP),O("SBC",ZPX),O("INC",ZPX),O("???",IMP),
 O("SED",IMP),O("SBC",ABY),O("???",IMP),O("???",IMP),O("???",IMP),O("SBC",ABX),O("INC",ABX),O("???",IMP),
};

int a26emu_disasm(uint16_t pc, char *out, int n, const char *(*name)(uint16_t addr))
{
    uint8_t opc = a26emu_peek(pc), lo = a26emu_peek((uint16_t)(pc + 1)), hi = a26emu_peek((uint16_t)(pc + 2));
    const op *o = &ops[opc];
    uint16_t w = (uint16_t)(lo | hi << 8);
    char arg[64] = "";
    const char *nm = NULL;
    if (o->mode == ZP || o->mode == ZPX || o->mode == ZPY || o->mode == IZX || o->mode == IZY) nm = name ? name(lo) : NULL;
    if (o->mode == ABS || o->mode == ABX || o->mode == ABY || o->mode == IND) nm = name ? name(w) : NULL;
    if (o->mode == REL) { w = (uint16_t)(pc + 2 + (int8_t)lo); nm = name ? name(w) : NULL; }
    char a[40];
    if (nm) snprintf(a, sizeof a, "%s", nm);
    else if (o->mode == ZP || o->mode == ZPX || o->mode == ZPY || o->mode == IZX || o->mode == IZY) snprintf(a, sizeof a, "$%02X", lo);
    else snprintf(a, sizeof a, "$%04X", w);
    switch (o->mode) {
    case ACC: strcpy(arg, "A"); break;
    case IMM: snprintf(arg, sizeof arg, "#$%02X%s", lo, lo <= 0x23 ? "  ; fast fetch" : ""); break;
    case ZP: case ABS: case REL: snprintf(arg, sizeof arg, "%s", a); break;
    case ZPX: case ABX: snprintf(arg, sizeof arg, "%s,X", a); break;
    case ZPY: case ABY: snprintf(arg, sizeof arg, "%s,Y", a); break;
    case IND: snprintf(arg, sizeof arg, "(%s)", a); break;
    case IZX: snprintf(arg, sizeof arg, "(%s,X)", a); break;
    case IZY: snprintf(arg, sizeof arg, "(%s),Y", a); break;
    default: break;
    }
    snprintf(out, (size_t)n, "%s %s", o->m, arg);
    return mode_len[o->mode];
}
