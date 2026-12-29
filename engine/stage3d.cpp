#include "stage3d.h"
#ifdef PIG4_FRAME_PROBE
#include "dev/frameprobe.h"
#endif
#include "texturestreamer.h"
#include "render.h"
#include "raytest.h"
#include <QPaintEvent>
#include <QPainter>
#include <QFontMetrics>
#include <QCoreApplication>
#include <QAbstractTextDocumentLayout>
#include <QTextDocument>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
using namespace std;

// 3 槽轮换：displayIdx 正在显示、renderIdx 正在渲染、readyIdx 已完成待取，
// 三者互不相同。worker 只写 renderIdx 对应的 QImage 像素，主线程只换索引。
struct Stage3D::Pipeline {
    QImage frames[3];
    int renderIdx = -1;
    int readyIdx = -1;
    int displayIdx = -1; // 仅主线程读写

    mutable std::mutex mu;
    std::condition_variable cv;
    std::thread worker;
    bool hasJob = false;
    bool quit = false;
    int jobSlot = -1;
    CameraInfo jobCam{};

    Pipeline() : worker(&Pipeline::loop, this) {}

    ~Pipeline() {
        {
            std::lock_guard<std::mutex> lock(mu);
            quit = true;
        }
        cv.notify_all();
        if (worker.joinable())
            worker.join();
    }

    bool isIdle() {
        std::lock_guard<std::mutex> lock(mu);
        return renderIdx < 0 && !hasJob;
    }

    void waitIdle() {
        std::unique_lock<std::mutex> lock(mu);
        cv.wait(lock, [&] { return renderIdx < 0 && !hasJob; });
    }

    void adoptLatest() {
        std::lock_guard<std::mutex> lock(mu);
        if (readyIdx >= 0) {
            displayIdx = readyIdx;
            readyIdx = -1;
        }
    }

    void resetDisplay() {
        std::lock_guard<std::mutex> lock(mu);
        displayIdx = -1;
        readyIdx = -1;
    }

    bool dispatch(const CameraInfo &cam) {
        const int pw = cam.width * tileSize;
        const int ph = cam.height * tileSize;
        {
            std::lock_guard<std::mutex> lock(mu);
            if (renderIdx >= 0 || hasJob)
                return false;
            int idx = 0;
            for (int i = 0; i < 3; ++i) {
                if (i != displayIdx && i != readyIdx) {
                    idx = i;
                    break;
                }
            }
            if (frames[idx].width() != pw || frames[idx].height() != ph
                || frames[idx].format() != QImage::Format_RGB32) {
                frames[idx] = QImage(pw, ph, QImage::Format_RGB32);
            }
            jobSlot = idx;
            jobCam = cam;
            renderIdx = idx;
            hasJob = true;
        }
        cv.notify_one();
        return true;
    }

    const QImage &displayImage() const {
        static const QImage empty;
        return (displayIdx >= 0 && displayIdx < 3) ? frames[displayIdx] : empty;
    }

    void loop() {
        for (;;) {
            int idx;
            CameraInfo cam;
            {
                std::unique_lock<std::mutex> lock(mu);
                cv.wait(lock, [&] { return hasJob || quit; });
                if (quit)
                    return;
                idx = jobSlot;
                cam = jobCam;
                hasJob = false;
            }
            drawFrame(cam, reinterpret_cast<uint *>(frames[idx].bits()));
            {
                std::lock_guard<std::mutex> lock(mu);
                readyIdx = idx;
                renderIdx = -1;
            }
            cv.notify_all();
        }
    }
};

Stage3D::Stage3D(QWidget *parent)
    : QWidget{parent}
{
    activeCam = nullptr;
    root = new GameObject(this);
}

Stage3D::~Stage3D() = default;

void Stage3D::waitForRenderIdle(){
    if (m_pipeline)
        m_pipeline->waitIdle();
}

const QImage &Stage3D::presentedFrame() const {
    if (m_pipeline) {
        const QImage &img = m_pipeline->displayImage();
        if (!img.isNull())
            return img;
    }
    return frameBuffer;
}

void Stage3D::updateFrame(){
#ifdef PIG4_FRAME_PROBE
    FrameProbe::Scope stageTime(FrameProbe::row.stage);
    FrameProbe::CpuScope stageCpuTime(FrameProbe::row.stageCpu);
#endif
#if defined(Q_OS_ANDROID) && !defined(PIG4_FRAME_PROBE)
    static const bool pipelineEnabled =
        qEnvironmentVariableIsEmpty("PIG4_ROOM_SHOT")
        && qEnvironmentVariableIsEmpty("PIG4_DUMP_UV");
    if (pipelineEnabled) {
        updateFramePipelined();
        return;
    }
#endif
    updateFrameSync();
}

void Stage3D::updateFramePipelined(){
    auto frameStart = chrono::steady_clock::now();
    if (!m_pipeline)
        m_pipeline = make_unique<Pipeline>();

    // 先收下渲染线程最新完成的帧，正在渲染中的帧不阻塞主线程。
    m_pipeline->adoptLatest();

    static auto lastAnim = chrono::steady_clock::now();
    auto nowAnim = chrono::steady_clock::now();
    float dt = chrono::duration<float>(nowAnim - lastAnim).count();
    lastAnim = nowAnim;
    if (dt > 0.05f) dt = 0.05f;
    updateAnimations(root, dt);
    updateObjects(root, Transform());

    // drawFrame 只读全局 vertices/triangles 与 CameraInfo 副本；只有渲染线程
    // 空闲时才清空并重填这些缓冲，避免与在跑的 drawFrame 并发写。
    if(activeCam != nullptr && m_pipeline->isIdle()){
        clearRenderBuffer();
        textureStreamer.pumpMainThread();
        const CameraInfo cam = activeCam->camInfo;
        submitObjects(cam);
        if (m_pipeline->dispatch(cam)) {
            if (frameStat.fps > 0)
                avgRenderTime = 1e6 / frameStat.fps;
        }
    }

    window()->update();

    const auto frameEnd = chrono::steady_clock::now();
    double t = chrono::duration_cast<chrono::microseconds>(frameEnd - frameStart).count();
    frameTimes.push_back(t);
    if(frameTimes.size() > 100u) frameTimes.erase(frameTimes.begin());
    avgFrameTime = accumulate(frameTimes.begin(), frameTimes.end(), 0.0) / frameTimes.size();
}

void Stage3D::updateFrameSync(){
    auto frameStart = chrono::system_clock::now();

    // 调试 dump：每帧额外跑一遍 alpha-test UV 可视化，指定帧后落盘。
    static const QString debugUVPath = qEnvironmentVariable("PIG4_DUMP_UV");
    static const int debugUVDumpFrame = [] {
        int frame = qEnvironmentVariableIntValue("PIG4_DUMP_UV_FRAMES");
        return frame > 0 ? frame : 12;
    }();
    static int debugUVFrame = 0;
    setDebugUVCapture(!debugUVPath.isEmpty());
    if(!debugUVPath.isEmpty())
        ++debugUVFrame;

    static auto lastAnim = chrono::steady_clock::now();
    auto nowAnim = chrono::steady_clock::now();
    float dt = chrono::duration<float>(nowAnim - lastAnim).count();
    lastAnim = nowAnim;
    if (dt > 0.05f) dt = 0.05f;
    updateAnimations(root, dt);

    clearRenderBuffer();
    updateObjects(root, Transform());
    // 在并行渲染线程启动前完成后台已解码贴图的 O(1) swap 交接。
    textureStreamer.pumpMainThread();
    if(activeCam != nullptr){
        submitObjects(activeCam->camInfo);
        int pw = activeCam->camInfo.width * tileSize;
        int ph = activeCam->camInfo.height * tileSize;
        if(frameBuffer.isNull() || pw != frameBuffer.width() || ph != frameBuffer.height()){
            // Alpha testing is resolved in the rasterizer. The final image is opaque.
            frameBuffer = QImage(pw, ph, QImage::Format_RGB32);
        }
        drawFrame(activeCam->camInfo, (uint*)frameBuffer.bits());
        avgRenderTime = 1e6 / frameStat.fps;

    }
#ifdef PIG4_FRAME_PROBE
    // The full benchmark deliberately requests both paints for comparison.
    if (FrameProbe::fullWindow())
        window()->update();
    if (!FrameProbe::windowOnly())
        QWidget::update();
#elif defined(Q_OS_ANDROID)
    // Fractional scaling leaves stale edges with a partial backing-store update.
    // Updating the window also paints this viewport, so request it just once.
    window()->update();
#else
    QWidget::update();
#endif
    auto frameEnd = chrono::system_clock::now();
    double t = chrono::duration_cast<chrono::microseconds>(frameEnd - frameStart).count();
    frameTimes.push_back(t);
    if(frameTimes.size() > 100u) frameTimes.erase(frameTimes.begin());
    avgFrameTime = accumulate(frameTimes.begin(), frameTimes.end(), 0.0) / frameTimes.size();

    if(!debugUVPath.isEmpty() && debugUVFrame == debugUVDumpFrame)
        dumpDebugUV(debugUVPath);

    // 无界面截图模式：PIG4_ROOM_SHOT=<png path>，渲染若干帧后保存并退出
    const QString shotPath = qEnvironmentVariable("PIG4_ROOM_SHOT");
    if (!shotPath.isEmpty() && !frameBuffer.isNull()) {
        static int captureFrames = 0;
        int captureAfter = qEnvironmentVariableIntValue("PIG4_ROOM_SHOT_FRAMES");
        if (captureAfter <= 0) captureAfter = 10;
        if (++captureFrames == captureAfter) {
            if (frameBuffer.save(shotPath))
                qDebug() << "saved room test frame:" << shotPath;
            else
                qWarning() << "failed to save room test frame:" << shotPath;
            const QString uiShotPath = qEnvironmentVariable("PIG4_UI_SHOT");
            if (!uiShotPath.isEmpty()) {
                // 抓整个窗口，才能带上右侧栏和底部剧情条。
                QPixmap uiShot = window()->grab();
                if (uiShot.save(uiShotPath))
                    qDebug() << "saved UI frame:" << uiShotPath;
                else
                    qWarning() << "failed to save UI frame:" << uiShotPath;
            }
            QCoreApplication::quit();
        }
    }
}

void Stage3D::advanceSceneAnimations(float dt){
    updateAnimations(root, dt);
    updateObjects(root, Transform());
}

void Stage3D::renderSceneFrame(uint64_t *submitNs, uint64_t *drawNs){
    waitForRenderIdle();
    if (m_pipeline)
        m_pipeline->resetDisplay();
    const auto t0 = chrono::steady_clock::now();
    clearRenderBuffer();
    updateObjects(root, Transform());
    if(activeCam == nullptr){
        if(submitNs) *submitNs = 0;
        if(drawNs) *drawNs = 0;
        return;
    }
    submitObjects(activeCam->camInfo);
    const int pw = activeCam->camInfo.width * tileSize;
    const int ph = activeCam->camInfo.height * tileSize;
    if(frameBuffer.isNull() || pw != frameBuffer.width() || ph != frameBuffer.height()){
        frameBuffer = QImage(pw, ph, QImage::Format_RGB32);
    }
    uint *dst = reinterpret_cast<uint *>(frameBuffer.bits());
    const auto t1 = chrono::steady_clock::now();
    drawFrame(activeCam->camInfo, dst);
    const auto t2 = chrono::steady_clock::now();
    if(submitNs)
        *submitNs = uint64_t(chrono::duration_cast<chrono::nanoseconds>(t1 - t0).count());
    if(drawNs)
        *drawNs = uint64_t(chrono::duration_cast<chrono::nanoseconds>(t2 - t1).count());
    QWidget::update();
}

void Stage3D::paintEvent(QPaintEvent *evt){
    if(activeCam == nullptr) return;
    const QImage &img = presentedFrame();
    if(img.isNull()) return;
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
    // 直接按目标矩形缩放贴帧缓冲，避免每帧额外分配一张缩放图。
    const QSize target = img.size().scaled(size(), Qt::KeepAspectRatio);
    const QRect targetRect((width() - target.width()) / 2,
                           (height() - target.height()) / 2,
                           target.width(), target.height());
#ifdef PIG4_FRAME_PROBE
    if (!FrameProbe::skipImage()) {
        FrameProbe::Scope blitTime(FrameProbe::row.blit);
#endif
        painter.drawImage(targetRect.translated(0, qRound(frameOffsetY * target.height())), img);
#ifdef PIG4_FRAME_PROBE
    }
#endif
    if (sceneTint.alpha() > 0)
        painter.fillRect(targetRect, sceneTint);

    if(!reticleVisible) return;

    // 准星与交互提示（UI 层，不写进 frameBuffer）
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int cx = width() / 2;
    const int cy = height() / 2;
    const QColor crossColor = interactionHover ? QColor(255, 210, 80)
                                               : QColor(255, 255, 255, 190);
    painter.setPen(QPen(crossColor, 2));
    painter.drawLine(cx - 8, cy, cx - 3, cy);
    painter.drawLine(cx + 3, cy, cx + 8, cy);
    painter.drawLine(cx, cy - 8, cx, cy - 3);
    painter.drawLine(cx, cy + 3, cx, cy + 8);

    if(!interactionPrompt.isEmpty()){
        QFont font = painter.font();
        font.setPointSize(12);
        font.setBold(true);
        painter.setFont(font);

        // 提示文本可能带颜色标签（例如锁门时绿色的钥匙名）。
        const bool rich = Qt::mightBeRichText(interactionPrompt);
        QTextDocument doc;
        int tw = 0, th = 0;
        if(rich){
            doc.setDefaultFont(font);
            doc.setDocumentMargin(0);
            doc.setDefaultStyleSheet(QStringLiteral("p { margin: 0; }"));
            doc.setHtml(interactionPrompt);
            // 先用足够大的 page width 测理想宽度，再按该宽度单行排版。
            doc.setTextWidth(100000.0);
            tw = int(std::ceil(doc.idealWidth()));
            th = int(std::ceil(doc.size().height()));
            doc.setTextWidth(tw + 1);
        }else{
            const QFontMetrics fm(font);
            tw = fm.horizontalAdvance(interactionPrompt);
            th = fm.height();
        }

        const QRect box(cx - tw/2 - 10, cy + 24, tw + 20, th + 8);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 170));
        painter.drawRoundedRect(box, 5, 5);

        if(rich){
            painter.save();
            painter.translate(box.left() + 10, box.top() + 4);
            QAbstractTextDocumentLayout::PaintContext ctx;
            ctx.palette.setColor(QPalette::Text, QColor(255, 255, 255));
            doc.documentLayout()->draw(&painter, ctx);
            painter.restore();
        }else{
            painter.setPen(QColor(255, 255, 255));
            painter.drawText(box, Qt::AlignCenter, interactionPrompt);
        }
    }

}

void Stage3D::updateAnimations(GameObject *rt, float dt) const{
    if(rt == nullptr) return;
    rt->tick(dt);
    for(GameObject *child: rt->children())
        updateAnimations(child, dt);
}
void Stage3D::updateObjects(GameObject *rt, const Transform &curr, bool ignoreFlag) const{
    if(rt == nullptr) return;
    rt->modified = false;
    for(GameObject *child: rt->children()){
        assert(child != nullptr);
        Transform ttfa = child->transform * curr;
        if(child->modified || ignoreFlag)
            child->updatePosition(ttfa);
        updateObjects(child, ttfa, ignoreFlag || child->modified);
    }
}
void Stage3D::submitObjects(const CameraInfo &camera){
    m_occlusionStats = {};
    const Frustum frustum = Frustum::fromCamera(camera);
    auto collect = [&](auto &self, GameObject *parent) -> void {
        for(GameObject *child : parent->children()){
            if(!child->isRenderVisible()) continue;
            if(!child->culledBy(frustum)){
                if(m_occlusionEnabled)
                    m_candidates.push_back({child, qobject_cast<MeshActor *>(child)});
                else
                    child->submitForRender();
            }
            self(self, child); // 父节点的包围盒并不包含子树。
        }
    };
    collect(collect, root);
    if(!m_occlusionEnabled) return;

    const auto start = chrono::steady_clock::now();
    m_occlusion.clear(camera);
    for(const auto &item : m_candidates){
        auto *a = item.mesh;
        if(a && a->isStatic && OcclusionBuffer::isOccluder(a->worldBounds(), a->mesh, a->shaderConfigOverride)){
            m_occlusion.submit(a->mesh, a->shaderConfigOverride);
            ++m_occlusionStats.occluders;
        }
    }
    if(m_occlusionStats.occluders){
        for(auto &item : m_candidates){
            auto *a = item.mesh;
            if(!a || a->mesh.triangles.empty()) continue;
            ++m_occlusionStats.tested;
            if(m_occlusion.occluded(a->worldBounds())){
                ++m_occlusionStats.skipped;
                m_occlusionStats.trianglesSkipped += int(a->mesh.triangles.size());
                item.object = nullptr;
            }
        }
    }
    m_occlusionStats.elapsedNs = chrono::duration_cast<chrono::nanoseconds>(
        chrono::steady_clock::now() - start).count();
    // 保留原始提交顺序，不让后台 drawFrame 访问场景对象。
    for(const auto &item : m_candidates)
        if(item.object) item.object->submitForRender();
    m_candidates.clear();
}

SceneRayHit Stage3D::raytestMesh(MeshActor *actor, const Ray &ray)const{
    if(actor == nullptr) return {};
    Transform global = actor->getGlobalTransform();
    Transform inv = global.inverseTransform();
    float scale = actor->getScale();
    Ray localRay = {ray.point * inv.rotation + inv.translation, ray.direction * inv.rotation};
    localRay.point /= scale;
    auto ttfa = raytestManager.meshIntersect(actor->meshID, localRay);
    if(ttfa.hit)
        return {actor, ttfa.leaf.triangleID, ttfa.dis*scale,
                scale*ttfa.pos*global.rotation+global.translation};
    return {};
}

SceneRayHit Stage3D::raytest(const Ray &ray)const{
    QList<SceneRayHit> res = root->forEach([&](MeshActor *actor) -> SceneRayHit{
        // 隐藏的对象不参与场景射线：玩家头顶探测走的就是这条射线，
        // 被禁用的挡板只是隐藏了网格，碰撞体已关，但这里仍会把它当成天花板。
        for (const GameObject *node = actor; node != nullptr; node = node->parent()) {
            if (!node->isRenderVisible())
                return {};
        }
        return raytestMesh(actor, ray);
    });
    if (res.isEmpty()) return {};
    return *min_element(res.begin(), res.end(), [](SceneRayHit a, SceneRayHit b){
        if(a.miss()) return false;
        if(b.miss()) return true;
        return a.dis < b.dis;
    });
}

StaticRayHit Stage3D::raytestStatic(const Ray &ray)const{
    if (!m_activeStaticCollisionTrees.isEmpty()) {
        StaticRayHit best;
        best.dis = 1e30f;
        for (const BVHTree<Triangle> *tree : m_activeStaticCollisionTrees) {
            if (tree == nullptr)
                continue;
            const auto hit = tree->intersect(ray);
            if (hit.hit && hit.dis < best.dis) {
                best.hit = true;
                best.dis = hit.dis;
                best.pos = hit.pos;
            }
        }
        return best;
    }

    if(raytestManager.staticSceneBVH.size() == 0) return {};
    auto hit = raytestManager.staticSceneBVH.intersect(ray);
    return {hit.hit, hit.dis, hit.pos};
}

// 过会给对象树也安排上 BVH

Ray Stage3D::pixelToRay(int x, int y) const{
    if(activeCam == nullptr) return {};
    const QImage &img = presentedFrame();
    const int pw = img.isNull() ? int(activeCam->camInfo.width * tileSize) : img.width();
    const int ph = img.isNull() ? int(activeCam->camInfo.height * tileSize) : img.height();
    if(pw <= 0 || ph <= 0 || width() <= 0 || height() <= 0) return {};
    int x1 = (float)x/this->size().width() * pw;
    int y1 = (float)y/this->size().height() * ph;
    return activeCam->pixelToRay(x1, y1);
}
namespace {

// AABB vs OBB 的分离轴检测；只返回一个撞到的面，供现有的滑墙/落地逻辑使用。
bool obbIntersectsAabb(const DynamicBoxCollider &collider, const BBox3D &box,
                       BoxtestResult &result)
{
    const Vec3 axes[3] = {
        collider.transform.rotation.row(0),
        collider.transform.rotation.row(1),
        collider.transform.rotation.row(2),
    };
    const float ext[3] = {
        collider.halfSize.x, collider.halfSize.y, collider.halfSize.z
    };
    const Vec3 worldAxes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Vec3 boxCenter = {
        (box.x1 + box.x2) * 0.5f,
        (box.y1 + box.y2) * 0.5f,
        (box.z1 + box.z2) * 0.5f,
    };
    const Vec3 boxHalf = {
        (box.x2 - box.x1) * 0.5f,
        (box.y2 - box.y1) * 0.5f,
        (box.z2 - box.z1) * 0.5f,
    };
    const Vec3 delta = boxCenter - collider.transform.translation;

    float bestOverlap = 1e30f;
    Vec3 bestNormal = {0, 1, 0};

    auto testAxis = [&](Vec3 axis, bool faceAxis) -> bool {
        const float len = axis.len();
        if (len < 1e-6f)
            return true;
        axis /= len;

        const float boxRadius = boxHalf.x * std::abs(axis.x)
                              + boxHalf.y * std::abs(axis.y)
                              + boxHalf.z * std::abs(axis.z);
        float obbRadius = 0.0f;
        for (int i = 0; i < 3; ++i)
            obbRadius += ext[i] * std::abs(axis.dot(axes[i]));

        const float distance = std::abs(delta.dot(axis));
        const float overlap = boxRadius + obbRadius - distance;
        if (overlap <= 0.0f)
            return false;

        if (faceAxis && overlap < bestOverlap) {
            bestOverlap = overlap;
            bestNormal = axis * (delta.dot(axis) >= 0.0f ? 1.0f : -1.0f);
        }
        return true;
    };

    for (const Vec3 &axis : worldAxes)
        if (!testAxis(axis, true)) return false;
    for (const Vec3 &axis : axes)
        if (!testAxis(axis, true)) return false;
    for (const Vec3 &a : axes)
        for (const Vec3 &b : worldAxes)
            if (!testAxis(a.cross(b), false)) return false;

    result.normal = bestNormal;
    result.ymin = collider.transform.translation.y
                - (ext[0] * std::abs(axes[0].y)
                 + ext[1] * std::abs(axes[1].y)
                 + ext[2] * std::abs(axes[2].y));
    return true;
}

} // namespace

BBox3D boxTransform(const BBox3D &box, const Transform &transform){
    vector<Vec3> lst;
    for(float x:{box.x1, box.x2})
        for(float y:{box.y1, box.y2})
            for(float z:{box.z1, box.z2}){
                Vec3 v = {x, y, z};
                v = v*transform.rotation + transform.translation;
                lst.push_back(v);
            }
    BBox3D ret(lst);
    return ret;
}
set<BoxtestResult> Stage3D::boxtest(const BBox3D &box)const{
    set<BoxtestResult> result;
    if (!m_activeStaticCollisionTrees.isEmpty()) {
        for (const BVHTree<Triangle> *tree : m_activeStaticCollisionTrees) {
            if (tree == nullptr)
                continue;
            result.merge(tree->boxIntersect(box));
        }
    } else {
        result = raytestManager.sceneBoxIntersect(box);
    }
    for (auto it = dynamicColliders.constBegin(); it != dynamicColliders.constEnd(); ++it) {
        if (!it.value().enabled)
            continue;
        BoxtestResult hit;
        if (obbIntersectsAabb(it.value(), box, hit))
            result.insert(hit);
    }
    return result;
}

int Stage3D::addDynamicCollider(const Transform &worldTransform, const Vec3 &halfSize,
                                bool enabled)
{
    const int id = nextDynamicColliderId++;
    dynamicColliders.insert(id, {worldTransform, halfSize, enabled});
    return id;
}

void Stage3D::setDynamicColliderEnabled(int id, bool enabled)
{
    auto it = dynamicColliders.find(id);
    if (it != dynamicColliders.end())
        it.value().enabled = enabled;
}

void Stage3D::removeDynamicCollider(int id)
{
    dynamicColliders.remove(id);
}

void Stage3D::buildStaticBVH(){
    updateFrame();
    raytestManager.buildStaticBVH(root->forEach([](const MeshActor *actor)->Mesh{
        if(actor->isStatic)
            return actor->mesh;
        else return {};
    }));
    qDebug()<<"scene static BVH built:"<<raytestManager.staticSceneBVH.size();
}

void Stage3D::setActiveStaticCollisionTrees(
    const QList<const BVHTree<Triangle>*> &trees)
{
    m_activeStaticCollisionTrees = trees;
}

int Stage3D::staticBVHNodeCount() const
{
    if (m_activeStaticCollisionTrees.isEmpty())
        return int(raytestManager.staticSceneBVH.size());

    int nodes = 0;
    for (const BVHTree<Triangle> *tree : m_activeStaticCollisionTrees) {
        if (tree != nullptr)
            nodes += int(tree->size());
    }
    return nodes;
}

GameObject *Stage3D::loadObj(const QString &path, bool isStatic){
    return instantiateObj(assetManager.parseOBJ(path, isStatic), isStatic);
}

GameObject *Stage3D::instantiateObj(const QList<ObjPart> &parts, bool isStatic){
    if (parts.isEmpty()) return nullptr;
    auto *ret = new GameObject();
    for (const ObjPart &part : parts) {
        auto *actor = new MeshActor(part.meshId, isStatic, ret);
        actor->setObjectName(part.name);
        raytestManager.appendMesh(actor->mesh);
    }
    return ret;
}

int Stage3D::addRuntimeMesh(const Mesh &mesh){
    const int id = assetManager.addMesh(mesh);
    raytestManager.appendMesh(assetManager.getMeshes()[id]);
    return id;
}

void Stage3D::updateRuntimeMesh(int meshID, const Mesh &mesh){
    auto &meshes = assetManager.getMeshes();
    if(meshID < 0 || meshID >= int(meshes.size())) return;
    Mesh updated = mesh;
    updated.meshID = uint(meshID);
    meshes[meshID] = updated;
    raytestManager.rebuildMesh(meshID, updated);
}
