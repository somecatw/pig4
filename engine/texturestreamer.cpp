#include "texturestreamer.h"

#include <QDebug>
#include <QImage>

TextureStreamer textureStreamer;

TextureStreamer::TextureStreamer() = default;

TextureStreamer::~TextureStreamer()
{
    shutdown();
}

void TextureStreamer::shutdown()
{
    std::thread workerToJoin;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_started)
            return;
        m_stop = true;
        m_pendingJobs.clear();
        m_wantedIds.clear();
        workerToJoin = std::move(m_worker);
        m_started = false;
    }
    m_cv.notify_all();
    if (workerToJoin.joinable())
        workerToJoin.join();

    std::lock_guard<std::mutex> lock(m_mutex);
    m_completedJobs.clear();
    m_trashMipmaps.clear();
    m_inFlightIds.clear();
}

void TextureStreamer::ensureStartedLocked()
{
    if (m_started || m_stop)
        return;
    m_started = true;
    m_worker = std::thread(&TextureStreamer::workerLoop, this);
}

void TextureStreamer::updateResidentSet(const QVector<int> &highPriority,
                                        const QVector<int> &prefetch,
                                        const QSet<int> &keepResident)
{
    auto &materials = assetManager.getMaterials();
    const int matCount = int(materials.size());

    // 1. 先在主线程（渲染间隙）把不再需要常驻的 streamable 材质换回低清占位，
    //    大块 mipmap 移交给后台线程释放。
    std::vector<std::vector<TextureMap>> toFree;
    for (int id = 0; id < matCount; ++id) {
        Material &mat = materials[id];
        if (!mat.streamable || !mat.resident)
            continue;
        if (keepResident.contains(id))
            continue;

        std::vector<TextureMap> evicted = std::move(mat.mipmap2);
        mat.mipmap2 = mat.lowResMipmap.empty()
            ? Material::buildPlaceholderMipmap()
            : mat.lowResMipmap;
        mat.resident = false;
        toFree.push_back(std::move(evicted));
    }

    // 2. 更新线程安全队列：高优先级在前，预热在后；已经 resident 或 in-flight 的不重复入队。
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stop)
        return;

    m_wantedIds.clear();
    m_wantedIds.reserve(size_t(keepResident.size()));
    for (int id : keepResident) {
        if (id >= 0 && id < matCount && materials[id].streamable)
            m_wantedIds.insert(id);
    }

    m_pendingJobs.clear();
    std::unordered_set<int> enqueued;
    auto enqueueList = [&](const QVector<int> &list) {
        for (int id : list) {
            if (id < 0 || id >= matCount)
                continue;
            const Material &mat = materials[id];
            if (!mat.streamable || mat.resident || mat.sourcePath.isEmpty())
                continue;
            if (m_inFlightIds.count(id) || enqueued.count(id))
                continue;
            m_pendingJobs.push_back(LoadJob{id, mat.sourcePath, mat.keepAlpha});
            enqueued.insert(id);
            m_wantedIds.insert(id);
        }
    };
    enqueueList(highPriority);
    enqueueList(prefetch);

    for (auto &evicted : toFree)
        m_trashMipmaps.push_back(std::move(evicted));

    if (!m_pendingJobs.empty() || !m_trashMipmaps.empty()) {
        ensureStartedLocked();
        m_cv.notify_one();
    }
}

void TextureStreamer::ensureLoadedSync(const QSet<int> &materialIds)
{
    // 先把后台已经解码完的交接掉，避免重复解码。
    pumpMainThread();

    auto &materials = assetManager.getMaterials();
    const int matCount = int(materials.size());
    for (int id : materialIds) {
        if (id < 0 || id >= matCount)
            continue;
        Material &mat = materials[id];
        if (!mat.streamable || mat.resident || mat.sourcePath.isEmpty())
            continue;

        const QImage img(mat.sourcePath);
        if (img.isNull()) {
            qWarning() << "[TextureStreamer] failed to load texture:" << mat.sourcePath;
            continue;
        }
        auto chain = Material::buildMipmapChain(img, mat.keepAlpha);
        if (chain.empty())
            continue;
        if (mat.lowResMipmap.empty())
            mat.lowResMipmap = Material::buildLowResMipmap(chain);
        mat.mipmap2 = std::move(chain);
        mat.resident = true;
    }
}

void TextureStreamer::pumpMainThread()
{
    std::vector<CompletedJob> done;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_completedJobs.empty())
            return;
        done.swap(m_completedJobs);
    }

    auto &materials = assetManager.getMaterials();
    const int matCount = int(materials.size());
    std::vector<std::vector<TextureMap>> toFree;

    for (auto &item : done) {
        if (item.materialId < 0 || item.materialId >= matCount) {
            toFree.push_back(std::move(item.mipmap));
            continue;
        }
        Material &mat = materials[item.materialId];
        if (!mat.streamable) {
            toFree.push_back(std::move(item.mipmap));
            continue;
        }
        // 检查在交接前是否仍被需要（可能刚被 updateResidentSet 淘汰）。
        bool stillWanted = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            stillWanted = m_wantedIds.count(item.materialId) > 0;
        }
        if (!stillWanted || mat.resident) {
            if (mat.lowResMipmap.empty() && !item.lowRes.empty())
                mat.lowResMipmap = std::move(item.lowRes);
            toFree.push_back(std::move(item.mipmap));
            continue;
        }

        if (mat.lowResMipmap.empty() && !item.lowRes.empty())
            mat.lowResMipmap = std::move(item.lowRes);
        std::swap(mat.mipmap2, item.mipmap);
        mat.resident = true;
        toFree.push_back(std::move(item.mipmap));
    }

    if (!toFree.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_stop) {
            for (auto &oldMip : toFree)
                m_trashMipmaps.push_back(std::move(oldMip));
            ensureStartedLocked();
            m_cv.notify_one();
        }
    }
}

void TextureStreamer::workerLoop()
{
    for (;;) {
        LoadJob job;
        bool hasJob = false;
        std::vector<std::vector<TextureMap>> localTrash;

        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this]() {
                return m_stop || !m_trashMipmaps.empty() || !m_pendingJobs.empty();
            });

            if (!m_trashMipmaps.empty())
                localTrash.swap(m_trashMipmaps);

            if (m_stop) {
                lock.unlock();
                localTrash.clear();
                return;
            }

            while (!m_pendingJobs.empty()) {
                LoadJob candidate = std::move(m_pendingJobs.front());
                m_pendingJobs.pop_front();
                if (m_wantedIds.count(candidate.materialId) == 0)
                    continue;
                m_inFlightIds.insert(candidate.materialId);
                job = std::move(candidate);
                hasJob = true;
                break;
            }
        }

        // 在锁外释放旧 mipmap 内存，避免阻塞主线程与任务入队。
        localTrash.clear();

        if (!hasJob)
            continue;

        // 在锁外执行 PNG 解码与 mipmap 生成。
        std::vector<TextureMap> chain;
        std::vector<TextureMap> lowRes;
        const QImage img(job.sourcePath);
        if (!img.isNull()) {
            chain = Material::buildMipmapChain(img, job.keepAlpha);
            if (!chain.empty())
                lowRes = Material::buildLowResMipmap(chain);
        } else {
            qWarning() << "[TextureStreamer] async load failed:" << job.sourcePath;
        }

        bool keepResult = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_inFlightIds.erase(job.materialId);
            if (!m_stop && !chain.empty() && m_wantedIds.count(job.materialId) > 0) {
                m_completedJobs.push_back(
                    CompletedJob{job.materialId, std::move(chain), std::move(lowRes)});
                keepResult = true;
            }
        }

        // 如果任务在解码期间已过期，chain/lowRes 会在函数体作用域结束时在锁外安全释放。
        Q_UNUSED(keepResult);
    }
}
