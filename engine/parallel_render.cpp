#include <QThreadPool>
#include <QObject>
#include <QDebug>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include "parallel_render.h"
#include "shader_interface.h"
#include "utils.h"

using namespace std;

int maxRenderThreads(){
    static const unsigned int n = std::thread::hardware_concurrency();
    const int count = n > 0 ? int(n) : 4;
#ifdef Q_OS_WASM
    // Two of the prestarted pthread workers are reserved for stage and texture I/O.
    return std::min(count, 6);
#else
    return count;
#endif
}

int autoRenderThreads(){
    return std::min(maxRenderThreads(), 8);
}

int renderThreadOverride(){
    static const int count = std::max(0, qEnvironmentVariableIntValue("PIG4_THREADS"));
    return count;
}

static int requestedThreads = renderThreadOverride() ? renderThreadOverride() : autoRenderThreads();
RenderTaskDispatcher taskDispatcher(1);

void requestRenderThreads(int count){
    if (renderThreadOverride()) return;
    requestedThreads = count > 0 && count <= maxRenderThreads() ? count : autoRenderThreads();
}

void applyRenderThreads(){
    auto &pool = taskDispatcher.disp;
    if (requestedThreads == pool.activeThreads()) return;
    try {
        pool.setThreadCount(requestedThreads);
    } catch (const std::system_error &e) {
        qWarning() << "Cannot start render worker:" << e.what();
        requestedThreads = pool.activeThreads();
    }
}

using namespace ShaderInternal;

int tileLevelIterate(const Triangle2D &frag, int tileXlt, int tileYlt){
    int flags[4][3], innerFlag = true;
    for(int i=0;i<2;i++){
        for(int j=0;j<2;j++){
            EdgeIterator it = frag.edgeIterator;
            it.batchIterate(tileXlt + i*(tileSize-1), tileYlt + j*(tileSize-1));
            for(int k=0;k<3;k++){
                flags[i*2+j][k] = (it.e[k].val >= 0);
            }
            if(it.check() == EdgeIterator::OUTER) innerFlag = false;
        }
    }
    for(int i=0;i<3;i++){
        bool flag = true;
        for(int j=0;j<4;j++){
            if(flags[j][i] == 1){
                flag = false;
                break;
            }
        }
        if(flag) return TileLevelResult::OUTER;
    }
    if(innerFlag)
        return TileLevelResult::INNER;
    return TileLevelResult::UNKNOWN;
}

std::atomic<int> tmp1 = 0, tmp2=0, tmp3=0;

// TLS counters for OUTER-pixel statistics; merged into frameStat once per tile.
thread_local uint64_t tlPixelVisited = 0;

static const bool useSpanRaster = []{
    const char *v = std::getenv("PIG4_SPAN_RASTER");
    return !v || std::strcmp(v, "0") != 0;
}();

// 仅用于 BaseShader 的空 INNER tile。整行连续写入，深度下界取实际写入值，
// 避免用四角重新求值时的舍入差异导致后续片元被误剔除。
static bool fillEmptyInnerTile(const Triangle2D &frag, Tile &tile){
    const int x0 = tile.tileX * tileSize, y0 = tile.tileY * tileSize;
    Iterator2D z = frag.zInv, u = frag.u_z, v = frag.v_z;
    z.batchIterate(x0, y0);
    u.batchIterate(x0, y0);
    v.batchIterate(x0, y0);

    float zMin = z.val;
    for(int y = 0; y < tileSize; ++y){
        float iz = z.val, uz = u.val, vz = v.val;
        for(int x = 0; x < tileSize; ++x){
            tile.triangleID[y][x] = frag.triangleID;
            tile.zInv[y][x] = iz;
            tile.u_z[y][x] = uz;
            tile.v_z[y][x] = vz;
            zMin = std::min(zMin, iz);
            iz += z.dv_dx;
            uz += u.dv_dx;
            vz += v.dv_dx;
        }
        z.yIterate();
        u.yIterate();
        v.yIterate();
    }

    // 空 tile 的深度测试是 0 < zInv。异常插值时恢复空块，交给普通路径逐像素测试。
    if(zMin <= 0.0f){
        memset(tile.triangleID, 0xff, sizeof(tile.triangleID));
        memset(tile.zInv, 0, sizeof(tile.zInv));
        return false;
    }
    tile.zInvMin = zMin;
    tile.cpCount = tileSize * tileSize;
    tlPixelVisited += tileSize * tileSize;
    return true;
}

void RenderTask::operator()(){
    const auto cpuStart = chrono::steady_clock::now();

    thread_local Tile tlTile;
    Tile *__restrict tile = &tlTile;
    tile->tileX = tileX;
    tile->tileY = tileY;
    tile->zInvMin = 1e9f;
    tile->cpCount = 0;

    memset(tile->triangleID, 0xff, sizeof(tile->triangleID));
    memset(tile->zInv, 0, sizeof(tile->zInv));


    sort(fragments.begin(), fragments.end(), [](const Triangle2D *a, const Triangle2D *b){
        return maxZInv[a->triangleID] > maxZInv[b->triangleID];
    });

    const int tileXlt = tileX * tileSize;
    const int tileYlt = tileY * tileSize;
    for(const Triangle2D *ptr:fragments){
        int tileLevelResult = TileLevelResult::UNKNOWN;

        // 包围盒是闭区间，屏幕右下边界也可以完整覆盖 tile。
        if(ptr->xlt <= tileXlt && ptr->ylt <= tileYlt
            && ptr->xrb >= tileXlt + tileSize - 1
            && ptr->yrb >= tileYlt + tileSize - 1)
            tileLevelResult = tileLevelIterate(*ptr, tileXlt, tileYlt);
        uint shaderConfig = ShaderInternal::triangles[ptr->triangleID].shaderConfig;

        // 只有边界 tile 需要扫描线裁剪。
        // spanReady=false 的片元必须回退旧路径，否则边界 tile 会被直接跳过。
        const bool spanHere = useSpanRaster && ptr->spanReady
            && tileLevelResult != TileLevelResult::INNER;

        if(shaderConfig & ShaderConfig::WireframeOnly)
            tileRasterization<WireframeShader>(*ptr, *tile, tileLevelResult);
        else if(shaderConfig & ShaderConfig::Highlight)
            tileRasterization<HighlightShader>(*ptr, *tile, tileLevelResult);
        else if(shaderConfig & ShaderConfig::UseAlphaBitmap){
            if(spanHere) spanTileRasterization<AlphaTestShader>(*ptr, *tile, tileLevelResult);
            else tileRasterization<AlphaTestShader>(*ptr, *tile, tileLevelResult);
        }else{
            if(tileLevelResult == TileLevelResult::INNER && tile->cpCount == 0
                && fillEmptyInnerTile(*ptr, *tile)) continue;
            if(spanHere) spanTileRasterization<BaseShader>(*ptr, *tile, tileLevelResult);
            else tileRasterization<BaseShader>(*ptr, *tile, tileLevelResult);
        }

    }

    const auto rasterEnd = chrono::steady_clock::now();

    const auto normalizeEnd = rasterEnd;

    auto sampleTex = [](const TextureMap &tex, float wf, uint mask, float u, float v) -> uint {
        const uint x0 = uint(int(u * wf)) & mask;
        const uint y0 = uint(int(v * wf)) & mask;
        return tex.pixel(x0, y0);
    };

    const auto &materials = assetManager.getMaterials();

    for(int y = 0; y < tileSize; y += 2){
        uint *row0 = ShaderInternal::buffer + (tileYlt + y) * ShaderInternal::pixelW + tileXlt;
        uint *row1 = row0 + ShaderInternal::pixelW;
        for(int x = 0; x < tileSize; x += 2){
            const uint t00 = tile->triangleID[y][x];
            const uint t10 = tile->triangleID[y][x + 1];
            const uint t01 = tile->triangleID[y + 1][x];
            const uint t11 = tile->triangleID[y + 1][x + 1];

            if(t00 < 0x80000000u && (((t00 ^ t10) | (t00 ^ t01) | (t00 ^ t11)) == 0)){
                // Fast path: 2x2 quad 全在同一个三角形内，合并 normalize + 单次 mip 计算 + 4 像素采样
                const Triangle &tri = ShaderInternal::triangles[t00];
                const uint shaderConfig = tri.shaderConfig;

                if(shaderConfig & ShaderConfig::WireframeOnly){
                    const uint c = colorDetermination<WireframeShader>(0.0f, 0.0f, t00, {1,0,0}, 0.0f);
                    row0[x] = c;
                    row0[x + 1] = c;
                    row1[x] = c;
                    row1[x + 1] = c;
                    continue;
                }

                const float iz00 = 1.0f / tile->zInv[y][x];
                const float iz10 = 1.0f / tile->zInv[y][x + 1];
                const float iz01 = 1.0f / tile->zInv[y + 1][x];
                const float iz11 = 1.0f / tile->zInv[y + 1][x + 1];

                const float u00 = tile->u_z[y][x] * iz00,         v00 = tile->v_z[y][x] * iz00;
                const float u10 = tile->u_z[y][x + 1] * iz10,     v10 = tile->v_z[y][x + 1] * iz10;
                const float u01 = tile->u_z[y + 1][x] * iz01,     v01 = tile->v_z[y + 1][x] * iz01;
                const float u11 = tile->u_z[y + 1][x + 1] * iz11, v11 = tile->v_z[y + 1][x + 1] * iz11;

                float d2 = 0.0f;
                if(!(shaderConfig & ShaderConfig::DisableMipmap)){
                    const float ux = u10 - u00, vx = v10 - v00;
                    const float uy = u01 - u00, vy = v01 - v00;
                    d2 = max(ux * ux + vx * vx, uy * uy + vy * vy);
                }

                const Material &material = materials[tri.materialID];
                const int w0 = material.mipmap2[0].w;
                const float pxSpan2 = std::clamp(d2 * float(w0 * w0), 1.0f, 65025.0f);
                const float lgSpan = 0.5f * fastLog2(pxSpan2);
                const int level = int(lgSpan) + 1;

                const TextureMap &texA = material.mipmap2[level - 1];
                const int wA = texA.w;
                const float wfA = float(wA);
                const uint maskA = uint(wA - 1);

                uint c00 = sampleTex(texA, wfA, maskA, u00, v00);
                uint c10 = sampleTex(texA, wfA, maskA, u10, v10);
                uint c01 = sampleTex(texA, wfA, maskA, u01, v01);
                uint c11 = sampleTex(texA, wfA, maskA, u11, v11);

                if(level > 1){
                    const float frac = float(level) - lgSpan;
                    if(frac > 0.2f){
                        const TextureMap &texB = material.mipmap2[level - 2];
                        const int wB = texB.w;
                        const float wfB = float(wB);
                        const uint maskB = uint(wB - 1);
                        const int k = int(256.0f * frac);
                        c00 = uintBlend(c00, sampleTex(texB, wfB, maskB, u00, v00), k);
                        c10 = uintBlend(c10, sampleTex(texB, wfB, maskB, u10, v10), k);
                        c01 = uintBlend(c01, sampleTex(texB, wfB, maskB, u01, v01), k);
                        c11 = uintBlend(c11, sampleTex(texB, wfB, maskB, u11, v11), k);
                    }
                }

                if(shaderConfig & ShaderConfig::Highlight){
                    c00 = uintBlend(c00, 0x40c8ff, 112);
                    c10 = uintBlend(c10, 0x40c8ff, 112);
                    c01 = uintBlend(c01, 0x40c8ff, 112);
                    c11 = uintBlend(c11, 0x40c8ff, 112);
                }

                if(shaderConfig & ShaderConfig::FlashlightSurface){
                    const int px = tileXlt + x, py = tileYlt + y;
                    c00 = FlashlightShader::shade(c00, tri.hardNormal, px, py, tile->zInv[y][x]);
                    c10 = FlashlightShader::shade(c10, tri.hardNormal, px+1, py, tile->zInv[y][x+1]);
                    c01 = FlashlightShader::shade(c01, tri.hardNormal, px, py+1, tile->zInv[y+1][x]);
                    c11 = FlashlightShader::shade(c11, tri.hardNormal, px+1, py+1, tile->zInv[y+1][x+1]);
                }
                row0[x] = 0xff000000u | c00;
                row0[x + 1] = 0xff000000u | c10;
                row1[x] = 0xff000000u | c01;
                row1[x + 1] = 0xff000000u | c11;
            }else if((t00 & t10 & t01 & t11) >= 0x80000000u){
                row0[x] = 0xff000000u;
                row0[x + 1] = 0xff000000u;
                row1[x] = 0xff000000u;
                row1[x + 1] = 0xff000000u;
            }else{
                // Slow path: 跨三角形或含未覆盖像素的 2x2 quad
                const uint tids[2][2] = {{t00, t10}, {t01, t11}};
                float qu[2][2], qv[2][2];
                for(int dy = 0; dy < 2; ++dy){
                    for(int dx = 0; dx < 2; ++dx){
                        if(tids[dy][dx] < 0x80000000u){
                            const float invZ = 1.0f / tile->zInv[y + dy][x + dx];
                            qu[dy][dx] = tile->u_z[y + dy][x + dx] * invZ;
                            qv[dy][dx] = tile->v_z[y + dy][x + dx] * invZ;
                        }
                    }
                }
                uint *rows[2] = {row0, row1};
                for(int dy = 0; dy < 2; ++dy){
                    for(int dx = 0; dx < 2; ++dx){
                        const uint tid = tids[dy][dx];
                        uint colorRef = 0xff000000u;
                        if(tid < 0x80000000u){
                            const float u = qu[dy][dx];
                            const float v = qv[dy][dx];
                            const Triangle &tri = ShaderInternal::triangles[tid];
                            const uint shaderConfig = tri.shaderConfig;
                            float d2 = 0.0f;
                            if(!(shaderConfig & ShaderConfig::DisableMipmap)){
                                float dx2 = 0.0f, dy2 = 0.0f;
                                if(tids[dy][dx ^ 1] == tid){
                                    const float ux = qu[dy][dx ^ 1] - u;
                                    const float vx = qv[dy][dx ^ 1] - v;
                                    dx2 = ux * ux + vx * vx;
                                }
                                if(tids[dy ^ 1][dx] == tid){
                                    const float uy = qu[dy ^ 1][dx] - u;
                                    const float vy = qv[dy ^ 1][dx] - v;
                                    dy2 = uy * uy + vy * vy;
                                }
                                d2 = max(dx2, dy2);
                            }
                            if(shaderConfig & ShaderConfig::WireframeOnly)
                                colorRef = colorDetermination<WireframeShader>(u, v, tid, {1,0,0}, d2);
                            else if(shaderConfig & ShaderConfig::Highlight)
                                colorRef = colorDetermination<HighlightShader>(u, v, tid, {1,0,0}, d2);
                            else if(shaderConfig & ShaderConfig::UseAlphaBitmap)
                                colorRef = colorDetermination<AlphaTestShader>(u, v, tid, {1,0,0}, d2);
                            else
                                colorRef = colorDetermination<BaseShader>(u, v, tid, {1,0,0}, d2);
                            if(shaderConfig & ShaderConfig::FlashlightSurface)
                                colorRef = FlashlightShader::shade(colorRef, tri.hardNormal,
                                    tileXlt+x+dx, tileYlt+y+dy, tile->zInv[y+dy][x+dx]);
                        }
                        rows[dy][x + dx] = colorRef;
                    }
                }
            }
        }
    }

    const auto shadeEnd = chrono::steady_clock::now();
    const auto us = [](auto a, auto b){
        return uint64_t(chrono::duration_cast<chrono::microseconds>(b - a).count());
    };
    frameStat.rasterUs.fetch_add(us(cpuStart, rasterEnd), memory_order_relaxed);
    frameStat.normalizeUs.fetch_add(us(rasterEnd, normalizeEnd), memory_order_relaxed);
    frameStat.shadeUs.fetch_add(us(normalizeEnd, shadeEnd), memory_order_relaxed);

    frameStat.pixelIterated.fetch_add(uint(tlPixelVisited), memory_order_relaxed);
    tlPixelVisited = 0;
}

void RenderTaskDispatcher::init(){
    tileH = camera.height;
    tileW = camera.width;

    for(int i=0;i<tileH;i++){
        for(int j=0;j<tileW;j++){
            taskBuffer[i][j].tileX = j;
            taskBuffer[i][j].tileY = i;
            taskBuffer[i][j].fragments.clear();
        }
    }
}

void RenderTaskDispatcher::submitFragment(const Triangle2D &frag, int tileX, int tileY){
    RenderTask &task = taskBuffer[tileY][tileX];
    task.fragments.push_back(&frag);
}



void RenderTaskDispatcher::finish(){
    const int threadCount = disp.activeThreads();
    static vector<vector<RenderTask>> threadTasks;
    threadTasks.resize(threadCount);
    for(int i=0;i<threadCount;i++)
        threadTasks[i].clear();

    tmp1=0;
    int id = 0;
    for(int y=0;y<tileH;y++){
        for(int x=0;x<tileW;x++){
            threadTasks[id % threadCount].push_back(std::move(taskBuffer[y][x]));
            ++id;
        }
    }

    disp.runBatch(threadTasks);

    // Move RenderTasks back into taskBuffer so per-tile fragment vector capacities are preserved across frames.
    for(int i=0;i<threadCount;i++){
        for(RenderTask &task : threadTasks[i]){
            taskBuffer[task.tileY][task.tileX] = std::move(task);
        }
        threadTasks[i].clear();
    }
    tmp1=tmp2=tmp3=0;
}

