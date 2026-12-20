#ifndef STRUCTURES
#define STRUCTURES

#include "mathbase.h"
#include <initializer_list>
#include <utility>
#include <vector>
#include <QImage>
#include "transform.h"

const int tileSize = 64;

struct ShaderConfig{
    static constexpr ushort
        WireframeOnly      = 0x0001,
        UseAlphaBitmap     = 0x0002,
        MonoChrome         = 0x0004,
        DisableLightModel  = 0x0008,
        DisableBackCulling = 0x0010,
        DisableMipmap      = 0x0020,
        UseTrilinearSample = 0x0040,
        Highlight          = 0x0080,
        FlashlightSurface  = 0x0100;
};

struct Vertex{
    Vec3 pos, uv;
};

// 3D 的三角形
struct Triangle{
    uint vid[3];
    Vec3 hardNormal;
    ushort materialID;
    ushort shaderConfig = 0;
};

// 这里 triangle 的 vid 是在此 mesh 内部的 vertexs 中的下标
struct Mesh{
    std::vector<Triangle> triangles;
    std::vector<Vertex> vertices;
    ushort materialID;
    ushort shaderConfig = 0;
    uint meshID;

    void applyTransform(const Transform &t){
        for(Vertex &v:vertices){
            v.pos = v.pos*t.rotation;
            v.pos += t.translation;
        }
    }
    void scale(float s){
        for(Vertex &v:vertices){
            v.pos *= s;
        }
    }
};

struct BBox3D{
    float x1, x2, y1, y2, z1, z2;
    BBox3D(){x1=1e9,x2=-1e9,y1=1e9,y2=-1e9,z1=1e9,z2=-1e9;}
    BBox3D(const std::vector<Vec3> &l){
        x1=1e9,x2=-1e9,y1=1e9,y2=-1e9,z1=1e9,z2=-1e9;
        for(const Vec3 &v:l){
            x1=std::min(x1,v.x),x2=std::max(x2,v.x);
            y1=std::min(y1,v.y),y2=std::max(y2,v.y);
            z1=std::min(z1,v.z),z2=std::max(z2,v.z);
        }
    }
    BBox3D(const std::initializer_list<Vec3> &l){
        x1=1e9,x2=-1e9,y1=1e9,y2=-1e9,z1=1e9,z2=-1e9;
        for(const Vec3 &v:l){
            x1=std::min(x1,v.x),x2=std::max(x2,v.x),
            y1=std::min(y1,v.y),y2=std::max(y2,v.y),
            z1=std::min(z1,v.z),z2=std::max(z2,v.z);
        }
    }
    BBox3D merge(const BBox3D &other)const{
        BBox3D ret;
        ret.x1=std::min(x1,other.x1),ret.x2=std::max(x2,other.x2);
        ret.y1=std::min(y1,other.y1),ret.y2=std::max(y2,other.y2);
        ret.z1=std::min(z1,other.z1),ret.z2=std::max(z2,other.z2);
        return ret;
    }
    bool disjointCheck(const BBox3D &other)const{
        return x1>other.x2||x2<other.x1||y1>other.y2||y2<other.y1||z1>other.z2||z2<other.z1;
    }
    std::pair<float, float> project(const Vec3 axis)const{
        float minv = 1e18;
        float maxv = -1e18;
        for(float x:{x1, x2}){
            for(float y:{y1, y2}){
                for(float z:{z1, z2}){
                    float curr = Vec3({x, y, z}).dot(axis);
                    minv = std::min(minv, curr);
                    maxv = std::max(maxv, curr);
                }
            }
        }
        return {minv, maxv};
    }
    float intersectDis(const Ray &ray)const;
};

struct Iterator2D{
    float val;
    float dv_dx;
    float dv_dy;
    void batchIterate(int x, int y){
        val = val + dv_dx*x + dv_dy*y;
    }
    void xIterate(){
        val += dv_dx;
    }
    void xInversedIterate(){
        val -= dv_dx;
    }
    void yIterate(){
        val += dv_dy;
    }
};
struct EdgeIterator{

    static constexpr int OUTER = 0, INNER = 1;

    Iterator2D e[3];

    void batchIterate(int x, int y){
        e[0].batchIterate(x, y);
        e[1].batchIterate(x, y);
        e[2].batchIterate(x, y);
    }
    void xIterate(){
        e[0].xIterate();
        e[1].xIterate();
        e[2].xIterate();
    }
    void xInversedIterate(){
        e[0].xInversedIterate();
        e[1].xInversedIterate();
        e[2].xInversedIterate();
    }
    void yIterate(){
        e[0].yIterate();
        e[1].yIterate();
        e[2].yIterate();
    }
    int check()const{
        if(e[0].val < 0 || e[1].val < 0 || e[2].val < 0) return OUTER;
        return INNER;
    }
};

// 2D 的三角形，包含光栅化阶段需要的信息
// Precomputed boundary of one triangle edge: x(y + 0.5) = x0 + m*(y + 0.5 - y0).
struct SpanEdge{
    float x0, y0, m;
    bool valid;
};

// Attribute iterator anchored at the (clipped) left edge of the current row.
// Advancing a row is one precomputed addition, never a multiply.
struct SpanCursor{
    Iterator2D it;
    void anchor(const Iterator2D &base, int x, int y){
        it = base;
        it.batchIterate(x, y);
    }
    void advanceRow(int dx){
        it.val += it.dv_dy + float(dx) * it.dv_dx;
    }
};

struct Triangle2D{
    uint triangleID;
    int xlt, ylt, xrb, yrb;
    EdgeIterator edgeIterator;
    Iterator2D zInv, u_z, v_z;

    bool spanReady = false;
    float splitY = 0.0f;
    SpanEdge leftEdge[2], rightEdge[2];
};

struct CameraInfo{
    Vec3 pos;
    uint width, height;
    Vec3 screenSize;
    float focalLength;
    LocalFrame frame;
    // 同轴手电筒的半亮距离，世界单位。0 表示关灯。
    float flashlightRange = 0.0f;
};

// 视锥的 5 个平面（near + 四个侧面，没有 far），内部为 (p - point)·normal >= 0。
// 侧面由 vertexProject 的投影公式反推，halfW/halfH 沿用它的整数除法，
// 保证剔除边界和 frontClip/getFragments 完全一致。
struct Frustum{
    Plane planes[5];

    static Frustum fromCamera(const CameraInfo &camera){
        const float focal = camera.focalLength;
        const uint pixelW = camera.width * tileSize;
        const uint pixelH = camera.height * tileSize;
        const float halfW = float(pixelW / 2);
        const float halfH = float(pixelH / 2);
        const float kx = focal * float(pixelW) / camera.screenSize.x;
        const float ky = focal * float(pixelH) / camera.screenSize.y;
        const Vec3 &axisX = camera.frame.axisX;
        const Vec3 &axisY = camera.frame.axisY;
        const Vec3 &axisZ = camera.frame.axisZ;

        Frustum f;
        f.planes[0] = {camera.pos + axisZ * focal, axisZ};
        f.planes[1] = {camera.pos, axisX * kx + axisZ * halfW};
        f.planes[2] = {camera.pos, axisX * -kx + axisZ * (float(pixelW) - halfW)};
        f.planes[3] = {camera.pos, axisY * ky + axisZ * halfH};
        f.planes[4] = {camera.pos, axisY * -ky + axisZ * (float(pixelH) - halfH)};
        return f;
    }

    // p-vertex 测试：任一平面把整个 box 挡在外面就剔除。
    bool culls(const BBox3D &box) const{
        for(const Plane &pl : planes){
            const Vec3 p = {
                pl.normal.x > 0.0f ? box.x2 : box.x1,
                pl.normal.y > 0.0f ? box.y2 : box.y1,
                pl.normal.z > 0.0f ? box.z2 : box.z1,
            };
            if((p - pl.point).dot(pl.normal) < 0.0f) return true;
        }
        return false;
    }
};

struct FrameStat{
    int vcnt;
    int tcnt;
    int tileFragmentSum;
    std::atomic<uint> pixelIterated;
    uint64_t frontClipNs = 0;
    uint64_t vertexProjectNs = 0;
    uint64_t getFragmentsNs = 0;
    uint64_t binningNs = 0;
    uint64_t parallelRenderNs = 0;
    // Per-tile CPU time inside the parallel renderer (microseconds).
    std::atomic<uint64_t> rasterUs{0};
    std::atomic<uint64_t> normalizeUs{0};
    std::atomic<uint64_t> shadeUs{0};
    float fps;
};

extern FrameStat frameStat;

inline void loadEdgeEquation(Iterator2D &edgeIter, const Vec3 &point, const Vec3 &edge, bool direction){
    edgeIter.dv_dx = -edge.y;
    edgeIter.dv_dy = edge.x;
    if(direction){
        edgeIter.dv_dx *= -1;
        edgeIter.dv_dy *= -1;
    }
    edgeIter.val = -point.x*edgeIter.dv_dx - point.y*edgeIter.dv_dy;
}

inline void calcLinearCoefficient(Iterator2D &iter, const Vec3 &v0, const Vec3 &e1, const Vec3 &e2){
    Vec3 res = SolveLinearEq2(e1, e2);
    iter.dv_dx = res.x;
    iter.dv_dy = res.y;
    iter.val = v0.z - iter.dv_dx*v0.x - iter.dv_dy*v0.y;
}


#endif
