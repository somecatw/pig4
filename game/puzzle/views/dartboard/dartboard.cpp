#include "dartboard.h"
#include "assetmanager.h"
#include "itemicons.h"
#include "puzzleui.h"
#include "playercontroller.h"
#include "stage3d.h"
#include "worldstate.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
#include <QGridLayout>
#include <QToolButton>
#endif
#include <array>
#include <cmath>
#include <memory>
#include <numbers>

namespace
{
// 坐标系以未拉开的盘面中心为原点，+X 向右，+Y 向上，+Z 指向玩家。
// 原图 302×302，拉开后下移 124 像素，PH 覆盖整个 302×426 的行程。
constexpr float BoardScale = 1.3f; // 相对初版盘面的倍率，和 building.json 的尺寸、偏移同步
constexpr float Unit = .035f * BoardScale;
constexpr float Offset = 62 * Unit;
constexpr float Distance = 17.f * BoardScale; // 解锁后近景的观察距离
constexpr float ReleaseDistance = 6.f; // 吸盘在准星射线上，镖尾也要在镜头前
constexpr float ThrowSpeed = 60.f; // 模型单位 / 秒
const Vec3 Gravity{0, -38, 0};
const std::array<QString, 4> Ids{"dart_red", "dart_green", "dart_blue", "dart_yellow"};
const std::array<QColor, 4> Colors{QColor("#ff4337"), QColor("#42ea66"),
                                  QColor("#478aff"), QColor("#ffe338")};

enum Phase { Playing, Solved, Open, Empty };

QImage boardImage(Phase phase)
{
    QImage image(302, 426, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    if (phase >= Open) {
        p.drawImage(40, 0, ItemIcons::imageIcon("dartboard_back.png"));
        if (phase == Open) {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const QImage key = ItemIcons::keyIcon(ItemIcons::silver(), 8);
            p.save();
            p.translate(151, 110);
            p.rotate(-90);
            p.drawImage(QRect(-32, -32, 64, 64), key);
            p.restore();
        }
    }
    p.drawImage(0, phase >= Open ? 124 : 0, ItemIcons::imageIcon("dartboard.png"));
    return image;
}

int sector(Vec3 point)
{
    // 图上的靶心略偏下，避开红心和外框。20 在正上方，顺时针编号。
    constexpr int numbers[] = {20,1,18,4,13,6,10,15,2,17,3,19,7,16,8,11,14,9,12,5};
    float x = point.x / Unit - 1, y = point.y / Unit + 7;
    float r = std::hypot(x, y);
    if (r < 18 || r > 137)
        return 0;
    const int index = qRound(std::atan2(x, y) * 10 / std::numbers::pi_v<float>);
    return numbers[(index + 20) % 20];
}

struct Hit {
    int number = -1; // -1 未投，0 脱靶
    Vec3 point;
};
using Hits = std::array<Hit, 4>;

bool correct(const Hits &hits)
{
    // _39_FeiBiao 只认四个扇区，不限制颜色或顺序。
    for (int n : {2, 3, 5, 6})
        if (std::none_of(hits.begin(), hits.end(), [n](const Hit &h) { return h.number == n; }))
            return false;
    return true;
}

class Dartboard final : public Puzzle
{
public:
    Dartboard(const PuzzleDef &def, MeshActor *sprite)
        : Puzzle(def, sprite), assets(def.assetDir) {}

    QString promptText(const QString &) const override { return QStringLiteral("交互"); }
    PuzzleView *createView(QWidget *parent) override;

    void prepareSurfaces(Stage3D *scene) override
    {
        stage = scene;
        // 新游戏重建 Puzzle 时沿用挂在 PH 上的四个 actor 和材质。
        for (int i = 0; i < 4; ++i)
            darts[i] = sprite()->findChild<MeshActor *>(Ids[i], Qt::FindDirectChildrenOnly);
        if (darts[0])
            return;

        std::unique_ptr<GameObject> model(stage->loadObj(assets.filePath("shared/dart.obj")));
        const QImage ao(assets.filePath("shared/Line107_VRayAOMap-01.png"));
        auto *source = model ? model->findChild<MeshActor *>() : nullptr;
        if (!source || ao.isNull()) {
            qWarning() << "dart model or AO missing";
            return;
        }
        Mesh mesh = source->mesh;
        // Max 导出的是场景坐标，局部 -Z 端的吸盘中心才是碰撞点。
        std::vector<Vec3> positions;
        for (const auto &v : mesh.vertices)
            positions.push_back(v.pos);
        const BBox3D bounds(positions);
        const Vec3 tip{(bounds.x1 + bounds.x2)/2, (bounds.y1 + bounds.y2)/2, bounds.z1};
        for (auto &v : mesh.vertices)
            v.pos -= tip;

        for (int i = 0; i < 4; ++i) {
            QImage texture = ao.convertToFormat(QImage::Format_RGB32);
            QPainter tint(&texture);
            tint.setCompositionMode(QPainter::CompositionMode_Multiply);
            tint.fillRect(texture.rect(), Colors[i]);
            tint.end();
            mesh.materialID = ushort(assetManager.addMaterial(texture));
            for (Triangle &t : mesh.triangles)
                t.materialID = mesh.materialID;
            // 第一支复用导入时分配的 meshID，保持引擎的射线树索引同步。
            if (!i)
                stage->updateRuntimeMesh(source->meshID, mesh);
            int id = i ? stage->addRuntimeMesh(mesh) : source->meshID;
            darts[i] = new MeshActor(id, false, sprite());
            darts[i]->setObjectName(Ids[i]);
            darts[i]->setScale(sprite()->getScale());
            darts[i]->setRenderVisible(false);
        }
    }

    bool available(int i) const
    {
        bool held = false;
        return darts[i] && hits[i].number < 0 && m_world
            && m_world->evaluateLeaf("item." + Ids[i], &held) && held;
    }

    Phase phase() const
    {
        // 逃脱线刷卡后暗格已空，钥匙由五西剧情发放。
        return m_world && m_world->hasFact("event.study_cardscan.solved") ? Empty : saved;
    }

    void onRoomEntered(const QString &room) override
    {
        if (room == roomId() && displayed != phase())
            refreshWorldState();
    }

    void place(int i, Vec3 point, Vec3 tail = {0, -.1f, 1})
    {
        const Vec3 z = tail.normalized();
        const Vec3 x = Vec3{0, 1, 0}.cross(z).normalized();
        point.y += Offset;
        darts[i]->setTransform({point * sprite()->getScale(), Mat3(x, z.cross(x), z)});
        darts[i]->setRenderVisible(true);
    }

    void recall()
    {
        if (phase() != Playing)
            return;
        hits = {};
        for (auto *dart : darts)
            if (dart)
                dart->setRenderVisible(false);
    }

    void land(int i, Vec3 point, bool onPlane, Vec3 tail = {0, -.1f, 1})
    {
        const int n = onPlane ? sector(point) : 0;
        // 已占用的扇区不接受第二支，退回手中。
        if (n && std::any_of(hits.begin(), hits.end(), [n](const Hit &h){ return h.number == n; })) {
            darts[i]->setRenderVisible(false);
            return;
        }
        hits[i] = {n, point};
        place(i, point, tail);
        if (!correct(hits))
            return;
        saved = Solved;
        for (const auto &id : Ids)
            emit itemConsumed(id);
        emit eventPublished("dartboard.solved");
        emit noticeRequested(QStringLiteral("答案正确。"));
    }

    void advance()
    {
        if (phase() == Solved) {
            saved = Open;
            refreshWorldState();
            emit eventPublished("dartboard.revealed");
        } else if (phase() == Open) {
            saved = Empty;
            refreshWorldState();
            emit closeViewRequested();
            emit itemGranted("key_8");
            emit noticeRequested(QStringLiteral("得到“8号钥匙”。"));
        }
    }

    void applyWorldAppearance(MeshActor *) override
    {
        displayed = phase();
        setWorldTexture(boardImage(displayed));
        for (int i = 0; i < 4; ++i) {
            if (!darts[i])
                continue;
            if (saved == Playing || hits[i].number <= 0) {
                darts[i]->setRenderVisible(false);
                continue;
            }
            Vec3 point = hits[i].point;
            if (displayed >= Open)
                point.y -= 2 * Offset;
            place(i, point);
        }
    }

    QJsonObject saveState() const override
    {
        // 未解开时，投出的飞镖仍归背包，退出或读档即收回。
        QJsonArray points;
        // 存档固定用初版盘面的局部坐标，调整显示尺寸后旧落点仍在原扇区。
        if (saved != Playing)
            for (const Hit &h : hits)
                points.append(QJsonArray{double(h.point.x) / BoardScale, double(h.point.y) / BoardScale});
        return {{"phase", int(saved)}, {"points", points}};
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        const int value = state.value("phase").toInt(state.isEmpty() ? Playing : -1);
        const QJsonArray points = state.value("points").toArray();
        Hits restored{};
        bool valid = value >= Playing && value <= Empty && points.size() == (value ? 4 : 0);
        for (int i = 0; valid && i < points.size(); ++i) {
            const auto p = points[i].toArray();
            valid = p.size() == 2 && p[0].isDouble() && p[1].isDouble();
            if (valid) {
                Vec3 v{float(p[0].toDouble() * BoardScale), float(p[1].toDouble() * BoardScale), 0};
                restored[i] = {sector(v), v};
            }
        }
        if (!valid || (value && !correct(restored))) {
            if (error)
                *error = QStringLiteral("飞镖盘存档无效。");
            return false;
        }
        saved = Phase(value);
        hits = restored;
        return true;
    }

    Stage3D *stage = nullptr;
    Hits hits{};
private:
    QDir assets;
    std::array<MeshActor *, 4> darts{};
    Phase saved = Playing;
    Phase displayed = Playing;
};


// 投掷时沿用场景的准星和鼠标捕获，独立相机只改变朝向，不推进玩家物理。
class DartView final : public PuzzleView
{
public:
    DartView(Dartboard &p, QWidget *parent)
        : PuzzleView(parent), board(p), stage(p.stage)
    {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        auto *layout = new QGridLayout(this);
        layout->setContentsMargins(20, 20, 20, 20);
        auto button = [this, layout](const QString &text, int row, int col) {
            auto *b = new QToolButton(this);
            b->setText(text);
            b->setFixedSize(96, 54);
            b->setStyleSheet("QToolButton { background: rgba(0,0,0,155); color:white;"
                             "border: 1px solid #aaa; border-radius: 12px; font-size:18px; }"
                             "QToolButton:pressed { background: #555; }");
            layout->addWidget(b, row, col);
            return b;
        };
        layout->setRowStretch(1, 1);
        layout->setColumnStretch(1, 1);
        connect(button(QStringLiteral("退出"), 0, 2), &QToolButton::clicked,
                this, &OverlayContent::closeRequested);
        recallButton = button(QStringLiteral("收回"), 2, 0);
        throwButton = button(QStringLiteral("投掷"), 2, 2);
        connect(recallButton, &QToolButton::clicked, this, [this] {
            board.recall();
            ready();
        });
        connect(throwButton, &QToolButton::clicked, this, &DartView::throwDart);
#endif
    }

    QWidget *appearanceWidget() const override { return nullptr; }
    bool blocksSidebar() const override { return true; }
    bool usesMouseLook() const override { return board.phase() == Playing; }

    void overlayActivated() override
    {
        previous = stage->activeCam;
        camera = new Camera(previous->camInfo, stage->root);
        camera->camInfo.flashlightRange = 0;
        stage->activeCam = camera;
        const auto t = board.sprite()->getGlobalTransform();
        axes = t.rotation;
        center = t.translation + axes.row(1) * (Offset * scale());
        if (usesMouseLook()) {
            // 站在两张桌子之间，眼高以投掷线下方的实际地板为准。
            Vec3 eye{4800.f, center.y, center.z};
            const auto floor = stage->raytestStatic({eye, {0, 1, 0}});
            if (floor.hit)
                eye.y = floor.pos.y - PlayerController::EyeHeight;
            camera->setTransform(lookAtTransform(eye, center));
            stage->reticleVisible = true;
        } else {
            frameBoard();
        }
        camera->updatePosition(camera->getTransform());
        ready();
    }

    void overlayDeactivated() override
    {
        stage->activeCam = previous;
        delete camera;
        camera = nullptr;
        board.recall();
    }

    void stepMouseLook(PlayerController &player) override
    {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        player.addLookDelta(lookDelta.x(), lookDelta.y());
        lookDelta = {};
#endif
        player.stepLook(camera);
        if (flying)
            stepFlight();
        else
            holdDart();
    }

    bool handleContentKey(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_R && usesMouseLook()) {
            board.recall();
            ready();
            return true;
        }
        if (e->key() == Qt::Key_F && !e->isAutoRepeat() && !usesMouseLook()) {
            interact();
            return true;
        }
        return PuzzleView::handleContentKey(e);
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton || flying)
            return;
        if (!usesMouseLook()) {
            const auto p = target(e->position());
            if ((board.phase() == Solved && std::hypot(p.x, p.y) < 151 * Unit)
                || (board.phase() == Open && std::abs(p.x) < 46*Unit && std::abs(p.y - 41*Unit) < 29*Unit))
                interact();
        } else {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
            lastAim = (e->position() * .3).toPoint();
#else
            throwDart();
#endif
        }
    }

#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (usesMouseLook() && !flying && (e->buttons() & Qt::LeftButton)) {
            const QPoint aim = (e->position() * .3).toPoint();
            lookDelta += aim - lastAim;
            lastAim = aim;
        }
    }
#endif

    void paintEvent(QPaintEvent *) override;

private:
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    QToolButton *recallButton, *throwButton;
    QPoint lastAim, lookDelta;
#endif
    void throwDart()
    {
        if (flying || !usesMouseLook() || current < 0)
            return;
        // 按下瞬间锁定准星射线。之后转头只改变观察方向。
        const auto &c = camera->camInfo;
        const Vec3 direction = (c.frame.axisZ * axes.transpose()).normalized();
        origin = local(c.pos) + direction * ReleaseDistance;
        velocity = direction * ThrowSpeed;
        elapsed = 0;
        flying = true;
        clock.start();
    }

    float scale() const { return board.sprite()->getScale(); }
    Vec3 world(Vec3 p) const { return center + (p * scale()) * axes; }
    Vec3 local(Vec3 p) const { return ((p - center) * axes.transpose()) / scale(); }

    void holdDart()
    {
        if (current < 0)
            return;
        const Transform &t = camera->getTransform();
        const Mat3 view = t.rotation * axes.transpose();
        board.place(current, local(t.translation) + Vec3{3.4f, 3.f, 7.f} * view,
                    Vec3{.4f, .4f, -1.f} * view);
    }

    void frameBoard()
    {
        // 解开后切回近景，方便查看日期和拾取钥匙。
        stage->reticleVisible = false;
        const bool open = board.phase() >= Open;
        eyeY = (open ? -3.f : -1.f) * BoardScale;
        camera->camInfo.focalLength = open ? 4.65f : 5.4f;
        camera->setTransform({world({0, eyeY, Distance}),
                              Mat3(axes.row(0), -axes.row(1), -axes.row(2))});
    }

    QRectF viewport() const
    {
        const auto &c = camera->camInfo;
        const QSize s = QSize(c.width, c.height).scaled(size(), Qt::KeepAspectRatio);
        return QRectF((width() - s.width())/2, (height() - s.height())/2, s.width(), s.height());
    }

    Vec3 target(QPointF pos) const
    {
        const auto &c = camera->camInfo;
        const QRectF v = viewport();
        const QPointF d = pos - v.center();
        const float k = Distance / c.focalLength;
        return {float(d.x()/v.width()) * c.screenSize.x * k,
                eyeY - float(d.y()/v.height()) * c.screenSize.y * k, 0};
    }

    void interact()
    {
        board.advance();
        if (board.phase() == Open)
            frameBoard();
        update();
    }

    void ready()
    {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        recallButton->setVisible(usesMouseLook());
        throwButton->setVisible(usesMouseLook());
#endif
        flying = false;
        current = -1;
        if (usesMouseLook()) {
            for (int i = 0; i < 4; ++i) {
                if (board.available(i)) {
                    current = i;
                    break;
                }
            }
            holdDart();
        }
        update();
    }

    void stepFlight()
    {
        constexpr float timeout = 3.f;
        const float end = std::min(timeout, clock.elapsed() / 1000.f);
        auto position = [this](float t) { return origin + velocity*t + Gravity*(.5f*t*t); };
        // 每段比较盘面与静态几何体，偏离盘面后仍然能打中桌子、墙或地板。
        while (elapsed < end) {
            // 第一段从眼睛扫到出手位置，防止飞镖跳过近处的障碍物。
            const Vec3 a = elapsed == 0 ? local(camera->camInfo.pos) : position(elapsed);
            elapsed = std::min(elapsed + 1.f/90, end);
            const Vec3 b = position(elapsed);
            const Vec3 dir = (b - a).normalized();
            const auto hit = stage->raytestStatic({world(a), dir * axes});
            const float distance = hit.dis / scale();
            if (a.z > 0 && b.z <= 0) {
                const float toBoard = -a.z / dir.z;
                const Vec3 p = a + dir * toBoard;
                if ((!hit.hit || toBoard <= distance) && std::hypot(p.x, p.y) <= 151 * Unit) {
                    board.land(current, p, true);
                    if (!usesMouseLook())
                        frameBoard();
                    ready();
                    return;
                }
            }
            if (hit.hit && distance <= (b - a).len()) {
                board.land(current, a + dir * distance, false, -dir);
                ready();
                return;
            }
        }
        if (end >= timeout) {
            // 射出房间的镖记作脱靶，仍可用 R 收回。
            board.land(current, position(end), false, -velocity);
            ready();
        } else {
            board.place(current, position(end), -(velocity + Gravity*end));
        }
    }

    Dartboard &board;
    Stage3D *stage;
    Camera *camera = nullptr;
    Camera *previous = nullptr;
    QElapsedTimer clock;
    Vec3 center, origin, velocity;
    Mat3 axes;
    int current = -1;
    bool flying = false;
    float eyeY = 0, elapsed = 0;
};

void DartView::paintEvent(QPaintEvent *)
{
    if (!camera)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF v = viewport();
    const qreal u = v.height() / 680.;
    const auto phase = board.phase();
    QFont font = this->font();
    font.setPixelSize(std::max(12, qRound(17*u)));
    font.setBold(true);
    p.setFont(font);
    QString hint;
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    const QString action = QStringLiteral("点击");
#else
    const QString action = QStringLiteral("[F] ");
#endif
    if (phase == Solved)
        hint = action + QStringLiteral("拉开飞镖盘");
    else if (phase == Open)
        hint = action + QStringLiteral("取走钥匙");
    else if (phase == Playing) {
        int thrown = 0;
        for (int i = 0; i < 4; ++i) {
            const Hit &hit = board.hits[i];
            const bool used = hit.number >= 0;
            thrown += used;
            const QPointF c(v.center().x() + (i - 1.5)*50*u, v.top() + 34*u);
            p.setPen(QPen(current == i ? Qt::white : QColor(0,0,0,120), 2*u));
            p.setBrush(used || board.available(i) ? Colors[i] : QColor(40,40,40,160));
            p.drawEllipse(c, 17*u, 17*u);
            if (used) {
                p.setPen(Qt::black);
                p.drawText(QRectF(c.x()-18*u, c.y()-18*u, 36*u, 36*u), Qt::AlignCenter,
                           hit.number ? QString::number(hit.number) : QStringLiteral("×"));
            }
        }
        if (current < 0 && !thrown)
            hint = QStringLiteral("还没有找到飞镖。");
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        else
            hint = current < 0 ? QStringLiteral("点击收回飞镖") : QStringLiteral("滑动瞄准");
#else
        else if (current < 0)
            hint = QStringLiteral("[R] 收回飞镖");
        else
            hint = QStringLiteral("[左键] 投掷    [R] 收回");
#endif
    }
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM)
    hint += hint.isEmpty() ? QStringLiteral("[Esc] 退出") : QStringLiteral("    [Esc] 退出");
#endif
    if (hint.isEmpty())
        return;
    const qreal w = p.fontMetrics().horizontalAdvance(hint) + 38*u;
    const QRectF bar(v.center().x()-w/2, v.bottom()-57*u, w, 40*u);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0,0,0,175));
    p.drawRoundedRect(bar, 8*u, 8*u);
    p.setPen(Qt::white);
    p.drawText(bar, Qt::AlignCenter, hint);
}

PuzzleView *Dartboard::createView(QWidget *parent)
{
    return stage && stage->activeCam ? new DartView(*this, parent) : nullptr;
}
} // namespace

QImage initialDartboardImage()
{
    return boardImage(Playing);
}

Puzzle *createDartboardPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new Dartboard(def, sprite);
}
