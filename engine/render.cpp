#include "render.h"
#include "utils.h"
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include "shader_interface.h"
#include "assetmanager.h"
using namespace std;

FrameStat frameStat;

namespace ShaderInternal{
    vector<Vertex> vertices;
    vector<Triangle> triangles;
    CameraInfo camera;
    uint *buffer;

    uint pixelW, pixelH;

    // (x, y, 4096.0f/z)
    vector<Vertex> projectedVertices;

    struct FragTileBox{
        uint8_t xlt, ylt, xrb, yrb; // xlt == 0xff 表示该三角形被剔除
    };

    vector<Triangle2D> fragments;
    vector<FragTileBox> fragmentTileBoxes;
    vector<float> maxZInv;

    // 调试用：第一阶段（alpha test）实际采样到的 UV / alpha / 贴图颜色。
    std::vector<uint> debugStage1UV;
    std::vector<uint> debugStage1Alpha;
    std::vector<uint> debugStage1Tex;
}

static bool g_debugUVCapture = false;
static bool g_logStatistics = showStatistics;

using namespace ShaderInternal;

ShadingBuffer shadingBuffer;

Vertex vertexIntersect(const Vertex &a, const Vertex &b, const Plane &p){
    Vec3 intersection = p.intersect(link(a.pos, b.pos));
    float c = (intersection - a.pos).len() / (b.pos - a.pos).len();
    Vec3 interpolatedUV = a.uv * (1.0f-c) + b.uv * c;
    return {intersection, interpolatedUV};
}

class Renderer{
private:


public:
    void vertexProject(){
        const int vCount = int(vertices.size());
        if(int(projectedVertices.size()) < vCount)
            projectedVertices.resize(vCount);
        const Vec3 screenCenter = camera.pos + camera.focalLength * camera.frame.axisZ;
        const Vec3 camPos = camera.pos;
        const Vec3 axisX = camera.frame.axisX;
        const Vec3 axisY = camera.frame.axisY;
        const Vec3 axisZ = camera.frame.axisZ;
        const float focal = camera.focalLength;
        const float screenW = camera.screenSize.x;
        const float screenH = camera.screenSize.y;
        const float pw = float(pixelW);
        const float ph = float(pixelH);
        const float halfW = float(pixelW / 2);
        const float halfH = float(pixelH / 2);

        taskDispatcher.disp.parallelFor(vCount, [&](int begin, int end){
            for(int i = begin; i < end; ++i){
                const Vertex &v = vertices[i];
                const Vec3 ray = v.pos - camPos;
                const float rayZ = ray.dot(axisZ);
                const Vec3 projection = camPos + ray / rayZ * focal;

                const float zInv = 1024.0f / rayZ;

                const float x2d = (projection - screenCenter).dot(axisX) / screenW * pw + halfW;
                const float y2d = (projection - screenCenter).dot(axisY) / screenH * ph + halfH;

                projectedVertices[i] = {{x2d, y2d, zInv}, v.uv * zInv};
            }
        });
    }
    void frontClip(){
        // 可能在 triangles 末尾填充切分出的新三角形
        vector<pair<uint, Vertex>> front, back;

        Vec3 screenCenter = camera.pos + camera.focalLength * camera.frame.axisZ;
        Plane cameraPlane = {screenCenter, camera.frame.axisZ};
        vector<Triangle> tmpTriangles;

        for(auto [id, triangle]: enumerate(triangles)){

            front.clear();
            back.clear();

            for(uint i=0;i<3;i++){
                uint vid = triangle.vid[i];

                float dist = (vertices[vid].pos - screenCenter).dot(camera.frame.axisZ);
                if(dist >= 0)front.push_back({vid, vertices[vid]});
                else back.push_back({vid, vertices[vid]});
            }

            if(front.size() == 3u) continue;
            if(back.size() == 3u){
                triangle.vid[0] = -1;
                continue;
            }
            if(front.size() == 2u && back.size() == 1u){
                Vertex int0 = vertexIntersect(front[0].second, back[0].second, cameraPlane);
                Vertex int1 = vertexIntersect(front[1].second, back[0].second, cameraPlane);

                uint id0 = vertices.size();
                vertices.push_back(int0);
                uint id1 = vertices.size();
                vertices.push_back(int1);

                Vec3 oldNorm = (vertices[triangle.vid[2]].pos - vertices[triangle.vid[0]].pos).cross(vertices[triangle.vid[1]].pos - vertices[triangle.vid[0]].pos);

                triangle.vid[0] = front[0].first;
                triangle.vid[1] = id0;
                triangle.vid[2] = front[1].first;

                Vec3 newNorm2 = (front[1].second.pos - int0.pos).cross(int1.pos - int0.pos);
                Vec3 newNorm1 = (front[1].second.pos - front[0].second.pos).cross(int0.pos - front[0].second.pos);

                Triangle tmp;
                tmp.vid[0] = id0;
                tmp.vid[1] = id1;
                tmp.vid[2] = front[1].first;

                if(newNorm2.dot(oldNorm) < 0) swap(tmp.vid[1], tmp.vid[2]);
                if(newNorm1.dot(oldNorm) < 0) swap(triangle.vid[1], triangle.vid[2]);

                tmp.materialID = triangle.materialID;
                tmp.shaderConfig = triangle.shaderConfig;
                tmpTriangles.push_back(tmp);
                // if(int0.pos.y > 280)qDebug()<<back[0].second.pos.y;
                continue;
            }
            if(front.size() == 1u && back.size() == 2u){
                Vertex int0 = vertexIntersect(front[0].second, back[0].second, cameraPlane);
                Vertex int1 = vertexIntersect(front[0].second, back[1].second, cameraPlane);

                uint id0 = vertices.size();
                vertices.push_back(int0);
                uint id1 = vertices.size();
                vertices.push_back(int1);

                Vec3 oldNorm = (vertices[triangle.vid[2]].pos - vertices[triangle.vid[0]].pos).cross(vertices[triangle.vid[1]].pos - vertices[triangle.vid[0]].pos);
                Vec3 newNorm = (int1.pos - front[0].second.pos).cross(int0.pos - front[0].second.pos);

                triangle.vid[0] = front[0].first;
                triangle.vid[1] = id0;
                triangle.vid[2] = id1;

                if(newNorm.dot(oldNorm) < 0) swap(triangle.vid[0], triangle.vid[1]);

                continue;
            }
            throw runtime_error("how did we get here?");
        }

        triangles.erase(
            remove_if(triangles.begin(), triangles.end(), [](const Triangle &t){return t.vid[0]==-1;}),
            triangles.end()
            );
        for(const Triangle &t: tmpTriangles) triangles.push_back(t);
    }
    void getFragments(){
        const int triCount = int(triangles.size());
        if(int(fragments.size()) < triCount)
            fragments.resize(triCount);
        if(int(fragmentTileBoxes.size()) < triCount)
            fragmentTileBoxes.resize(triCount);
        if(int(maxZInv.size()) < triCount)
            maxZInv.resize(triCount);

        const Vec3 camPos = camera.pos;
        const int pw = int(pixelW);
        const int ph = int(pixelH);

        taskDispatcher.disp.parallelFor(triCount, [&](int begin, int end){
            for(int id = begin; id < end; ++id){
                Triangle &triangle = triangles[id];
                fragmentTileBoxes[id].xlt = 0xff;

                triangle.hardNormal = (vertices[triangle.vid[2]].pos - vertices[triangle.vid[0]].pos).cross(vertices[triangle.vid[1]].pos - vertices[triangle.vid[0]].pos);
                triangle.hardNormal.normalize();

                if(!(triangle.shaderConfig & ShaderConfig::DisableBackCulling)){
                    if(triangle.hardNormal.dot(vertices[triangle.vid[0]].pos - camPos) < 0) continue;
                }

                const Vertex &v0 = projectedVertices[triangle.vid[0]];
                const Vertex &v1 = projectedVertices[triangle.vid[1]];
                const Vertex &v2 = projectedVertices[triangle.vid[2]];

                const float minX = min({v0.pos.x, v1.pos.x, v2.pos.x});
                const float maxX = max({v0.pos.x, v1.pos.x, v2.pos.x});
                if(minX >= pw || maxX <= 0) continue;
                const float minY = min({v0.pos.y, v1.pos.y, v2.pos.y});
                const float maxY = max({v0.pos.y, v1.pos.y, v2.pos.y});
                if(minY >= ph || maxY <= 0) continue;

                maxZInv[id] = max({v0.pos.z, v1.pos.z, v2.pos.z});

                Triangle2D &current = fragments[id];
                current.triangleID = uint(id);

                Vec3 e0 = v1.pos - v0.pos;
                Vec3 e1 = v2.pos - v1.pos;
                Vec3 e2 = v0.pos - v2.pos;

                int direction = 0;
                // 算一下直线方程的绕向
                if(e0.cross(e1).z < 0)
                    direction = 1;

                loadEdgeEquation(current.edgeIterator.e[0], v0.pos, e0, direction);
                loadEdgeEquation(current.edgeIterator.e[1], v1.pos, e1, direction);
                loadEdgeEquation(current.edgeIterator.e[2], v2.pos, e2, direction);

                calcLinearCoefficient(current.zInv, v0.pos, e0, e2);

                current.xlt = max(0,    int(minX));
                current.xrb = min(pw-1, int(maxX));
                current.ylt = max(0,    int(minY));
                current.yrb = min(ph-1, int(maxY));

                // 算 uv
                e0.z = v1.uv.x - v0.uv.x;
                e2.z = v0.uv.x - v2.uv.x;
                calcLinearCoefficient(current.u_z, {v0.pos.x, v0.pos.y, v0.uv.x}, e0, e2);

                e0.z = v1.uv.y - v0.uv.y;
                e2.z = v0.uv.y - v2.uv.y;
                calcLinearCoefficient(current.v_z, {v0.pos.x, v0.pos.y, v0.uv.y}, e0, e2);

                // Scanline spans: sort the three projected vertices by y and
                // precompute the two y bands' left/right edge lines.
                {
                    Vec3 vs[3] = {v0.pos, v1.pos, v2.pos};
                    if(vs[0].y > vs[1].y) std::swap(vs[0], vs[1]);
                    if(vs[1].y > vs[2].y) std::swap(vs[1], vs[2]);
                    if(vs[0].y > vs[1].y) std::swap(vs[0], vs[1]);
                    const Vec3 &top = vs[0], &mid = vs[1], &bot = vs[2];
                    current.spanReady = true;
                    current.splitY = mid.y;
                    const float flatTop = std::abs(top.y - mid.y) < 1e-4f;
                    const float flatBot = std::abs(mid.y - bot.y) < 1e-4f;
                    if(flatTop && flatBot){
                        current.spanReady = false;
                    }else{
                        auto edge = [](const Vec3 &a, const Vec3 &b){
                            SpanEdge e{};
                            e.valid = std::abs(b.y - a.y) > 1e-4f;
                            if(e.valid){
                                e.y0 = a.y + 0.5f;
                                e.x0 = a.x + 0.5f;
                                e.m = (b.x - a.x) / (b.y - a.y);
                            }
                            return e;
                        };
                        SpanEdge t2m = edge(top, mid);
                        SpanEdge t2b = edge(top, bot);
                        SpanEdge m2b = edge(mid, bot);
                        // 每个 y 带内，两条边的斜率就是它们的相对顺序。
                        // 上半带两条边从顶点发散：斜率小的在左。
                        // 下半带两条边向底点收敛：斜率大的在左。
                        const auto diverge = [](const SpanEdge &a, const SpanEdge &b){
                            if(!a.valid) return std::pair{&b, &a};
                            if(!b.valid) return std::pair{&a, &b};
                            return a.m <= b.m ? std::pair{&a, &b} : std::pair{&b, &a};
                        };
                        const auto converge = [](const SpanEdge &a, const SpanEdge &b){
                            if(!a.valid) return std::pair{&b, &a};
                            if(!b.valid) return std::pair{&a, &b};
                            return a.m >= b.m ? std::pair{&a, &b} : std::pair{&b, &a};
                        };
                        if(flatTop){
                            auto [l, r] = converge(m2b, t2b);
                            current.leftEdge[0] = *l;
                            current.rightEdge[0] = *r;
                            current.leftEdge[1] = *l;
                            current.rightEdge[1] = *r;
                            current.splitY = bot.y + 1.0f;
                        }else if(flatBot){
                            auto [l, r] = diverge(t2m, t2b);
                            current.leftEdge[0] = *l;
                            current.rightEdge[0] = *r;
                            current.leftEdge[1] = *l;
                            current.rightEdge[1] = *r;
                        }else{
                            auto [l0, r0] = diverge(t2m, t2b);
                            auto [l1, r1] = converge(t2b, m2b);
                            current.leftEdge[0] = *l0;
                            current.rightEdge[0] = *r0;
                            current.leftEdge[1] = *l1;
                            current.rightEdge[1] = *r1;
                        }
                        if(!current.leftEdge[0].valid || !current.rightEdge[0].valid ||
                           !current.leftEdge[1].valid || !current.rightEdge[1].valid)
                            current.spanReady = false;
                    }
                }

                fragmentTileBoxes[id] = {
                    uint8_t(current.xlt / tileSize),
                    uint8_t(current.ylt / tileSize),
                    uint8_t(current.xrb / tileSize),
                    uint8_t(current.yrb / tileSize)
                };
            }
        }, 256);
    }
    void parallelRasterization(){
        const auto tb0 = std::chrono::steady_clock::now();
        taskDispatcher.init();
        const size_t triCount = triangles.size();
        const FragTileBox *boxes = fragmentTileBoxes.data();
        const Triangle2D *frags = fragments.data();
        int tileFragSum = 0;
        for(size_t id = 0; id < triCount; ++id){
            const FragTileBox box = boxes[id];
            if(box.xlt == 0xff) continue;
            const Triangle2D &frag = frags[id];
            for(int y = box.ylt; y <= box.yrb; ++y){
                for(int x = box.xlt; x <= box.xrb; ++x){
                    taskDispatcher.submitFragment(frag, x, y);
                    ++tileFragSum;
                }
            }
        }
        frameStat.tileFragmentSum = tileFragSum;
        const auto tb1 = std::chrono::steady_clock::now();
        frameStat.binningNs = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(tb1 - tb0).count());
        taskDispatcher.finish();
    }

    void bfRasterization(){
        const size_t triCount = triangles.size();
        for(size_t id = 0; id < triCount; ++id){
            if(fragmentTileBoxes[id].xlt == 0xff) continue;
            const Triangle2D& frag = fragments[id];
            ushort shaderConfig = triangles[frag.triangleID].shaderConfig;
            if(shaderConfig & ShaderConfig::WireframeOnly)
                segmentRasterization<WireframeShader>(frag, pixelW, pixelH);
            else if (shaderConfig & ShaderConfig::MonoChrome)
                segmentRasterization<MonoChromeShader>(frag, pixelW, pixelH);
            else
                segmentRasterization<BaseShader>(frag, pixelW, pixelH);
        }
    }
    void determineColor(){
        Vec3 view = camera.pos + camera.focalLength*camera.frame.axisZ
                    - camera.screenSize.x/2 * camera.frame.axisX
                    - camera.screenSize.y/2 * camera.frame.axisY;

        Vec3 dx = 1.0f / pixelW * camera.screenSize.x * camera.frame.axisX;
        Vec3 dy = 1.0f / pixelH * camera.screenSize.y * camera.frame.axisY;

        Vec3 sunLight = {1, -1, -1};
        sunLight.normalize();

        for(uint y = 0; y < pixelH; y++)
        {
            Vec3 tmpView = view;
            for(uint x = 0; x < pixelW; x++){
                uint colorRef = 0xff000000;

                if(shadingBuffer.triangleID[y][x] < 0x80000000){
                    ushort shaderConfig = triangles[shadingBuffer.triangleID[y][x]].shaderConfig;

                    float u = shadingBuffer.u_z[y][x] / shadingBuffer.zInv[y][x];
                    float v = shadingBuffer.v_z[y][x] / shadingBuffer.zInv[y][x];

                    // 静态转发逻辑
                    if(shaderConfig & ShaderConfig::WireframeOnly)
                        colorRef = colorDetermination<WireframeShader>(u, v, shadingBuffer.triangleID[y][x], tmpView);
                    else if (shaderConfig & ShaderConfig::MonoChrome)
                        colorRef = colorDetermination<MonoChromeShader>(u, v, shadingBuffer.triangleID[y][x], tmpView);
                    else
                        colorRef = colorDetermination<BaseShader>(u, v, shadingBuffer.triangleID[y][x], tmpView);

                    if(!(shaderConfig & ShaderConfig::DisableLightModel)){
                        // 对于简单光照，这一步可以提前；
                        // 如果是平滑光照，则需要逐像素的法线插值，但也不需要在这里算
                        float lightIntensity = -sunLight.dot(triangles[shadingBuffer.triangleID[y][x]].hardNormal) * 0.5f + 0.5f;
                        // colorRef = simpleLightBlend(colorRef, lightIntensity);
                    }
                }
                tmpView += dy;

                // if(x%64==0 || y%64==0) colorRef = 0xffff0000;
                buffer[y*pixelW + x] = colorRef;
            }
            view += dx;
        }
    }
    // 独立于正常渲染路径的调试 pass：只处理 UseAlphaBitmap 三角形，
    // 用与 tileRasterization 相同的 u_z/v_z/zInv 还原 alpha test 实际采样的 UV。
    void debugRasterizeStage1UVs(){
        const size_t pixelCount = size_t(pixelW) * size_t(pixelH);
        debugStage1UV.assign(pixelCount, 0xff000000u);
        debugStage1Alpha.assign(pixelCount, 0xff000000u);
        debugStage1Tex.assign(pixelCount, 0xff000000u);

        const size_t materialCount = assetManager.getMaterials().size();
        const size_t triCount = triangles.size();
        for(size_t id = 0; id < triCount; ++id){
            if(fragmentTileBoxes[id].xlt == 0xff) continue;
            const Triangle2D &frag = fragments[id];
            const Triangle &tri = triangles[frag.triangleID];
            if(!(tri.shaderConfig & ShaderConfig::UseAlphaBitmap)) continue;
            if(tri.materialID >= materialCount) continue;

            const Material &material = assetManager.getMaterials()[tri.materialID];
            if(material.mipmap2.empty()) continue;
            const TextureMap &texture = material.mipmap2[0];
            const int w = texture.w, h = texture.h;
            if(w <= 0 || h <= 0) continue;

            for(int y = frag.ylt; y <= frag.yrb; ++y){
                EdgeIterator edgeIt = frag.edgeIterator;
                Iterator2D zInv = frag.zInv;
                Iterator2D u_z = frag.u_z;
                Iterator2D v_z = frag.v_z;
                edgeIt.batchIterate(frag.xlt, y);
                zInv.batchIterate(frag.xlt, y);
                u_z.batchIterate(frag.xlt, y);
                v_z.batchIterate(frag.xlt, y);

                for(int x = frag.xlt; x <= frag.xrb; ++x){
                    if(edgeIt.check() == EdgeIterator::INNER && zInv.val > 0.0f){
                        const float invZ = 1.0f / zInv.val;
                        const float u = u_z.val * invZ;
                        const float v = v_z.val * invZ;
                        const uint tx = uint(int(u * w)) & uint(w - 1);
                        const uint ty = uint(int(v * h)) & uint(h - 1);
                        const uint c00 = texture.pixel(tx, ty);
                        const size_t idx = size_t(y) * size_t(pixelW) + size_t(x);

                        // R = u, G = v；越界时 clamp，方便直接看出插值异常。
                        const uint ru = uint(std::clamp(u, 0.0f, 1.0f) * 255.0f);
                        const uint gv = uint(std::clamp(v, 0.0f, 1.0f) * 255.0f);
                        debugStage1UV[idx] = 0xff000000u | (ru << 16) | (gv << 8);

                        const uint alpha = texture.alphaAt(tx, ty);
                        debugStage1Alpha[idx] = 0xff000000u
                                              | (alpha << 16) | (alpha << 8) | alpha;
                        debugStage1Tex[idx] = 0xff000000u | (c00 & 0x00ffffffu);
                    }
                    edgeIt.xIterate();
                    zInv.xIterate();
                    u_z.xIterate();
                    v_z.xIterate();
                }
            }
        }
    }

    void drawFrame(const CameraInfo &_camera, uint *_buffer){
        // vertices   = _vertices;
        // triangles = _triangles;
        camera = _camera;
        buffer = _buffer;

        if(!BaseShader::lg2[255]){
            for(int i=1;i<256;i++){
                BaseShader::lg2[i] = int(ceil(log2(i+1)));
            }
            for(int i=1;i<4096;i++){
                BaseShader::lg2f[i] = log2(i/16.0f);
            }
        }

        pixelW = camera.width * tileSize;
        pixelH = camera.height * tileSize;

        if(pixelW > ShadingBuffer::W)
            throw runtime_error("width "+to_string(pixelW)+" is too wide for buffer");
        if(pixelH > ShadingBuffer::H)
            throw runtime_error("height "+to_string(pixelH)+" is too high for buffer");

        // for(uint j=0;j<pixelH;j++)
        // {
        //     for(uint i=0;i<pixelW;i++){
        //         shadingBuffer.zInv[j][i] = 0.0f;
        //         shadingBuffer.triangleID[j][i] = 0x80000000u;
        //     }
        // }
        auto ns = [](auto a, auto b) {
            return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count());
        };
        auto t0 = std::chrono::steady_clock::now();
        frontClip();
        auto t1 = std::chrono::steady_clock::now();
        if(g_logStatistics) qDebug()<<"stage1: frontclip         |"<<t1-t0;
        vertexProject();
        auto t2 = std::chrono::steady_clock::now();
        if(g_logStatistics) qDebug()<<"stage2: vertexProject     |"<<t2-t1;
        getFragments();
        auto t3 = std::chrono::steady_clock::now();
        if(g_logStatistics) qDebug()<<"stage3: getFragments      |"<<t3-t2;

        decltype(t3-t2) total;
        static vector<chrono::microseconds> frametimes;

        frameStat.vcnt = vertices.size();
        frameStat.tcnt = triangles.size();
        frameStat.tileFragmentSum = 0;
        frameStat.pixelIterated = 0;
        frameStat.frontClipNs = ns(t0, t1);
        frameStat.vertexProjectNs = ns(t1, t2);
        frameStat.getFragmentsNs = ns(t2, t3);
        frameStat.binningNs = 0;
        frameStat.parallelRenderNs = 0;
        frameStat.rasterUs.store(0);
        frameStat.normalizeUs.store(0);
        frameStat.shadeUs.store(0);

        if(1){
            parallelRasterization();
            if(g_debugUVCapture)
                debugRasterizeStage1UVs();
            auto t4 = std::chrono::steady_clock::now();
            frameStat.parallelRenderNs = ns(t3, t4);
            if(g_logStatistics) qDebug()<<"stage4&5: parallel render |"<<t4-t3;
            total = t4-t0;
        }else{
            bfRasterization();
            auto t4 = std::chrono::steady_clock::now();
            if(g_logStatistics) qDebug()<<"stage4: rasterization     |"<<t4-t3;
            determineColor();
            auto t5 = std::chrono::steady_clock::now();
            frameStat.parallelRenderNs = ns(t3, t5);
            if(g_logStatistics) qDebug()<<"stage5: color             |"<<t5-t4;
            total = t5-t0;
        }
        if(g_logStatistics) qDebug()<<"---------------------------------";
        if(g_logStatistics) qDebug()<<"total                     |"<<total;

        frametimes.push_back(chrono::duration_cast<chrono::microseconds>(total));
        if(frametimes.size() > 100u)
            frametimes.erase(frametimes.begin());

        chrono::microseconds avg = std::accumulate(frametimes.begin(), frametimes.end(), chrono::microseconds(0)) / frametimes.size();
        int64_t var = 0;

        frameStat.fps = avg.count() > 0 ? 1e6f / float(avg.count()) : 0.0f;
        for(auto x:frametimes){
            int64_t v = x.count();
            var += v*v;
        }
        var /= frametimes.size();
        var -= avg.count()*avg.count();
        var = sqrt(std::max<int64_t>(0, var));

        if(g_logStatistics) {
            qDebug()<<"total(200 frames avg)     |"<<avg;
            qDebug()<<"sqrt variance             |"<<var;

            // 土法 profiling
            qDebug()<<"---------------------------------";
            qDebug()<<"statistics:";
            qDebug()<<"vertex                    |"<<frameStat.vcnt;
            qDebug()<<"triangle                  |"<<frameStat.tcnt;
            qDebug()<<"tiled triangle part       |"<<frameStat.tileFragmentSum;
            qDebug()<<"iterated pixel            |"<<frameStat.pixelIterated;
            const uint64_t rasterUs = frameStat.rasterUs.load();
            const uint64_t normalizeUs = frameStat.normalizeUs.load();
            const uint64_t shadeUs = frameStat.shadeUs.load();
            const uint64_t tileCpuUs = rasterUs + normalizeUs + shadeUs;
            qDebug()<<"tile CPU raster  sum/avg  |"<<rasterUs<<"/"<<double(rasterUs)/threadCount;
            qDebug()<<"tile CPU norm    sum/avg  |"<<normalizeUs<<"/"<<double(normalizeUs)/threadCount;
            qDebug()<<"tile CPU shade   sum/avg  |"<<shadeUs<<"/"<<double(shadeUs)/threadCount;
            qDebug()<<"tile CPU total   sum/avg  |"<<tileCpuUs<<"/"<<double(tileCpuUs)/threadCount;
        }
    }
    friend void clearRenderBuffer();
    friend void submitMesh(const Mesh &mesh);
}renderer;

void setRenderStatsLogging(bool enabled){
    g_logStatistics = enabled;
}

void drawFrame(const CameraInfo &camera, uint *buffer){
    renderer.drawFrame(camera, buffer);
}

void setDebugUVCapture(bool enabled){
    g_debugUVCapture = enabled;
}

void dumpDebugUV(const QString &prefix){
    const size_t pixelCount = size_t(pixelW) * size_t(pixelH);
    if(pixelW == 0 || pixelH == 0 || debugStage1UV.size() != pixelCount){
        qWarning() << "debug UV buffers are empty; no frame captured yet";
        return;
    }

    const QFileInfo info(prefix);
    if(!info.absolutePath().isEmpty())
        QDir().mkpath(info.absolutePath());

    auto save = [&](const QString &suffix, const std::vector<uint> &data){
        QImage img(reinterpret_cast<const uchar*>(data.data()),
                   int(pixelW), int(pixelH), QImage::Format_ARGB32);
        const QString path = prefix + suffix;
        if(img.save(path))
            qDebug() << "saved stage1 debug image:" << path;
        else
            qWarning() << "failed to save stage1 debug image:" << path;
    };

    save(QStringLiteral("_stage1_uv.png"), debugStage1UV);
    save(QStringLiteral("_stage1_alpha.png"), debugStage1Alpha);
    save(QStringLiteral("_stage1_tex.png"), debugStage1Tex);
}

void clearRenderBuffer(){
    vertices.clear();
    triangles.clear();

}

void submitMesh(const Mesh &mesh){
    uint n = vertices.size();
    for(const Vertex &v:mesh.vertices){
        vertices.push_back(v);
    }
    for(const Triangle &t:mesh.triangles){
        triangles.push_back(t);
        Triangle &curr = triangles.back();

        curr.materialID = mesh.materialID;
        curr.shaderConfig = mesh.shaderConfig;
        curr.vid[0] += n;
        curr.vid[1] += n;
        curr.vid[2] += n;
    }
}
