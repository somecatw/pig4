#ifndef TEXTURESTREAMER_H
#define TEXTURESTREAMER_H

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <vector>

#include "assetmanager.h"

// 异步贴图流式加载器：
// - 后台单 worker 线程在锁外完成 QImage 解码、mipmap 构建与旧 mipmap 析构释放；
// - 任务队列、已完成交接队列、回收队列全部由互斥锁保护；
// - 主线程仅在渲染帧开始前（并行渲染线程尚未启动时）调用 pumpMainThread()，
//   以 O(1) std::swap 完成贴图上下线，保证渲染热路径零锁、零竞态。
class TextureStreamer
{
public:
    TextureStreamer();
    ~TextureStreamer();

    TextureStreamer(const TextureStreamer &) = delete;
    TextureStreamer &operator=(const TextureStreamer &) = delete;

    // 每个世界 SPR 一个稳定的材质 ID。更新只提交新画面，不读写谜题状态。
    int addSprite(const QImage &image);
    void updateSprite(int materialId, const QImage &image);
    void updateSpriteFrame(int materialId, std::function<QImage()> draw);

    // 仅在主线程调用：更新需要加载的优先级队列与需要保持常驻的材质集合。
    // 不在 keepResident 中的 streamable 材质会立即换回低清占位，高清内存交由后台线程释放。
    void updateResidentSet(const QVector<int> &highPriority,
                           const QVector<int> &prefetch,
                           const QSet<int> &keepResident);

    // 仅在主线程调用：同步确保指定材质已加载为高清（用于启动首帧、传送、读档）。
    void ensureLoadedSync(const QSet<int> &materialIds);

    // 仅在主线程、每帧 drawFrame() 之前调用：把后台完成的 mipmap 瞬时换入 m_materials。
    void pumpMainThread();

    void shutdown();

private:
    // 热更新保留最新一帧，冷却后仅保留压缩的像素。后台任务只读取值快照。
    struct SpriteSource {
        QImage pixels;
        QByteArray packed;
        std::function<QImage()> draw;
        int side = 0;
        quint64 revision = 0;
        void pack();
        QImage decode() const;
    };
    QHash<int, SpriteSource> m_sprites;
    QSet<int> m_dirtySprites;

    struct LoadJob {
        int materialId = -1;
        QString sourcePath;
        bool keepAlpha = false;
        SpriteSource sprite;
    };

    struct CompletedJob {
        int materialId = -1;
        quint64 revision = 0;
        std::vector<TextureMap> mipmap;
        std::vector<TextureMap> lowRes;
    };

    void ensureStartedLocked();
    void workerLoop();

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;
    bool m_started = false;
    bool m_stop = false;

    std::unordered_set<int> m_wantedIds;
    std::unordered_set<int> m_inFlightIds;
    std::deque<LoadJob> m_pendingJobs;
    std::vector<CompletedJob> m_completedJobs;
    std::vector<std::vector<TextureMap>> m_trashMipmaps;
};

extern TextureStreamer textureStreamer;

#endif // TEXTURESTREAMER_H
