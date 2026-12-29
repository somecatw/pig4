#include "occlusionbuffer.h"

void OcclusionBuffer::clear(const CameraInfo &camera){
    static_assert(tileSize % block == 0);
    cam = camera;
    width = int(cam.width) * (tileSize / block);
    height = int(cam.height) * (tileSize / block);
    nearCenter = cam.pos + cam.frame.axisZ * cam.focalLength;
    depth.assign(width * height, 0.f);
}

bool OcclusionBuffer::isOccluder(const BBox3D &b, const Mesh &mesh, ushort shader){
    if(shader & (ShaderConfig::UseAlphaBitmap | ShaderConfig::WireframeOnly | ShaderConfig::Highlight))
        return false;
    if(mesh.triangles.empty() || mesh.triangles.size() > 512) return false;
    // 酒店一个标准房间约 2800 × 1120 × 2800。四面墙常共用一个网格，也要选中。
    float sides[] = {b.x2 - b.x1, b.y2 - b.y1, b.z2 - b.z1};
    std::sort(sides, sides + 3);
    return sides[2] >= 1600.f && sides[1] >= 800.f;
}

Vec3 OcclusionBuffer::project(const Vec3 &position) const{
    // 与 vertexProject 使用相同的投影，单位为 block。整数像素采样点左右各留半像素。
    const Vec3 ray = position - cam.pos;
    const float z = ray.dot(cam.frame.axisZ);
    const Vec3 offset = (cam.pos + ray / z * cam.focalLength) - nearCenter;
    return {offset.dot(cam.frame.axisX) / cam.screenSize.x * width + width * .5f + .5f / block,
            offset.dot(cam.frame.axisY) / cam.screenSize.y * height + height * .5f + .5f / block,
            1024.f / z};
}

void OcclusionBuffer::submit(const Mesh &mesh, ushort shader){
    const Plane nearPlane{nearCenter, cam.frame.axisZ};
    // 仅用于找共享边，哈希冲突最多少配一对。跨 UV 缝的不同顶点不做推断。
    struct Edge { uint from, to; Vec3 opposite; };
    Edge edges[256]{};
    for(const Triangle &tri : mesh.triangles){
        const Vec3 p[] = {mesh.vertices[tri.vid[0]].pos, mesh.vertices[tri.vid[1]].pos,
                          mesh.vertices[tri.vid[2]].pos};
        if(!(shader & ShaderConfig::DisableBackCulling)
            && (p[2] - p[0]).cross(p[1] - p[0]).dot(p[0] - cam.pos) <= 0.f) continue;

        // 站在房间内部时侧墙和地面经常跨近裁面。裁完仍是凸多边形。
        Vec3 polygon[4];
        int count = 0;
        bool clipped = false;
        bool inside = (p[2] - nearCenter).dot(cam.frame.axisZ) >= 0.f;
        for(int i = 0, j = 2; i < 3; j = i++){
            const bool next = (p[i] - nearCenter).dot(cam.frame.axisZ) >= 0.f;
            if(inside != next){
                clipped = true;
                const Vec3 v = nearPlane.intersect(inside ? link(p[j], p[i]) : link(p[i], p[j]));
                if(v.isInvalid()){ count = 0; break; }
                polygon[count++] = project(v);
            }
            if(next) polygon[count++] = project(p[i]);
            inside = next;
        }
        if(count < 3) continue;
        // 房间外壳的 AABB 很大，单面经常完全落在屏幕外。
        float left = float(width), right = 0.f, top = float(height), bottom = 0.f;
        for(int i = 0; i < count; ++i){
            left = std::min(left, polygon[i].x);
            right = std::max(right, polygon[i].x);
            top = std::min(top, polygon[i].y);
            bottom = std::max(bottom, polygon[i].y);
        }
        if(left >= right || top >= bottom) continue;
        fill(polygon, count);
        if(clipped) continue;

        // 横跨墙面对角线的 block 可能不完全属于任何一个三角形。
        // 仅对反向共享边且两个顶点分处边两侧的面，补算四条外边的内半平面交集。
        for(int i = 0; i < 3; ++i){
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            const uint a = tri.vid[i], b = tri.vid[j];
            Edge &edge = edges[(std::min(a, b) * 31 + std::max(a, b)) % 256];
            if(edge.from == b && edge.to == a && a != b){
                const Vec3 d = polygon[j] - polygon[i];
                const float first = d.cross(polygon[k] - polygon[i]).z;
                const float second = d.cross(edge.opposite - polygon[i]).z;
                if(first * second < 0.f){
                    const Vec3 quad[] = {polygon[i], edge.opposite, polygon[j], polygon[k]};
                    fill(quad, 4, true);
                }
            }
            edge = {a, b, polygon[k]};
        }
    }
}

void OcclusionBuffer::fill(const Vec3 *p, int count, bool sharedEdge){
    // 用面积较大的半边建立深度平面，避免裁剪生成的短边影响精度。
    const Vec3 diagonal = p[2] - p[0];
    Vec3 side = p[1] - p[0];
    if(count == 4 && std::abs(diagonal.cross(p[3] - p[0]).z) > std::abs(side.cross(diagonal).z))
        side = p[0] - p[3];
    const float area = side.cross(diagonal).z;
    if(std::abs(area) < 1.f) return;
    Iterator2D z;
    // 即使两个面不共面，所有顶点中最远的深度也是安全下界。
    if(sharedEdge) z = {std::min({p[0].z, p[1].z, p[2].z, p[3].z}), 0.f, 0.f};
    else calcLinearCoefficient(z, p[0], side, diagonal);
    Iterator2D edges[4];
    float top = float(height), bottom = 0.f;
    for(int i = 0; i < count; ++i){
        top = std::min(top, p[i].y);
        bottom = std::max(bottom, p[i].y);
        auto &e = edges[i];
        loadEdgeEquation(e, p[i], p[(i + 1) % count] - p[i], area < 0.f);
        // 取每条边方程在整个 block 上的最小值，部分覆盖的 block 一律不写。
        e.val += std::min(0.f, e.dv_dx) + std::min(0.f, e.dv_dy);
    }
    z.val += std::min(0.f, z.dv_dx) + std::min(0.f, z.dv_dy);
    const int endY = int(std::min(float(height), bottom));
    for(int y = int(std::max(0.f, top)); y < endY; ++y){
        float left = 0.f, right = float(width - 1);
        for(int i = 0; i < count; ++i){
            const auto &e = edges[i];
            const float v = e.val + y * e.dv_dy;
            if(e.dv_dx > 0.f) left = std::max(left, -v / e.dv_dx);
            else if(e.dv_dx < 0.f) right = std::min(right, -v / e.dv_dx);
            else if(v < 0.f){ right = -1.f; break; }
        }
        if(left > right) continue;
        const float base = z.val + y * z.dv_dy;
        float *row = depth.data() + y * width;
        for(int x = int(std::ceil(left)); x <= int(right); ++x)
            row[x] = std::max(row[x], base + x * z.dv_dx);
    }
}

bool OcclusionBuffer::occluded(const BBox3D &b) const{
    float l = float(width), r = 0, t = float(height), bottom = 0, closest = 0;
    for(float x : {b.x1, b.x2}) for(float y : {b.y1, b.y2}) for(float z : {b.z1, b.z2}){
        const Vec3 point{x, y, z};
        if((point - nearCenter).dot(cam.frame.axisZ) <= 0.f) return false;
        const Vec3 p = project(point);
        l = std::min(l, p.x); r = std::max(r, p.x);
        t = std::min(t, p.y); bottom = std::max(bottom, p.y);
        closest = std::max(closest, p.z);
    }
    // 外扩一个像素，贴墙或深度过近时保留物体。
    constexpr float pad = 1.f / block;
    const int x0 = int(std::max(0.f, l - pad)), y0 = int(std::max(0.f, t - pad));
    const int x1 = std::min(width - 1, int(r + pad)), y1 = std::min(height - 1, int(bottom + pad));
    if(x0 > x1 || y0 > y1) return false;
    for(int y = y0; y <= y1; ++y)
        for(int x = x0; x <= x1; ++x)
            if(depth[y * width + x] <= closest * 1.002f) return false;
    return true;
}
