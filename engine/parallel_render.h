#ifndef PARALLEL_RENDER_H
#define PARALLEL_RENDER_H

#include <QObject>
#include "structures.h"
#include "utils.h"

int maxRenderThreads();
int autoRenderThreads();
int renderThreadOverride();
// 0 表示自动。设置与绘制都在主线程，下一帧开始时才调整并发数。
void requestRenderThreads(int count);
void applyRenderThreads();
const uint tileBufferH = 20, tileBufferW = 30;

struct alignas(64) Tile{
    int tileX, tileY;
    float zInvMin;
    int cpCount;
    uint triangleID[tileSize][tileSize];
    float zInv[tileSize][tileSize], u_z[tileSize][tileSize], v_z[tileSize][tileSize];
};

struct TiledFragment{
    int xlt, ylt, xrb, yrb;
    const Triangle2D *fragment;
};

struct RenderTask{
    int tileX = 0, tileY = 0;
    std::vector<const Triangle2D*> fragments;

    RenderTask() = default;
    RenderTask(const RenderTask&) = default;
    RenderTask(RenderTask &&other) noexcept{
        if(&other == this)return;
        tileX = other.tileX;
        tileY = other.tileY;
        swap(fragments, other.fragments);
    }
    RenderTask &operator=(const RenderTask&) = default;
    RenderTask &operator=(RenderTask &&other) noexcept{
        if(&other == this) return *this;
        tileX = other.tileX;
        tileY = other.tileY;
        swap(fragments, other.fragments);
        return *this;
    }
    void operator()();
};

class RenderTaskDispatcher{
public:
    int tileH, tileW;
    RenderTask taskBuffer[tileBufferH][tileBufferW];
    uint *globalColorBuffer;
    TaskDispatcher<RenderTask> disp;

    RenderTaskDispatcher(int _threadCount):disp(_threadCount){}
    void init();
    void submitFragment(const Triangle2D &frag, int tileX, int tileY);
    void finish();
};

extern RenderTaskDispatcher taskDispatcher;

#endif // PARALLEL_RENDER_H
