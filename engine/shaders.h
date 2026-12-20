#ifndef SHADERS_H
#define SHADERS_H

#include <bit>
#include "structures.h"
#include "assetmanager.h"
#include <QDebug>

namespace ShaderInternal{
    extern std::vector<Vertex> vertices;
    extern std::vector<Triangle> triangles;
    extern CameraInfo camera;
    extern uint *buffer;
    extern uint pixelW, pixelH;
    extern std::vector<Vertex> projectedVertices;
    extern std::vector<Triangle2D> fragments;
    extern std::vector<float> maxZInv;
}

struct IntColorRef{
    int r, g, b;
    IntColorRef(uint color){
        r = (color&(0xff0000))>>10;
        g = (color&(0x00ff00))>>2;
        b = (color&(0x0000ff))<<6;
    }
    // k 从 0 到 32768
    void blend(const IntColorRef &other, int k){
        r = r + ((k*(other.r-r)) >> 14);
        g = g + ((k*(other.g-g)) >> 14);
        b = b + ((k*(other.b-b)) >> 14);
    }
    uint toUintColor(){
        return 0xff000000 | (0xff0000 & (r<<10)) | (0x00ff00 & (g<<2)) | (0x0000ff & (b>>6));
    }
};

// 这是人写得出来的东西？
uint inline uintBlend(uint c1, uint c2, int alpha){
    uint32_t rb1 = c1 & 0xFF00FF;
    uint32_t g1  = c1 & 0x00FF00;

    uint32_t rb2 = c2 & 0xFF00FF;
    uint32_t g2  = c2 & 0x00FF00;

    // (c1 + (c2 - c1) * alpha) >> 8
    uint32_t rb = rb1 + (((rb2 - rb1) * alpha) >> 8);
    uint32_t g  = g1 + (((g2 - g1) * alpha) >> 8);

    return (rb & 0xFF00FF) | (g & 0x00FF00);
}
uint inline BilinearSample(float u, float v, int l, const Material &mtl){
    const TextureMap *texture = &mtl.mipmap2.at(l);

    int w = texture->w;
    int h = texture->h;

    float ru = u*w;
    float rv = v*h;

    uint x0 = int(ru)&(w-1);
    uint y0 = int(rv)&(h-1);

    uint c00 = texture->pixel(x0, y0) & 0xffffff;
    return c00;
}
inline float fastLog2(float x){
    const uint32_t bits = std::bit_cast<uint32_t>(x);
    return float(int32_t(bits) - 0x3f800000) * (1.0f / 8388608.0f);
}

// 与相机同轴的手电筒。沿可见像素的相机射线求距离和入射角，
// 深度测试已经选出了光线遇到的第一个表面，无需再做一次阴影投影。
struct FlashlightShader {
    static uint shade(uint rgb, const Vec3 &normal, int x, int y, float invZ)
    {
        const auto &cam = ShaderInternal::camera;
        if (cam.flashlightRange <= 0.0f)
            return 0xff000000u;

        // 投影时存入的 invZ 为 1024 / 相机空间深度。
        const float sx = (float(x) / ShaderInternal::pixelW - 0.5f)
                       * cam.screenSize.x / cam.focalLength;
        const float sy = (float(y) / ShaderInternal::pixelH - 0.5f)
                       * cam.screenSize.y / cam.focalLength;
        const float r2 = sx*sx + sy*sy;
        const float depth = 1024.0f / (invZ * cam.flashlightRange);
        const float attenuation = 1.0f / (1.0f + depth*depth * (1.0f + r2));
        const Vec3 ray = cam.frame.axisZ + cam.frame.axisX * sx + cam.frame.axisY * sy;
        // 双面贴片的法线可能背向相机。
        const float diffuse = std::abs(normal.dot(ray)) / std::sqrt(1.0f + r2);

        // 中心亮斑、柔和的主光圈和少量散射光。直接在显示色上近似伽马校正。
        const float t = std::clamp((0.21f - r2) / 0.16f, 0.0f, 1.0f);
        const float cone = 0.74f*t*t*(3.0f - 2.0f*t) + 0.38f/(1.0f + 32.0f*r2);
        const float light = 0.016f + std::sqrt(attenuation * (0.016f + diffuse)) * cone;
        auto channel = [light](uint c, float tint) {
            return uint(std::min(255.0f, float(c & 255u) * light * tint + 0.5f));
        };
        return 0xff000000u | (channel(rgb >> 16, 1.05f) << 16)
             | (channel(rgb >> 8, 1.0f) << 8) | channel(rgb, 0.91f);
    }
};

class BaseShader{
public:
    static inline int lg2[256];
    static inline float lg2f[65536];
    // 在光栅化阶段，判断当前像素是否需要显示
    bool static alphaTest(uint triangleID, const EdgeIterator &edgeIt, const Iterator2D &zInv, const Iterator2D &u_z, const Iterator2D &v_z){
        return edgeIt.check() == EdgeIterator::INNER;
    }
    // 在着色阶段，算出当前像素的颜色。d2 为 UV 导数平方 max(du^2+dv^2)，避免每像素 sqrt 和查表。
    uint static colorSample(float u, float v, uint triangleID, const Vec3 &view, float d2=0.0f){
        uint materialID = ShaderInternal::triangles[triangleID].materialID;
        const Material &material = assetManager.getMaterials()[materialID];
        int w = material.mipmap2[0].w;

        const float pxSpan2 = std::clamp(d2 * float(w * w), 1.0f, 65025.0f);
        const float lgSpan = 0.5f * fastLog2(pxSpan2);
        const int level = int(lgSpan) + 1;

        const TextureMap &texture = material.mipmap2[level - 1];

        w = texture.w;

        uint x0 = uint(int(u * w)) & uint(w - 1);
        uint y0 = uint(int(v * w)) & uint(w - 1);

        uint c00 = texture.pixel(x0, y0) & 0xffffffu;

        if(level > 1){
            const float frac = float(level) - lgSpan;
            if(frac > 0.2f){
                uint c100 = BilinearSample(u, v, level - 2, material);
                int k = int(256.0f * frac);
                c00 = uintBlend(c00, c100, k);
            }
        }

        return 0xff000000u | c00;

    }
};

// 透明裁剪：草/树卡片、贴纸、告示牌等。只做 alpha test，不做 blending。
class AlphaTestShader: public BaseShader{
public:
    bool static alphaTest(uint triangleID, const EdgeIterator &edgeIt, const Iterator2D &zInv, const Iterator2D &u_z, const Iterator2D &v_z){
        if(edgeIt.check() != EdgeIterator::INNER) return false;
        if(zInv.val <= 0.0f) return false;

        // 光栅化阶段存的是 u/z、v/z；还原透视正确的 UV。
        // 只做一次除法，两个乘法。
        float invZ = 1.0f / zInv.val;
        float u = u_z.val * invZ;
        float v = v_z.val * invZ;

        uint materialID = ShaderInternal::triangles[triangleID].materialID;
        const Material &material = assetManager.getMaterials()[materialID];
        // alpha test 先用 base mip，避免和 colorSample 的 mip 选择不一致
        const TextureMap &texture = material.mipmap2[0];
        int w = texture.w;
        int h = texture.h;
        uint x0 = int(u * w) & (w - 1);
        uint y0 = int(v * h) & (h - 1);
        return texture.alphaAt(x0, y0) >= 128u;
    }
};

// 交互高亮：保留贴图/alpha test，在此基础上叠一层醒目的颜色。
class HighlightShader : public BaseShader{
public:
    bool static alphaTest(uint triangleID, const EdgeIterator &edgeIt, const Iterator2D &zInv,
                          const Iterator2D &u_z, const Iterator2D &v_z){
        const ushort cfg = ShaderInternal::triangles[triangleID].shaderConfig;
        if(cfg & ShaderConfig::UseAlphaBitmap)
            return AlphaTestShader::alphaTest(triangleID, edgeIt, zInv, u_z, v_z);
        return BaseShader::alphaTest(triangleID, edgeIt, zInv, u_z, v_z);
    }
    uint static colorSample(float u, float v, uint triangleID, const Vec3 &view, float d=0.0f){
        uint c = BaseShader::colorSample(u, v, triangleID, view, d) & 0xffffff;
        return 0xff000000 | uintBlend(c, 0x40c8ff, 112);
    }
};

class WireframeShader: public BaseShader{
public:
    bool static alphaTest(uint triangleID, const EdgeIterator &edgeIt, const Iterator2D &zInv, const Iterator2D &u_z, const Iterator2D &v_z){
        int ttfa = 0;
        for(int i=0;i<3;i++){
            float threshold = std::max(std::abs(edgeIt.e[i].dv_dx), std::abs(edgeIt.e[i].dv_dy))/2;
            if(-threshold <= edgeIt.e[i].val && edgeIt.e[i].val <= threshold) ttfa += 1;
            else if(edgeIt.e[i].val >= 0) ttfa += 2;
            else return false;
        }
        if(ttfa == 4 || ttfa == 5) return true;
        else return false;
    }
    uint static colorSample(float u, float v, uint triangleID, const Vec3 &view, float d=0.0f){
        unsigned int h = triangleID;

        // 简单的位混合哈希，让相邻 ID 的颜色产生剧烈跳变
        h ^= h >> 16;
        h *= 0x85ebca6b;
        h ^= h >> 13;
        h *= 0xc2b2ae35;
        h ^= h >> 16;

        // 将哈希值映射到 RGB 通道
        uint r = ((h & 0xFF0000) >> 16);
        uint g = ((h & 0x00FF00) >> 8);
        uint b = (h & 0x0000FF);

        return 0xff000000 | (r<<16) | (g<<8) | b;
    }
};

#endif // SHADERS_H
