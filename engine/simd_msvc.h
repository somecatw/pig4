#pragma once

#include <emmintrin.h>

namespace Simd {

// x64 基线 SSE2。比较结果每路为全 1 或全 0，保留在浮点寄存器中做掩码运算。
struct Mask4 {
    __m128 bits;
    __forceinline int operator[](int i) const { return bits.m128_i32[i]; }
};

struct Float4 {
    __m128 value;
    __forceinline float operator[](int i) const { return value.m128_f32[i]; }
    __forceinline void operator+=(float step) {
        value = _mm_add_ps(value, _mm_set1_ps(step));
    }
};

using Int4 = __m128i;
using UInt4 = __m128i;

__forceinline Float4 splat(float v) { return {_mm_set1_ps(v)}; }
__forceinline UInt4 splat(unsigned v) { return _mm_set1_epi32(static_cast<int>(v)); }
__forceinline Float4 linear(float start, float step) {
    const __m128 offsets = _mm_mul_ps(_mm_setr_ps(0.f, 1.f, 2.f, 3.f), _mm_set1_ps(step));
    return {_mm_add_ps(_mm_set1_ps(start), offsets)};
}

// 扫描线起点可以落在 tile 内任意像素。
__forceinline Float4 load(const float *src) { return {_mm_loadu_ps(src)}; }
__forceinline void store(float *dst, Float4 v) { _mm_storeu_ps(dst, v.value); }
__forceinline void store(unsigned *dst, UInt4 v) {
    _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), v);
}

__forceinline Mask4 operator>(Float4 a, Float4 b) { return {_mm_cmpgt_ps(a.value, b.value)}; }
__forceinline Mask4 operator<(Float4 a, Float4 b) { return {_mm_cmplt_ps(a.value, b.value)}; }
__forceinline Mask4 operator>=(Float4 a, float b) { return {_mm_cmpge_ps(a.value, _mm_set1_ps(b))}; }
__forceinline Mask4 operator==(Float4 a, float b) { return {_mm_cmpeq_ps(a.value, _mm_set1_ps(b))}; }
__forceinline Mask4 operator&(Mask4 a, Mask4 b) { return {_mm_and_ps(a.bits, b.bits)}; }
__forceinline bool any(Mask4 mask) { return _mm_movemask_ps(mask.bits) != 0; }
__forceinline bool all(Mask4 mask) { return _mm_movemask_ps(mask.bits) == 15; }
__forceinline Float4 select(Mask4 mask, Float4 yes, Float4 no) {
    return {_mm_or_ps(_mm_and_ps(mask.bits, yes.value), _mm_andnot_ps(mask.bits, no.value))};
}
__forceinline void incrementIf(Int4 &count, Mask4 mask) {
    count = _mm_sub_epi32(count, _mm_castps_si128(mask.bits));
}
__forceinline int sum(Int4 v) {
    v = _mm_add_epi32(v, _mm_srli_si128(v, 8));
    return _mm_cvtsi128_si32(_mm_add_epi32(v, _mm_srli_si128(v, 4)));
}
__forceinline float reduceMin(float initial, Float4 v) {
    __m128 pairs = _mm_min_ps(v.value, _mm_movehl_ps(v.value, v.value));
    const __m128 lowest = _mm_min_ss(pairs, _mm_shuffle_ps(pairs, pairs, _MM_SHUFFLE(1,1,1,1)));
    return _mm_cvtss_f32(_mm_min_ss(lowest, _mm_set_ss(initial)));
}

} // namespace Simd
