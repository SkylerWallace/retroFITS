// See rui_x64.h. Checked against capstone over the game's code by tests/x64_check.cpp (tools/x64_reference.py).
#include "rui_x64.h"
#include <string.h>

namespace rui {
namespace {

// Operand forms per opcode, 16 per row:
//   .  nothing          M  ModRM            b  imm8              B  ModRM + imm8
//   z  imm32 (16 with 66)                   Z  ModRM + imm32 (16 with 66)
//   d  rel32            w  imm16            v  mov r, imm (B8+r: 64 with REX.W, 16 with 66)
//   a  moffs (4 with 67, else 8)            e  enter (imm16 + imm8)
//   f  F6 group (imm8 for /0 and /1)        F  F7 group (imm32, 16 with 66, for /0 and /1)
//   X  not decoded here (prefixes, VEX/EVEX escapes, 0F, invalid in 64-bit mode)
const char kOneByte[] =
    "MMMMbzXXMMMMbzXX"   // 00
    "MMMMbzXXMMMMbzXX"   // 10
    "MMMMbzXXMMMMbzXX"   // 20
    "MMMMbzXXMMMMbzXX"   // 30
    "XXXXXXXXXXXXXXXX"   // 40 REX
    "................"   // 50
    "XXXMXXXXzZbB...."   // 60
    "bbbbbbbbbbbbbbbb"   // 70 jcc rel8
    "BZXBMMMMMMMMMMMM"   // 80
    "..........X....."   // 90
    "aaaa....bz......"   // A0
    "bbbbbbbbvvvvvvvv"   // B0
    "BBw.XXBZe.w..bX."   // C0
    "MMMMXXX.MMMMMMMM"   // D0
    "bbbbbbbbddXb...."   // E0
    "X.XX..fF......MM";  // F0

const char kTwoByte[] =
    "MMMMX.....X.XM.X"   // 00
    "MMMMMMMMMMMMMMMM"   // 10
    "MMMMXXXXMMMMMMMM"   // 20
    "........XXXXXXXX"   // 30 (38 and 3A are the three-byte maps)
    "MMMMMMMMMMMMMMMM"   // 40
    "MMMMMMMMMMMMMMMM"   // 50
    "MMMMMMMMMMMMMMMM"   // 60
    "BBBBMMM.MMMMMMMM"   // 70
    "dddddddddddddddd"   // 80 jcc rel32
    "MMMMMMMMMMMMMMMM"   // 90
    "...MBMXX...MBMMM"   // A0
    "MMMMMMMMMMBMMMMM"   // B0
    "MMBMBBBM........"   // C0
    "MMMMMMMMMMMMMMMM"   // D0
    "MMMMMMMMMMMMMMMM"   // E0
    "MMMMMMMMMMMMMMMM";  // F0

static_assert(sizeof kOneByte == 257 && sizeof kTwoByte == 257, "256 forms per table");

struct Reader {
    const uint8_t* p;
    size_t avail;
    size_t at = 0;
    bool ok = true;
    uint8_t Byte()
    {
        if (at >= avail || at >= 15) { ok = false; return 0; }
        return p[at++];
    }
    int64_t Signed(int size)
    {
        if (at + size > avail || at + size > 15) { ok = false; return 0; }
        int64_t v = 0;
        switch (size) {
        case 1: v = int8_t(p[at]); break;
        case 2: { int16_t x; memcpy(&x, p + at, 2); v = x; break; }
        case 4: { int32_t x; memcpy(&x, p + at, 4); v = x; break; }
        case 8: memcpy(&v, p + at, 8); break;
        default: ok = false; return 0;
        }
        at += size;
        return v;
    }
};

bool ModRM(Reader& r, Insn* i)
{
    i->has_modrm = true;
    i->modrm = r.Byte();
    const int mod = i->modrm >> 6, rm = i->modrm & 7;
    if (mod == 3) return r.ok;
    int disp = mod == 1 ? 1 : mod == 2 ? 4 : 0;
    if (rm == 4) {
        i->has_sib = true;
        i->sib = r.Byte();
        if (mod == 0 && (i->sib & 7) == 5) disp = 4;
    } else if (mod == 0 && rm == 5) {
        i->rip = true;
        disp = 4;
    }
    if (disp) {
        i->disp_at = uint8_t(r.at);
        i->disp_size = uint8_t(disp);
        i->disp = int32_t(r.Signed(disp));
    }
    return r.ok;
}

bool Imm(Reader& r, Insn* i, int size)
{
    i->imm_size = uint8_t(size);
    i->imm = r.Signed(size);
    return r.ok;
}

}  // namespace

int Insn::Base() const
{
    if (!Mem() || rip) return -1;
    if (has_sib) {
        if ((sib & 7) == 5 && Mod() == 0) return -1;
        return ((rex & 1) << 3) | (sib & 7);
    }
    return ((rex & 1) << 3) | (modrm & 7);
}

bool Decode(const uint8_t* code, size_t avail, Insn* out)
{
    Insn i;
    Reader r{code, avail};
    bool addr32 = false;
    uint8_t b = r.Byte();
    // legacy prefixes, then an optional REX
    for (;;) {
        if (!r.ok) return false;
        if (b == 0x66) i.opsize = true;
        else if (b == 0x67) addr32 = true;
        else if (b == 0xF0 || b == 0xF2 || b == 0xF3 || b == 0x2E || b == 0x36 || b == 0x3E || b == 0x26 ||
                 b == 0x64 || b == 0x65) {
        } else break;
        b = r.Byte();
    }
    if ((b & 0xF0) == 0x40) {
        i.rex = b;
        b = r.Byte();
        if (!r.ok) return false;
    }
    char form;
    if (b == 0xC4 || b == 0xC5 || b == 0x62) {
        if (i.rex) return false;
        i.vex = true;
        uint8_t R, X = 1, B = 1, W = 0, mm;
        if (b == 0xC5) {
            const uint8_t p1 = r.Byte();
            R = uint8_t(!(p1 >> 7));
            X = 0; B = 0;
            mm = 1;
            if ((p1 & 3) == 1) i.opsize = true;
        } else if (b == 0xC4) {
            const uint8_t p1 = r.Byte(), p2 = r.Byte();
            R = uint8_t(!(p1 & 0x80)); X = uint8_t(!(p1 & 0x40)); B = uint8_t(!(p1 & 0x20));
            mm = p1 & 0x1F;
            W = p2 >> 7;
            if ((p2 & 3) == 1) i.opsize = true;
        } else {
            const uint8_t p0 = r.Byte(), p1 = r.Byte();
            r.Byte();   // P2: masking, vector length, broadcast (no effect on the length)
            R = uint8_t(!(p0 & 0x80)); X = uint8_t(!(p0 & 0x40)); B = uint8_t(!(p0 & 0x20));
            mm = p0 & 3;
            W = p1 >> 7;
            if ((p1 & 3) == 1) i.opsize = true;
        }
        if (!r.ok || mm < 1 || mm > 3) return false;
        i.rex = uint8_t(0x40 | (W << 3) | (R << 2) | (X << 1) | B);
        i.map = mm;
        i.op = r.Byte();
        form = mm == 1 ? kTwoByte[i.op] : mm == 2 ? 'M' : 'B';
        if (form == 'X' || form == 'd' || form == '.') {
            // VEX map 1 has no branches; zero-operand forms (vzeroupper/vzeroall) are the only '.' ones
            if (!(mm == 1 && i.op == 0x77)) return false;
        }
    } else if (b == 0x0F) {
        const uint8_t b2 = r.Byte();
        if (b2 == 0x38) { i.map = 2; i.op = r.Byte(); form = 'M'; }
        else if (b2 == 0x3A) { i.map = 3; i.op = r.Byte(); form = 'B'; }
        else { i.map = 1; i.op = b2; form = kTwoByte[b2]; }
    } else {
        i.map = 0;
        i.op = b;
        form = kOneByte[b];
    }
    if (!r.ok || form == 'X') return false;
    const int z = i.opsize ? 2 : 4;
    bool ok = true;
    switch (form) {
    case '.': break;
    case 'M': ok = ModRM(r, &i); break;
    case 'b': ok = Imm(r, &i, 1); break;
    case 'B': ok = ModRM(r, &i) && Imm(r, &i, 1); break;
    case 'z': ok = Imm(r, &i, z); break;
    case 'Z': ok = ModRM(r, &i) && Imm(r, &i, z); break;
    case 'd': ok = Imm(r, &i, 4); break;
    case 'w': ok = Imm(r, &i, 2); break;
    case 'v': ok = Imm(r, &i, (i.rex & 8) ? 8 : z); break;
    case 'a': ok = Imm(r, &i, addr32 ? 4 : 8); break;
    case 'e': ok = Imm(r, &i, 2) && (r.Byte(), r.ok); break;
    case 'f': ok = ModRM(r, &i) && (i.RegLow() > 1 || Imm(r, &i, 1)); break;
    case 'F': ok = ModRM(r, &i) && (i.RegLow() > 1 || Imm(r, &i, z)); break;
    default: return false;
    }
    if (!ok || !r.ok) return false;
    i.len = uint8_t(r.at);
    *out = i;
    return true;
}

}  // namespace rui
