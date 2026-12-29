#pragma once

// 后端只负责四路运算，调用方决定没有 SIMD 时使用哪条标量路径。
// clang-cl 同时定义 __clang__ 和 _MSC_VER，优先使用 Clang 后端。
#if defined(__clang__)
#if (defined(__SSE2__) || defined(__ARM_NEON) || defined(__wasm_simd128__)) && \
    __has_builtin(__builtin_reduce_and) && __has_builtin(__builtin_reduce_or)
#include "simd_clang.h"
#define PIG4_HAS_SIMD4 1
#define PIG4_SIMD_INLINE [[clang::always_inline]] inline
#endif
#elif defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC)
#include "simd_msvc.h"
#define PIG4_HAS_SIMD4 1
#define PIG4_SIMD_INLINE __forceinline
#endif
