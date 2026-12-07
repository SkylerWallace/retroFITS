// A small x64 instruction decoder for the site resolver (rui_resolve.cpp): the length of each instruction and the
// parts the resolver reads (opcode, ModRM, displacement, immediate). It covers the integer, SSE, VEX and EVEX forms a
// compiler emits; anything it can't decode stops the walk (Decode returns false), so a walk never guesses.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

struct Insn {
    uint8_t len = 0;
    uint8_t map = 0;          // 0: one-byte opcodes, 1: 0F, 2: 0F 38, 3: 0F 3A
    uint8_t op = 0;           // the opcode byte in that map
    uint8_t rex = 0;          // the REX byte, 0 if none (VEX/EVEX: R, X, B and W folded in)
    bool vex = false;         // VEX or EVEX encoded
    bool opsize = false;      // 66 prefix
    bool has_modrm = false;
    uint8_t modrm = 0;
    bool has_sib = false;
    uint8_t sib = 0;
    bool rip = false;         // [rip + disp32]
    uint8_t disp_size = 0;    // 0, 1 or 4
    uint8_t disp_at = 0;      // offset of the displacement in the instruction
    int32_t disp = 0;
    uint8_t imm_size = 0;     // 0, 1, 2, 4 or 8 (a rel8/rel32 branch target counts as an immediate)
    int64_t imm = 0;

    int Mod() const { return modrm >> 6; }
    int Reg() const { return ((rex & 4) << 1) | ((modrm >> 3) & 7); }   // the ModRM reg field, REX.R applied
    int RegLow() const { return (modrm >> 3) & 7; }                     // the bare reg field (opcode groups)
    int Rm() const { return ((rex & 1) << 3) | (modrm & 7); }           // register operand when Mod() == 3
    bool Mem() const { return has_modrm && Mod() != 3; }
    // The memory operand's base register (REX.B applied), or -1 for [rip + d] and SIB forms without a base.
    int Base() const;
    bool W() const { return (rex & 8) != 0; }
};

// Decodes the instruction at code (at most avail bytes readable). False if it isn't one this decoder knows.
bool Decode(const uint8_t* code, size_t avail, Insn* out);

// The address a rip-relative operand or a rel8/rel32 branch refers to, given the instruction's address.
inline uint64_t RipTarget(uint64_t at, const Insn& i) { return at + i.len + int64_t(i.disp); }
inline uint64_t BranchTarget(uint64_t at, const Insn& i) { return at + i.len + i.imm; }

}  // namespace rui
