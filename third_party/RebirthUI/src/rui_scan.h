// Vectorized (SSE2, present on every x64 CPU) searches of the game image for the runtime resolver: sixteen positions per
// step instead of one, so a whole-.text pass costs milliseconds. Each reports candidate positions only; the caller
// checks them.
#pragma once
#include <emmintrin.h>
#include <intrin.h>
#include <stdint.h>
#include <string.h>

namespace rui {

// Every position r in p[0, n) where the little-endian int32 at p+r, plus r, equals k (mod 2^32): the rel32 fields
// that, read at r, point at one target (a rel32 at r points at r + 4 + d, so k is target - 4 relative to p).
template <class F>
void ScanRel32To(const uint8_t* p, size_t n, uint32_t k, F&& on_hit)
{
    if (n < 4) return;
    const size_t last = n - 4;    // the last position whose int32 is whole
    size_t o = 0;
    if (n >= 19) {
        const __m128i b0 = _mm_setr_epi32(0, 4, 8, 12), b1 = _mm_setr_epi32(1, 5, 9, 13);
        const __m128i b2 = _mm_setr_epi32(2, 6, 10, 14), b3 = _mm_setr_epi32(3, 7, 11, 15);
        __m128i kv = _mm_set1_epi32(int32_t(k));
        const __m128i step = _mm_set1_epi32(16);
        for (; o + 19 <= n; o += 16, kv = _mm_sub_epi32(kv, step)) {
            // the int32s at o + j + 4i, each plus its position's offset in the block j + 4i
            const __m128i e0 = _mm_cmpeq_epi32(_mm_add_epi32(_mm_loadu_si128((const __m128i*)(p + o)), b0), kv);
            const __m128i e1 = _mm_cmpeq_epi32(_mm_add_epi32(_mm_loadu_si128((const __m128i*)(p + o + 1)), b1), kv);
            const __m128i e2 = _mm_cmpeq_epi32(_mm_add_epi32(_mm_loadu_si128((const __m128i*)(p + o + 2)), b2), kv);
            const __m128i e3 = _mm_cmpeq_epi32(_mm_add_epi32(_mm_loadu_si128((const __m128i*)(p + o + 3)), b3), kv);
            if (!_mm_movemask_epi8(_mm_or_si128(_mm_or_si128(e0, e1), _mm_or_si128(e2, e3)))) continue;
            for (size_t r = o; r < o + 16; ++r) {
                int32_t d;
                memcpy(&d, p + r, 4);
                if (uint32_t(d) + uint32_t(r) == k) on_hit(r);
            }
        }
    }
    for (size_t r = o; r <= last; ++r) {
        int32_t d;
        memcpy(&d, p + r, 4);
        if (uint32_t(d) + uint32_t(r) == k) on_hit(r);
    }
}

// Every position i in p[0, n - 6] holding `lea r64, [rip+d32]` (REX.W 48 or 4C, 8D, ModRM mod 00 rm 101).
template <class F>
void ScanLeaRip(const uint8_t* p, size_t n, F&& on_hit)
{
    if (n < 7) return;
    const size_t last = n - 7;
    size_t o = 0;
    const __m128i fb = _mm_set1_epi8(-5), x48 = _mm_set1_epi8(0x48), x8d = _mm_set1_epi8(-115);
    const __m128i c7 = _mm_set1_epi8(-57), x05 = _mm_set1_epi8(0x05);
    for (; o + 16 <= last + 1; o += 16) {
        const __m128i a = _mm_cmpeq_epi8(_mm_and_si128(_mm_loadu_si128((const __m128i*)(p + o)), fb), x48);
        const __m128i b = _mm_cmpeq_epi8(_mm_loadu_si128((const __m128i*)(p + o + 1)), x8d);
        const __m128i c = _mm_cmpeq_epi8(_mm_and_si128(_mm_loadu_si128((const __m128i*)(p + o + 2)), c7), x05);
        unsigned m = unsigned(_mm_movemask_epi8(_mm_and_si128(_mm_and_si128(a, b), c)));
        while (m) {
            unsigned long bit;
            _BitScanForward(&bit, m);
            m &= m - 1;
            on_hit(o + bit);
        }
    }
    for (size_t i = o; i <= last; ++i)
        if ((p[i] & 0xFB) == 0x48 && p[i + 1] == 0x8D && (p[i + 2] & 0xC7) == 0x05) on_hit(i);
}

// How many 8-aligned qwords in p[0, n) (p 8-aligned) equal want.
inline int CountQwords(const uint8_t* p, size_t n, uint64_t want)
{
    int count = 0;
    size_t o = 0;
    const __m128i w = _mm_set1_epi64x(int64_t(want));
    for (; o + 32 <= n; o += 32) {
        const __m128i e0 = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)(p + o)), w);
        const __m128i e1 = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)(p + o + 16)), w);
        if (!_mm_movemask_epi8(_mm_or_si128(e0, e1))) continue;   // no low or high half matches: no qword can
        const unsigned m0 = unsigned(_mm_movemask_epi8(e0)), m1 = unsigned(_mm_movemask_epi8(e1));
        count += (m0 & 0x00FF) == 0x00FF;
        count += (m0 & 0xFF00) == 0xFF00;
        count += (m1 & 0x00FF) == 0x00FF;
        count += (m1 & 0xFF00) == 0xFF00;
    }
    for (; o + 8 <= n; o += 8) {
        uint64_t v;
        memcpy(&v, p + o, 8);
        count += v == want;
    }
    return count;
}

}  // namespace rui
