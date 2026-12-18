/*
 * gen_interp.c - 6502 interpreter, one case per opcode (generated table).
 *
 * Originally written for Space Hive (JCV) and adapted for VCS Studio.
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cpu.h"

void interp_step(void)
{
    uint16_t pc0 = PC;
    uint8_t opc = FETCH(pc0);
    interp_count++;
    switch (opc) {
    case 0x00: { /* BRK imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(7); { uint16_t r = (uint16_t)(pc0 + 2); PUSH(r >> 8); PUSH(r & 0xFF); } PUSH(GETP() | 0x10); fI = 1; PC = (uint16_t)(RD(0x1FFE) | (RD(0x1FFF) << 8));
        break; }
    case 0x01: { /* ORA indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x04: { /* NOP zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x05: { /* ORA zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x06: { /* ASL zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); fC = v >> 7; v <<= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x08: { /* PHP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(3); PUSH(GETP() | 0x10);
        break; }
    case 0x09: { /* ORA imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; A |= v; NZ(A); }
        break; }
    case 0x0A: { /* ASL acc */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); { uint8_t v = A; fC = v >> 7; v <<= 1; NZ(v); A = v; }
        break; }
    case 0x0C: { /* NOP abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x0D: { /* ORA abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x0E: { /* ASL abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); fC = v >> 7; v <<= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x10: { /* BPL rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (!fN) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0x11: { /* ORA indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x14: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x15: { /* ORA zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x16: { /* ASL zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); fC = v >> 7; v <<= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x18: { /* CLC imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fC = 0;
        break; }
    case 0x19: { /* ORA absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x1A: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0x1C: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x1D: { /* ORA absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); A |= v; NZ(A); }
        break; }
    case 0x1E: { /* ASL absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); fC = v >> 7; v <<= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x20: { /* JSR abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        CYC(6); { uint16_t r = (uint16_t)(pc0 + 2); PUSH(r >> 8); PUSH(r & 0xFF); } PC = o;
        break; }
    case 0x21: { /* AND indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x24: { /* BIT zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); fZ = !(A & v); fN = v & 0x80; fV = (v >> 6) & 1; }
        break; }
    case 0x25: { /* AND zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x26: { /* ROL zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); { uint8_t c = fC; fC = v >> 7; v = (uint8_t)((v << 1) | c); } NZ(v); WR(ea, v); }
        break; }
    case 0x28: { /* PLP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(4); SETP(PULL());
        break; }
    case 0x29: { /* AND imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; A &= v; NZ(A); }
        break; }
    case 0x2A: { /* ROL acc */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); { uint8_t v = A; { uint8_t c = fC; fC = v >> 7; v = (uint8_t)((v << 1) | c); } NZ(v); A = v; }
        break; }
    case 0x2C: { /* BIT abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); fZ = !(A & v); fN = v & 0x80; fV = (v >> 6) & 1; }
        break; }
    case 0x2D: { /* AND abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x2E: { /* ROL abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); { uint8_t c = fC; fC = v >> 7; v = (uint8_t)((v << 1) | c); } NZ(v); WR(ea, v); }
        break; }
    case 0x30: { /* BMI rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (fN) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0x31: { /* AND indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x34: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x35: { /* AND zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x36: { /* ROL zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); { uint8_t c = fC; fC = v >> 7; v = (uint8_t)((v << 1) | c); } NZ(v); WR(ea, v); }
        break; }
    case 0x38: { /* SEC imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fC = 1;
        break; }
    case 0x39: { /* AND absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x3A: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0x3C: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x3D: { /* AND absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); A &= v; NZ(A); }
        break; }
    case 0x3E: { /* ROL absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); { uint8_t c = fC; fC = v >> 7; v = (uint8_t)((v << 1) | c); } NZ(v); WR(ea, v); }
        break; }
    case 0x40: { /* RTI imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(6); SETP(PULL()); { uint8_t lo = PULL(); uint8_t hi = PULL(); PC = (uint16_t)((hi << 8) | lo); }
        break; }
    case 0x41: { /* EOR indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x44: { /* NOP zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x45: { /* EOR zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x46: { /* LSR zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); fC = v & 1; v >>= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x48: { /* PHA imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(3); PUSH(A);
        break; }
    case 0x49: { /* EOR imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; A ^= v; NZ(A); }
        break; }
    case 0x4A: { /* LSR acc */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); { uint8_t v = A; fC = v & 1; v >>= 1; NZ(v); A = v; }
        break; }
    case 0x4C: { /* JMP abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        if (dpc_on == 2 && dpc_ff && o == 0x0000) { uint8_t lo = cdfj_fetch(0x21); o = (uint16_t)(lo | (cdfj_fetch(0x21) << 8)); }
        CYC(3); PC = o;
        break; }
    case 0x4D: { /* EOR abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x4E: { /* LSR abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); fC = v & 1; v >>= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x50: { /* BVC rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (!fV) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0x51: { /* EOR indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x54: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x55: { /* EOR zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x56: { /* LSR zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); fC = v & 1; v >>= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x58: { /* CLI imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fI = 0;
        break; }
    case 0x59: { /* EOR absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x5A: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0x5C: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x5D: { /* EOR absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); A ^= v; NZ(A); }
        break; }
    case 0x5E: { /* LSR absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); fC = v & 1; v >>= 1; NZ(v); WR(ea, v); }
        break; }
    case 0x60: { /* RTS imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(6); { uint8_t lo = PULL(); uint8_t hi = PULL(); PC = (uint16_t)(((hi << 8) | lo) + 1); }
        break; }
    case 0x61: { /* ADC indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x64: { /* NOP zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x65: { /* ADC zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x66: { /* ROR zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); { uint8_t c = fC; fC = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); } NZ(v); WR(ea, v); }
        break; }
    case 0x68: { /* PLA imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(4); A = PULL(); NZ(A);
        break; }
    case 0x69: { /* ADC imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_adc(v); }
        break; }
    case 0x6A: { /* ROR acc */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); { uint8_t v = A; { uint8_t c = fC; fC = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); } NZ(v); A = v; }
        break; }
    case 0x6C: { /* JMP ind */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        CYC(5); PC = (uint16_t)(RD(o) | (RD((uint16_t)((o & 0xFF00) | ((o + 1) & 0xFF))) << 8));
        break; }
    case 0x6D: { /* ADC abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x6E: { /* ROR abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); { uint8_t c = fC; fC = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); } NZ(v); WR(ea, v); }
        break; }
    case 0x70: { /* BVS rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (fV) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0x71: { /* ADC indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x74: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x75: { /* ADC zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x76: { /* ROR zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); { uint8_t c = fC; fC = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); } NZ(v); WR(ea, v); }
        break; }
    case 0x78: { /* SEI imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fI = 1;
        break; }
    case 0x79: { /* ADC absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x7A: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0x7C: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0x7D: { /* ADC absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); op_adc(v); }
        break; }
    case 0x7E: { /* ROR absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); { uint8_t c = fC; fC = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); } NZ(v); WR(ea, v); }
        break; }
    case 0x80: { /* NOP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; (void)v; }
        break; }
    case 0x81: { /* STA indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); WR(ea, A); }
        break; }
    case 0x82: { /* NOP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; (void)v; }
        break; }
    case 0x83: { /* SAX indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); WR(ea, (uint8_t)(A & X)); }
        break; }
    case 0x84: { /* STY zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); WR(ea, Y); }
        break; }
    case 0x85: { /* STA zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); WR(ea, A); }
        break; }
    case 0x86: { /* STX zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); WR(ea, X); }
        break; }
    case 0x87: { /* SAX zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); WR(ea, (uint8_t)(A & X)); }
        break; }
    case 0x88: { /* DEY imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); Y--; NZ(Y);
        break; }
    case 0x89: { /* NOP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; (void)v; }
        break; }
    case 0x8A: { /* TXA imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); A = X; NZ(A);
        break; }
    case 0x8C: { /* STY abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); WR(ea, Y); }
        break; }
    case 0x8D: { /* STA abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); WR(ea, A); }
        break; }
    case 0x8E: { /* STX abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); WR(ea, X); }
        break; }
    case 0x8F: { /* SAX abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); WR(ea, (uint8_t)(A & X)); }
        break; }
    case 0x90: { /* BCC rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (!fC) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0x91: { /* STA indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(6); WR(ea, A); }
        break; }
    case 0x94: { /* STY zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); WR(ea, Y); }
        break; }
    case 0x95: { /* STA zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); WR(ea, A); }
        break; }
    case 0x96: { /* STX zpy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + Y); CYC(4); WR(ea, X); }
        break; }
    case 0x97: { /* SAX zpy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + Y); CYC(4); WR(ea, (uint8_t)(A & X)); }
        break; }
    case 0x98: { /* TYA imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); A = Y; NZ(A);
        break; }
    case 0x99: { /* STA absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(5); WR(ea, A); }
        break; }
    case 0x9A: { /* TXS imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); S = X;
        break; }
    case 0x9D: { /* STA absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(5); WR(ea, A); }
        break; }
    case 0xA0: { /* LDY imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; Y = v; NZ(Y); }
        break; }
    case 0xA1: { /* LDA indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xA2: { /* LDX imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; X = v; NZ(X); }
        break; }
    case 0xA3: { /* LAX indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xA4: { /* LDY zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); Y = v; NZ(Y); }
        break; }
    case 0xA5: { /* LDA zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xA6: { /* LDX zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); X = v; NZ(X); }
        break; }
    case 0xA7: { /* LAX zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xA8: { /* TAY imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); Y = A; NZ(Y);
        break; }
    case 0xA9: { /* LDA imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        if (dpc_on == 2) { if (dpc_ff && o <= 0x23 && (pc0 & 0x1000)) o = cdfj_fetch(o); }
        else if (dpc_ff && o < 0x28 && (pc0 & 0x1000)) o = dpc_read(o);
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; A = v; NZ(A); }
        break; }
    case 0xAA: { /* TAX imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); X = A; NZ(X);
        break; }
    case 0xAC: { /* LDY abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); Y = v; NZ(Y); }
        break; }
    case 0xAD: { /* LDA abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xAE: { /* LDX abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); X = v; NZ(X); }
        break; }
    case 0xAF: { /* LAX abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xB0: { /* BCS rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (fC) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0xB1: { /* LDA indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xB3: { /* LAX indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xB4: { /* LDY zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); Y = v; NZ(Y); }
        break; }
    case 0xB5: { /* LDA zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xB6: { /* LDX zpy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + Y); CYC(4); uint8_t v = RD(ea); X = v; NZ(X); }
        break; }
    case 0xB7: { /* LAX zpy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + Y); CYC(4); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xB8: { /* CLV imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fV = 0;
        break; }
    case 0xB9: { /* LDA absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xBA: { /* TSX imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); X = S; NZ(X);
        break; }
    case 0xBC: { /* LDY absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); Y = v; NZ(Y); }
        break; }
    case 0xBD: { /* LDA absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); A = v; NZ(A); }
        break; }
    case 0xBE: { /* LDX absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); X = v; NZ(X); }
        break; }
    case 0xBF: { /* LAX absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); A = X = v; NZ(A); }
        break; }
    case 0xC0: { /* CPY imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_cmp(Y, v); }
        break; }
    case 0xC1: { /* CMP indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xC2: { /* NOP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; (void)v; }
        break; }
    case 0xC3: { /* DCP indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(8); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xC4: { /* CPY zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); op_cmp(Y, v); }
        break; }
    case 0xC5: { /* CMP zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xC6: { /* DEC zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); v--; NZ(v); WR(ea, v); }
        break; }
    case 0xC7: { /* DCP zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xC8: { /* INY imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); Y++; NZ(Y);
        break; }
    case 0xC9: { /* CMP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_cmp(A, v); }
        break; }
    case 0xCA: { /* DEX imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); X--; NZ(X);
        break; }
    case 0xCC: { /* CPY abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); op_cmp(Y, v); }
        break; }
    case 0xCD: { /* CMP abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xCE: { /* DEC abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); v--; NZ(v); WR(ea, v); }
        break; }
    case 0xCF: { /* DCP abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xD0: { /* BNE rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (!fZ) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0xD1: { /* CMP indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xD3: { /* DCP indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(8); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xD4: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0xD5: { /* CMP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xD6: { /* DEC zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); v--; NZ(v); WR(ea, v); }
        break; }
    case 0xD7: { /* DCP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xD8: { /* CLD imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fD = 0;
        break; }
    case 0xD9: { /* CMP absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xDA: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0xDB: { /* DCP absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(7); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xDC: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0xDD: { /* CMP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); op_cmp(A, v); }
        break; }
    case 0xDE: { /* DEC absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); v--; NZ(v); WR(ea, v); }
        break; }
    case 0xDF: { /* DCP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); v--; op_cmp(A, v); WR(ea, v); }
        break; }
    case 0xE0: { /* CPX imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_cmp(X, v); }
        break; }
    case 0xE1: { /* SBC indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(6); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xE2: { /* NOP imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; (void)v; }
        break; }
    case 0xE3: { /* ISB indx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint8_t p = (uint8_t)(o + X); uint16_t ea = (uint16_t)(RD(p) | (RD((uint8_t)(p + 1)) << 8)); CYC(8); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xE4: { /* CPX zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); op_cmp(X, v); }
        break; }
    case 0xE5: { /* SBC zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(3); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xE6: { /* INC zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); v++; NZ(v); WR(ea, v); }
        break; }
    case 0xE7: { /* ISB zp */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = o; CYC(5); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xE8: { /* INX imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); X++; NZ(X);
        break; }
    case 0xE9: { /* SBC imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_sbc(v); }
        break; }
    case 0xEA: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0xEB: { /* SBC imm */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); { uint8_t v = o; op_sbc(v); }
        break; }
    case 0xEC: { /* CPX abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); op_cmp(X, v); }
        break; }
    case 0xED: { /* SBC abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(4); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xEE: { /* INC abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); v++; NZ(v); WR(ea, v); }
        break; }
    case 0xEF: { /* ISB abs */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = o; CYC(6); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xF0: { /* BEQ rel */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        CYC(2); if (fZ) { uint16_t t = (uint16_t)(PC + (int8_t)o); CYC(1 + (((t ^ PC) & 0xFF00) != 0)); PC = t; }
        break; }
    case 0xF1: { /* SBC indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(5 + (((bp & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xF3: { /* ISB indy */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t bp = (uint16_t)(RD(o) | (RD((uint8_t)(o + 1)) << 8)); uint16_t ea = (uint16_t)(bp + Y); CYC(8); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xF4: { /* NOP zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0xF5: { /* SBC zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(4); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xF6: { /* INC zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); v++; NZ(v); WR(ea, v); }
        break; }
    case 0xF7: { /* ISB zpx */
        uint8_t o = FETCH((uint16_t)(pc0 + 1));
        PC = (uint16_t)(pc0 + 2);
        { uint16_t ea = (uint8_t)(o + X); CYC(6); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xF8: { /* SED imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); fD = 1;
        break; }
    case 0xF9: { /* SBC absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(4 + (((o & 0xFF) + Y) >> 8)); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xFA: { /* NOP imp */
        PC = (uint16_t)(pc0 + 1);
        CYC(2); 
        break; }
    case 0xFB: { /* ISB absy */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + Y); CYC(7); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    case 0xFC: { /* NOP absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); (void)v; }
        break; }
    case 0xFD: { /* SBC absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(4 + (((o & 0xFF) + X) >> 8)); uint8_t v = RD(ea); op_sbc(v); }
        break; }
    case 0xFE: { /* INC absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); v++; NZ(v); WR(ea, v); }
        break; }
    case 0xFF: { /* ISB absx */
        uint16_t o = (uint16_t)(FETCH((uint16_t)(pc0 + 1)) | (FETCH((uint16_t)(pc0 + 2)) << 8));
        PC = (uint16_t)(pc0 + 3);
        { uint16_t ea = (uint16_t)(o + X); CYC(7); uint8_t v = RD(ea); v++; op_sbc(v); WR(ea, v); }
        break; }
    default: /* unsupported opcode: treated as a 1-byte NOP */
        PC = (uint16_t)(pc0 + 1); CYC(2); bad_opcode(opc, pc0); break;
    }
}
