#pragma once

#include <algorithm>

namespace Simd {

// 四路类型支持逐元素算术、比较、掩码按位与及只读下标。掩码的位表示只在后端使用。
using Float4 = float __attribute__((vector_size(16)));
using Int4 = int __attribute__((vector_size(16)));
using UInt4 = unsigned __attribute__((vector_size(16)));
using Mask4 = Int4;

inline Float4 splat(float v){ return {v, v, v, v}; }
inline UInt4 splat(unsigned v){ return {v, v, v, v}; }
inline Float4 linear(float start, float step){
    return start + Float4{0, 1, 2, 3} * step;
}

// 不要求指针按 16 字节对齐。
inline Float4 load(const float *src){
    Float4 value;
    __builtin_memcpy(&value, src, sizeof(value));
    return value;
}
inline void store(float *dst, Float4 value){
    __builtin_memcpy(dst, &value, sizeof(value));
}
inline void store(unsigned *dst, UInt4 value){
    __builtin_memcpy(dst, &value, sizeof(value));
}

inline bool any(Mask4 mask){ return __builtin_reduce_or(mask) != 0; }
inline bool all(Mask4 mask){ return __builtin_reduce_and(mask) != 0; }
inline Float4 select(Mask4 mask, Float4 yes, Float4 no){
    return mask ? yes : no;
}
inline void incrementIf(Int4 &count, Mask4 mask){
    count -= mask; // Clang 的向量比较结果为 -1 或 0。
}
inline int sum(Int4 v){ return v[0] + v[1] + v[2] + v[3]; }
inline float reduceMin(float initial, Float4 v){
    return std::min({initial, v[0], v[1], v[2], v[3]});
}

} // namespace Simd
