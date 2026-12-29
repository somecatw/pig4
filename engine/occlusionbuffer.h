#pragma once

#include "structures.h"

// 每个 block 只记录整块都有遮挡时的逆深度下界。0 表示无法证明遮挡。
class OcclusionBuffer {
public:
    void clear(const CameraInfo &camera);
    static bool isOccluder(const BBox3D &bounds, const Mesh &mesh, ushort shader);
    void submit(const Mesh &mesh, ushort shader);
    bool occluded(const BBox3D &bounds) const;

private:
    static constexpr int block = 8;
    CameraInfo cam{};
    int width = 0, height = 0;
    Vec3 nearCenter;
    std::vector<float> depth;

    Vec3 project(const Vec3 &position) const;
    void fill(const Vec3 *vertices, int count, bool sharedEdge = false);
};
