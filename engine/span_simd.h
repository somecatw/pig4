#pragma once

#include "parallel_render.h"
#include "simd.h"

#if defined(PIG4_HAS_SIMD4) && !defined(PIG4_DISABLE_SPAN_SIMD)
#define PIG4_HAS_SPAN_SIMD 1

namespace SpanSIMD {
using Simd::Float4;
using Simd::Mask4;

inline Float4 start(const Iterator2D &it){
    return Simd::linear(it.val, it.dv_dx);
}

struct Coverage {
    Simd::Int4 count{};
    Float4 minimum;

    explicit Coverage(float minZ) : minimum(Simd::splat(minZ)) {}

    void merge(Tile &tile) const {
        tile.cpCount += Simd::sum(count);
        tile.zInvMin = Simd::reduceMin(tile.zInvMin, minimum);
    }
};

// x 和 end 均为 tile 内坐标，返回标量尾部起点并同步六个插值器。
PIG4_SIMD_INLINE int fill(Tile &tile, int y, int x, int end, unsigned id, EdgeIterator &edge,
                          Iterator2D &z, Iterator2D &u, Iterator2D &v, Coverage &covered){
    Float4 iz = start(z), uz = start(u), vz = start(v);
    Float4 a = start(edge.e[0]), b = start(edge.e[1]), c = start(edge.e[2]);
    const auto ids = Simd::splat(id);
    for(; x + 3 <= end; x += 4){
        const Float4 old = Simd::load(&tile.zInv[y][x]);
        const Mask4 pass = (iz > old) & (a >= 0.f) & (b >= 0.f) & (c >= 0.f);
        if(Simd::any(pass)){
            // 深度从 0 开始且只允许严格增加，只有首次覆盖计入统计。
            const Mask4 first = pass & (old == 0.f);
            Simd::incrementIf(covered.count, first);
            covered.minimum = Simd::select(first & (iz < covered.minimum), iz, covered.minimum);
            if(Simd::all(pass)){
                Simd::store(&tile.triangleID[y][x], ids);
                Simd::store(&tile.zInv[y][x], iz);
                Simd::store(&tile.u_z[y][x], uz);
                Simd::store(&tile.v_z[y][x], vz);
            }else{
                for(int i = 0; i < 4; ++i){
                    if(!pass[i]) continue;
                    tile.triangleID[y][x+i] = id;
                    tile.zInv[y][x+i] = iz[i];
                    tile.u_z[y][x+i] = uz[i];
                    tile.v_z[y][x+i] = vz[i];
                }
            }
        }
        iz += 4.f * z.dv_dx;
        uz += 4.f * u.dv_dx;
        vz += 4.f * v.dv_dx;
        a += 4.f * edge.e[0].dv_dx;
        b += 4.f * edge.e[1].dv_dx;
        c += 4.f * edge.e[2].dv_dx;
    }
    z.val = iz[0];
    u.val = uz[0];
    v.val = vz[0];
    edge.e[0].val = a[0];
    edge.e[1].val = b[0];
    edge.e[2].val = c[0];
    return x;
}
} // namespace SpanSIMD
#endif
