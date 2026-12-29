#include "texturestreamer.h"

#include <QDebug>
#include <QImage>
#include <algorithm>
#include <cstring>
#include <utility>

TextureStreamer textureStreamer;

namespace {
// 仅限制世界贴图。几何宽高比和 2D 查看界面仍使用原图。
constexpr int spriteLimit = 512;

QImage spritePixels(const QImage &image)
{
    int side = 2;
    while (side < spriteLimit && side < std::max(image.width(), image.height()))
        side *= 2;
    QImage pixels = image.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32);
    return pixels.bytesPerLine() == side * 4 ? pixels : pixels.copy();
}

std::vector<TextureMap> hiddenSprite()
{
    auto chain = Material::buildPlaceholderMipmap();
    // 等待加载期间不显示不透明的占位矩形。
    chain.front().alpha = {0};
    return chain;
}
}

void TextureStreamer::SpriteSource::pack()
{
    if (pixels.isNull()) return;
    // ARGB32 方图每行紧密排列；热更新的电视等不会每帧压缩。
    side = pixels.width();
    packed = qCompress(pixels.constBits(), side * side * 4, 1);
    packed.squeeze(); // qCompress 预分配的容量接近未压缩的大小。
    if (!packed.isEmpty()) pixels = {};
}

QImage TextureStreamer::SpriteSource::decode() const
{
    if (draw) return spritePixels(draw());
    if (!pixels.isNull()) return pixels;
    if (packed.isEmpty()) return {};
    const QByteArray bytes = qUncompress(packed);
    if (bytes.size() != side * side * 4) return {};
    QImage image(side, side, QImage::Format_ARGB32);
    if (!image.isNull()) std::memcpy(image.bits(), bytes.constData(), bytes.size());
    return image;
}

int TextureStreamer::addSprite(const QImage &image)
{
    if (image.isNull()) return -1;
    auto &materials = assetManager.getMaterials();
    const int id = int(materials.size());
    Material &mat = materials.emplace_back();
    mat.streamable = true;
    mat.resident = false;
    mat.keepAlpha = true;
    mat.mipmap2 = hiddenSprite();
    auto &source = m_sprites[id];
    source.pixels = spritePixels(image);
    source.revision = 1;
    return id;
}

void TextureStreamer::updateSprite(int id, const QImage &image)
{
    auto it = m_sprites.find(id);
    if (it == m_sprites.end() || image.isNull()) return;
    it->pixels = spritePixels(image);
    it->packed.clear();
    it->draw = {};
    ++it->revision;
    m_dirtySprites.insert(id);
}

void TextureStreamer::updateSpriteFrame(int id, std::function<QImage()> draw)
{
    auto it = m_sprites.find(id);
    if (it == m_sprites.end() || !draw) return;
    it->pixels = {};
    it->packed.clear();
    it->draw = std::move(draw);
    ++it->revision;
    m_dirtySprites.insert(id);
}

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

    for (auto it = m_sprites.begin(); it != m_sprites.end(); ++it) {
        if (!keepResident.contains(it.key()))
            it->pack();
    }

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
        mat.mipmap2 = m_sprites.contains(id) ? hiddenSprite()
            : mat.lowResMipmap.empty()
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
            if (!mat.streamable || mat.resident)
                continue;
            auto sprite = m_sprites.value(id);
            if (sprite.draw) {
                // 依赖 Qt 字体等的程序绘图只在主线程执行，后台任务不持有回调。
                m_dirtySprites.insert(id);
                continue;
            }
            if (m_inFlightIds.count(id) || enqueued.count(id))
                continue;
            m_pendingJobs.push_back(LoadJob{id, mat.sourcePath, mat.keepAlpha, std::move(sprite)});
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
        if (!mat.streamable || mat.resident)
            continue;

        const auto sprite = m_sprites.constFind(id);
        const bool isSprite = sprite != m_sprites.cend();
        const QImage img = isSprite ? sprite->decode() : QImage(mat.sourcePath);
        if (img.isNull()) {
            qWarning() << "[TextureStreamer] failed to load texture:" << mat.sourcePath;
            continue;
        }
        auto chain = Material::buildMipmapChain(img, mat.keepAlpha);
        if (chain.empty())
            continue;
        if (!isSprite && mat.lowResMipmap.empty())
            mat.lowResMipmap = Material::buildLowResMipmap(chain);
        mat.mipmap2 = std::move(chain);
        mat.resident = true;
    }
}

void TextureStreamer::pumpMainThread()
{
    // 只在渲染间隙换图。跨房间谜题可以更新远处的画面，不因此加载房间。
    auto &materials = assetManager.getMaterials();
    for (int id : std::as_const(m_dirtySprites)) {
        Material &mat = materials[id];
        if (mat.resident || m_wantedIds.count(id)) {
            auto chain = Material::buildMipmapChain(m_sprites.value(id).decode(), true);
            if (chain.empty()) continue;
            mat.mipmap2 = std::move(chain);
            mat.resident = true;
        }
    }
    m_dirtySprites.clear();

    std::vector<CompletedJob> done;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_completedJobs.empty())
            return;
        done.swap(m_completedJobs);
    }

    const int matCount = int(materials.size());
    std::vector<std::vector<TextureMap>> toFree;

    for (auto &item : done) {
        if (item.materialId < 0 || item.materialId >= matCount) {
            toFree.push_back(std::move(item.mipmap));
            continue;
        }
        Material &mat = materials[item.materialId];
        if (!mat.streamable || (item.revision && item.revision != m_sprites.value(item.materialId).revision)) {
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

        // 在锁外执行文件或 SPR 快照解码与 mipmap 生成。
        std::vector<TextureMap> chain;
        std::vector<TextureMap> lowRes;
        const bool isSprite = job.sprite.revision != 0;
        const QImage img = isSprite ? job.sprite.decode() : QImage(job.sourcePath);
        if (!img.isNull()) {
            chain = Material::buildMipmapChain(img, job.keepAlpha);
            if (!isSprite && !chain.empty())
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
                    CompletedJob{job.materialId, job.sprite.revision, std::move(chain), std::move(lowRes)});
                keepResult = true;
            }
        }

        // 如果任务在解码期间已过期，chain/lowRes 会在函数体作用域结束时在锁外安全释放。
        Q_UNUSED(keepResult);
    }
}
