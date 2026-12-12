#include "mainwindow.h"
#include "texturestreamer.h"
#include "./ui_mainwindow.h"

#include "albumview.h"
#include "debugoverlayinfo.h"
#include "dev/devhooks.h"
#include "dialoguepanel.h"
#include "door.h"
#include "doorsystem.h"
#include "elevatorsystem.h"
#include "itemicons.h"
#include "itemui.h"
#include "castview.h"
#include "map/mapview.h"
#include "notesview.h"
#include "optionsui.h"
#include "overlayui.h"
#include "puzzle/views/keypad/keypadpuzzle.h"
#include "titleview.h"
#include "puzzle.h"
#include "puzzleui.h"
#include "room.h"
#include "roommanifest.h"
#include "savecontroller.h"
#include "savegame.h"
#include "saveslot.h"
#include "savetimeline.h"
#include "storydirector.h"
#include "storyui.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGraphicsDropShadowEffect>
#include <QCursor>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStackedWidget>
#include <QToolButton>
#include <QMouseEvent>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

const QList<InteractTarget> &emptyInteractTargets()
{
    static const QList<InteractTarget> empty;
    return empty;
}

// 帧率上限 → QTimer 间隔；0 表示不限（事件循环能跑多快跑多快）。
int fpsIntervalMs(int limit)
{
    return limit <= 0 ? 0 : qMax(1, 1000 / limit);
}

QString resolveAssetPath(const QString &rel)
{    const QFileInfo direct(rel);
    if (direct.isAbsolute() && direct.exists())
        return direct.absoluteFilePath();

    // macOS bundle 的二进制在 Contents/MacOS，再外面才是 .app 和 build/，
    // 仓库根的 assets/ 要比 Windows 的 exe 多向上两级。
    QStringList bases;
    QDir dir(QCoreApplication::applicationDirPath());
    bases << dir.absolutePath();
    for (int i = 0; i < 6 && dir.cdUp(); ++i)
        bases << dir.absolutePath();
    bases << QDir::currentPath();

    for (const QString &base : bases) {
        const QFileInfo fi(QDir(base).filePath(rel));
        if (fi.exists())
            return fi.absoluteFilePath();
    }
    return {};
}

// 新游戏出生点：世界坐标（Y 向下）。eye 在 feet 上方 EyeHeight，
// 朝向直接取 F3 叠层里的 forward 向量。
const Vec3 kNewGameFeet{-745.94f, -170.32f, -1057.16f};
const Vec3 kNewGameForward{-0.750f, 0.615f, 0.245f};

Transform newGameSpawnTransform()
{
    const Vec3 eye = kNewGameFeet + Vec3{0.0f, -PlayerController::EyeHeight, 0.0f};
    return lookAtTransform(eye, eye + kNewGameForward * 1000.0f);
}

// 准星交互：hotspot 是一个以 center 为中心、halfSize 为半边的 OBB。
bool rayOBB(const Ray &ray, const Transform &global, const Vec3 &half, float &dis)
{
    const Transform inv = global.inverseTransform();
    const Vec3 o = inv.translation + ray.point * inv.rotation;
    const Vec3 d = ray.direction * inv.rotation;

    const float p[3] = {o.x, o.y, o.z};
    const float v[3] = {d.x, d.y, d.z};
    const float h[3] = {half.x, half.y, half.z};

    float tmin = -1e30f;
    float tmax = 1e30f;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(v[i]) < 1e-6f) {
            if (p[i] < -h[i] || p[i] > h[i])
                return false;
        } else {
            float t1 = (-h[i] - p[i]) / v[i];
            float t2 = (h[i] - p[i]) / v[i];
            if (t1 > t2)
                std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax)
                return false;
        }
    }
    if (tmax < 0.0f)
        return false;
    dis = tmin >= 0.0f ? tmin : tmax;
    return true;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    ui->centralwidget->setStyleSheet(QStringLiteral("QWidget#centralwidget { background-color: #000000; }"));
    // 游戏页的鼠标捕获要吞掉所有 widget 的移动事件（再拨回画面中心）。
    qApp->installEventFilter(this);

    // 外层容器负责在窗口比例不匹配时把黑边留在最外面，
    // 保证内部「顶栏 + 3D 画面(3:2) + 右侧道具栏」严丝合缝紧密排列。
    class AspectFrameHost : public QWidget
    {
    public:
        AspectFrameHost(QWidget *content, int topBarH, int sidebarW, qreal stageAspect, QWidget *parent)
            : QWidget(parent)
            , m_content(content)
            , m_topBarH(topBarH)
            , m_sidebarW(sidebarW)
            , m_stageAspect(stageAspect)
        {
            setObjectName(QStringLiteral("aspectFrameHost"));
            setAttribute(Qt::WA_StyledBackground, true);
            setStyleSheet(QStringLiteral("QWidget#aspectFrameHost { background-color: #000000; }"));
            m_content->setParent(this);
        }

    protected:
        void resizeEvent(QResizeEvent *) override
        {
            const int availW = std::max(1, width() - m_sidebarW);
            const int availH = std::max(1, height() - m_topBarH);
            int stageH = std::min(availH, int(std::floor(availW / m_stageAspect)));
            stageH = std::max(1, stageH);
            const int stageW = std::min(availW, int(std::round(stageH * m_stageAspect)));
            const int contentW = stageW + m_sidebarW;
            const int contentH = stageH + m_topBarH;
            const int x = (width() - contentW) / 2;
            const int y = (height() - contentH) / 2;
            m_content->setGeometry(x, y, contentW, contentH);
        }

    private:
        QWidget *m_content = nullptr;
        int m_topBarH = 60;
        int m_sidebarW = 216;
        qreal m_stageAspect = 1.5;
    };

    rootStack = new QStackedWidget(ui->centralwidget);
    auto *frameContent = new QWidget(rootStack);
    auto *mainRow = new QHBoxLayout(frameContent);
    mainRow->setContentsMargins(0, 0, 0, 0);
    mainRow->setSpacing(0);

    auto *leftContainer = new QWidget(frameContent);
    auto *leftCol = new QVBoxLayout(leftContainer);
    leftCol->setContentsMargins(0, 0, 0, 0);
    leftCol->setSpacing(0);

    topBar = new QWidget(leftContainer);
    topBar->setObjectName(QStringLiteral("topBar"));
    topBar->setAttribute(Qt::WA_StyledBackground, true);
    topBar->setFixedHeight(60);
    topBar->setStyleSheet(
        "QWidget#topBar { background-color: #09090b; border-bottom: 1px solid #24242a; }");
    auto *topBarGrid = new QGridLayout(topBar);
    topBarGrid->setContentsMargins(18, 0, 18, 0);
    topBarGrid->setSpacing(0);

    roomLabel = new QLabel(topBar);
    roomLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    roomLabel->setStyleSheet(
        "color: #f3f3f5; font-size: 20px; font-weight: 600; background: transparent;");
    topBarGrid->addWidget(roomLabel, 0, 0, Qt::AlignVCenter | Qt::AlignLeft);

    auto *topActionsWidget = new QWidget(topBar);
    topActionsWidget->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *topActionsLayout = new QHBoxLayout(topActionsWidget);
    topActionsLayout->setContentsMargins(0, 0, 0, 0);
    topActionsLayout->setSpacing(22);
    topBarGrid->addWidget(topActionsWidget, 0, 0, Qt::AlignCenter);
    topActions = topActionsWidget;

    leftCol->addWidget(topBar, 0);

    stage = new Stage3D(leftContainer);
    leftCol->addWidget(stage, 1);

    mainRow->addWidget(leftContainer, 1);

    sidebar = new GameSidebar(frameContent);
    mainRow->addWidget(sidebar, 0);

    rootStack->addWidget(frameContent);

    auto *centralLayout = new QVBoxLayout(ui->centralwidget);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    auto *host = new AspectFrameHost(rootStack, 60, sidebar->width(), 1.5, ui->centralwidget);
    centralLayout->addWidget(host, 1);
    connect(sidebar, &GameSidebar::pageRequested,
            this, &MainWindow::selectInventoryPage);
    connect(sidebar, &GameSidebar::slotActivated, this, [this](int localIndex) {
        const int index = inventoryPage * GameSidebar::SlotsPerPage + localIndex;
        if (index >= 0 && index < inventory.size()) {
            inventoryIndex = index;
            refreshInventoryUi();
            refreshHoveredPrompt();
        }
    });

    auto *hud = new QGridLayout(stage);
    hud->setContentsMargins(16, 10, 16, 10);
    hud->setSpacing(0);

    class TopIconButton : public QToolButton
    {
    public:
        enum class Kind { Album, Camera, Notes, Options };

        TopIconButton(Kind kind, const QString &tip, QWidget *parent)
            : QToolButton(parent), m_kind(kind)
        {
            setToolTip(tip);
            setFixedSize(56, 44);
            setCursor(Qt::PointingHandCursor);
            setFocusPolicy(Qt::NoFocus);
            setAttribute(Qt::WA_Hover, true);
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing, true);

            const bool hovered = underMouse();
            const bool pressed = isDown();
            const QColor fg = pressed ? QColor(200, 200, 200)
                            : hovered ? QColor(255, 255, 255)
                                      : QColor(232, 232, 236);
            const QColor bg(18, 18, 22);

            if (hovered) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, 28));
                p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 7, 7);
            }

            const QRectF r = rect().adjusted(7, 4, -7, -4);
            if (m_kind == Kind::Album) {
                // 白色圆角相框 + 内部山峰与小太阳。
                p.setPen(QPen(fg, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(bg);
                p.drawRoundedRect(r.adjusted(2, 2, -2, -2), 5, 5);

                p.setPen(Qt::NoPen);
                p.setBrush(fg);
                p.drawEllipse(QPointF(r.left() + r.width() * 0.30,
                                      r.top() + r.height() * 0.34),
                              3.2, 3.2);
                QPolygonF mountain;
                mountain << QPointF(r.left() + 5, r.bottom() - 4)
                         << QPointF(r.left() + r.width() * 0.38, r.top() + r.height() * 0.50)
                         << QPointF(r.left() + r.width() * 0.56, r.top() + r.height() * 0.68)
                         << QPointF(r.left() + r.width() * 0.72, r.top() + r.height() * 0.38)
                         << QPointF(r.right() - 5, r.bottom() - 4);
                p.drawPolygon(mountain);
            } else if (m_kind == Kind::Camera) {
                // 白色实心相机机身 + 顶部梯形凸起 + 中间镜头圆环。
                p.setPen(Qt::NoPen);
                p.setBrush(fg);
                const QRectF body(r.left() + 1, r.top() + 7,
                                  r.width() - 2, r.height() - 9);
                p.drawRoundedRect(body, 5, 5);

                QPolygonF top;
                top << QPointF(body.center().x() - 9, body.top() + 1)
                    << QPointF(body.center().x() - 6, r.top() + 1)
                    << QPointF(body.center().x() + 6, r.top() + 1)
                    << QPointF(body.center().x() + 9, body.top() + 1);
                p.drawPolygon(top);

                const QPointF c(body.center().x(), body.center().y() + 0.5);
                p.setBrush(bg);
                p.drawEllipse(c, 7.5, 7.5);
                p.setBrush(fg);
                p.drawEllipse(c, 4.2, 4.2);
            } else if (m_kind == Kind::Notes) {
                // 白色描边便签：右上折角 + 三条横线。
                const QRectF page = r.adjusted(5, 1, -5, -1);
                p.setPen(QPen(fg, 2.6, Qt::SolidLine, Qt::RoundCap,
                              Qt::RoundJoin));
                p.setBrush(bg);
                p.drawRoundedRect(page, 4, 4);

                p.setPen(Qt::NoPen);
                p.setBrush(fg);
                QPolygonF fold;
                fold << QPointF(page.right() - 8, page.top() + 1)
                     << QPointF(page.right() - 1, page.top() + 8)
                     << QPointF(page.right() - 8, page.top() + 8);
                p.drawPolygon(fold);

                p.setPen(QPen(fg, 2.2, Qt::SolidLine, Qt::RoundCap));
                for (int i = 0; i < 3; ++i) {
                    const qreal y = page.top() + page.height() * (0.38 + 0.19 * i);
                    p.drawLine(QPointF(page.left() + 6, y),
                               QPointF(page.right() - 6, y));
                }
            } else {
                // 白色实心圆角框 + 内部列表横线（选项菜单），与另外两个图标同宽。
                p.setPen(Qt::NoPen);
                p.setBrush(fg);
                const QRectF box = r.adjusted(1, 2, -1, -2);
                p.drawRoundedRect(box, 6, 6);

                p.setPen(QPen(bg, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                const QRectF inner = box.adjusted(6, 5, -6, -5);
                p.drawLine(inner.topLeft(), inner.bottomLeft());
                p.drawLine(inner.topRight(), inner.bottomRight());
                p.drawLine(inner.topLeft(), inner.topRight());
                p.drawLine(QPointF(inner.left() + 3, inner.top() + inner.height() * 0.36),
                           QPointF(inner.right() - 3, inner.top() + inner.height() * 0.36));
                p.drawLine(QPointF(inner.left() + 3, inner.top() + inner.height() * 0.68),
                           QPointF(inner.right() - 3, inner.top() + inner.height() * 0.68));
            }

            // 右下角快捷键角标：鼠标捕获时 HUD 只能靠键盘操作。
            // 会压在白色图标上，用 8 向偏移的黑字做描边（路径描边会
            // 把 11px 字形的笔画整个吃掉，所以不适用）。
            QFont hintFont = p.font();
            hintFont.setFamily(QStringLiteral("Microsoft YaHei"));
            hintFont.setPixelSize(m_kind == Kind::Options ? 10 : 12);
            hintFont.setBold(true);
            p.setFont(hintFont);
            const QString hint =
                m_kind == Kind::Album ? QStringLiteral("1")
              : m_kind == Kind::Camera ? QStringLiteral("2")
              : m_kind == Kind::Notes ? QStringLiteral("3")
                                      : QStringLiteral("Esc");
            const QFontMetricsF hintMetrics(hintFont);
            const QPointF hintPos(
                width() - hintMetrics.horizontalAdvance(hint) - 1.5,
                height() - 1.5);
            p.setPen(QColor(0, 0, 0, 230));
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (dx != 0 || dy != 0)
                        p.drawText(hintPos + QPointF(dx, dy), hint);
                }
            }
            p.setPen(hovered ? QColor(255, 255, 255)
                             : QColor(228, 228, 236));
            p.drawText(hintPos, hint);
        }

    private:
        Kind m_kind;
    };

    auto addTopBtn = [&](TopIconButton::Kind kind, const QString &tip, auto handler) {
        auto *btn = new TopIconButton(kind, tip, topActionsWidget);
        connect(btn, &QToolButton::clicked, this, handler);
        topActionsLayout->addWidget(btn);
    };
    addTopBtn(TopIconButton::Kind::Album, QStringLiteral("相册（1）"), [this] {
        openAlbum();
    });
    addTopBtn(TopIconButton::Kind::Camera, QStringLiteral("拍照（2）"), [this] {
        takePhoto();
    });
    addTopBtn(TopIconButton::Kind::Notes, QStringLiteral("笔记（3）"), [this] {
        openNotes();
    });
    addTopBtn(TopIconButton::Kind::Options, QStringLiteral("选项（Esc）"), [this] {
        openOptionsMenu();
    });

    hud->setRowStretch(1, 1);

    dialogueBar = new DialogueBar(stage);
    hud->addWidget(dialogueBar, 2, 0);

    debugOverlay = new DebugOverlay(stage);
    hud->addWidget(debugOverlay, 1, 0, Qt::AlignTop | Qt::AlignLeft);

    // 全屏内容不放进带边距的 HUD 布局：直接覆盖整个 Stage3D，显示时置顶。
    stageOverlay = new StageOverlay(stage);
    stageOverlay->setGeometry(stage->rect());
    stage->installEventFilter(this);
    stageOverlay->hide();

    // 第二层只给相册/笔记用，只允许叠在机关全屏之上。
    metaOverlay = new StageOverlay(stage);
    metaOverlay->setGeometry(stage->rect());
    metaOverlay->hide();
    connect(metaOverlay, &StageOverlay::closeRequested,
            this, &MainWindow::closeMetaOverlay);

    itemDetailView = new ItemDetailView();
    connect(itemDetailView, &OverlayContent::closeRequested,
            this, &MainWindow::closeItemDetail);
    connect(itemDetailView, &ItemDetailView::combineRequested,
            this, &MainWindow::combineItem);
    itemViewContext.selectedItemId = [this] { return selectedItemId(); };
    itemViewContext.hasItem = [this](const QString &id) { return inventory.contains(id); };
    itemViewContext.itemName = [this](const QString &id) {
        const Item *item = itemDb.item(id);
        return item != nullptr ? item->name() : id;
    };
    itemViewContext.consumeItem = [this](const QString &id) { removeItem(id); };
    itemViewContext.grantItem = [this](const QString &id) { addItem(id); };
    itemViewContext.showNotice = [this](const QString &text, int ms) {
        showGameNotice(text, ms);
    };
    itemViewContext.publishEvent = [this](const QString &event) {
        if (roomManager != nullptr && !event.isEmpty())
            roomManager->events().publish(event);
    };
    itemViewContext.inventoryChanged = [this] { refreshInventoryUi(); };
    itemViewContext.closeView = [this] { closeItemDetail(); };
    itemDetailView->setContext(&itemViewContext);

    worldState.registerResolver(QStringLiteral("item"),
        [this](const QStringList &parts) {
            return parts.size() == 2 && inventory.contains(parts.at(1));
        });
    worldState.registerResolver(QStringLiteral("here"),
        [this](const QStringList &parts) {
            return parts.size() == 2 && currentRoom == parts.at(1);
        });
    connect(&mapState, &MapState::roomVisited, this, [this](const QString &roomId) {
        worldState.setFact(QStringLiteral("visited.") + roomId);
    });

    storyView = new StoryView(stage);
    const QString charaDir = resolveAssetPath("assets/chara");
    if (!charaDir.isEmpty()) {
        storyView->setPortraitDirectory(charaDir);
        storyView->setCgDirectory(QFileInfo(charaDir).dir().filePath(QStringLiteral("cg")));
    }
    storyView->hide();

    connect(stageOverlay, &StageOverlay::closeRequested, this, [this] {
        QWidget *content = stageOverlay->content();
        if (content == itemDetailView)
            closeItemDetail();
        else if (content == storyView)
            storyView->fastForward();
        else if (content == activePuzzleView)
            closePuzzle();
        else if (content == mapView)
            closeMap();
        else if (content == optionsOverlay)
            closeOptionsMenu();
    });

    resize(1200, 760);

    gameSettings = GameSettings::load();
    player.setLookSensitivity(float(gameSettings.mouseSensitivity));
    qDebug() << "settings: sensitivity" << gameSettings.mouseSensitivity
             << "fps limit" << gameSettings.fpsLimit;

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateFrame);
    timer->start(fpsIntervalMs(gameSettings.fpsLimit));

    CameraInfo info;
    info.focalLength = 4.0f;
    info.frame.axisX = {1, 0, 0};
    info.frame.axisY = {0, 1, 0};
    info.frame.axisZ = {0, 0, 1};
    info.width = 15;
    info.height = 10;
    info.screenSize = {8, 5.6, 0};
    camera = new Camera(info, stage->root);
    stage->activeCam = camera;

    if (!DevHooks::loadDebugScene(*this)) {
        const QString iconSample = resolveAssetPath("assets/images/silver_key.png");
        if (!iconSample.isEmpty())
            ItemIcons::setImageDirectory(QFileInfo(iconSample).absolutePath());

        const QString itemsPath = resolveAssetPath("assets/items.json");
        if (!itemsPath.isEmpty()) {
            QString itemError;
            if (!itemDb.load(itemsPath, &itemError))
                qWarning() << itemError;
        } else {
            qWarning() << "items.json not found";
        }

        const QString buildingPath = resolveAssetPath("assets/hotel/building.json");
        if (!buildingPath.isEmpty()) {
            roomManager = new RoomManager(stage);
            roomManager->setItemDatabase(&itemDb);
            roomManager->setWorldState(&worldState);
            roomManager->events().setObserver([this](const QString &event) {
                worldState.setFact(QStringLiteral("event.") + event);
            });
            worldState.registerResolver(QStringLiteral("floors"),
                [this](const QStringList &parts) {
                    return parts.size() == 2
                        && parts.at(1) == QStringLiteral("rotated")
                        && roomManager != nullptr && roomManager->floorsRotated();
                });
            worldState.registerResolver(QStringLiteral("placed"),
                [this](const QStringList &parts) {
                    // placed.<item>.<room>.<marker>：直接问机关槽位。
                    if (parts.size() != 4 || roomManager == nullptr)
                        return false;
                    for (Puzzle *puzzle : roomManager->puzzles()) {
                        if (puzzle->roomId() == parts.at(2)
                            && puzzle->markerId() == parts.at(3)) {
                            return puzzle->holdsItem(parts.at(1));
                        }
                    }
                    return false;
                });
            if (!roomManager->loadBuilding(buildingPath)) {
                qWarning() << "building load failed:" << buildingPath;
            } else {
                // 道具是封闭集合：拾取点和钥匙锁引用了不存在的 id 时直接告警。
                for (const PickupDef &pickup : roomManager->building().pickups) {
                    if (!itemDb.contains(pickup.item)) {
                        qWarning() << "pickup item missing from items.json:"
                                   << pickup.room << pickup.marker << pickup.item;
                    }
                }
                for (const LockDef &lock : roomManager->building().locks) {
                    if (lock.type == QStringLiteral("key") && !lock.id.isEmpty()
                        && !itemDb.contains(lock.id)) {
                        qWarning() << "lock key missing from items.json:"
                                   << lock.room << lock.marker << lock.id;
                    }
                }
            }
        } else {
            qWarning() << "building.json not found";
        }

        if (roomManager != nullptr) {
            elevatorSystem = new ElevatorSystem(roomManager, camera, this);
            connect(elevatorSystem, &ElevatorSystem::closePanelRequested,
                    this, &MainWindow::closePuzzle);
            connect(elevatorSystem, &ElevatorSystem::noticeRequested,
                    this, &MainWindow::showGameNotice);
            connect(elevatorSystem, &ElevatorSystem::arrivalTeleported, this,
                    [this](const Transform &world, const QString &destRoomId) {
                player.applyWorldTransform(stage, camera, world);
                setHoveredTarget(-1);
                if (!destRoomId.isEmpty()) {
                    currentRoom = destRoomId;
                    updateRoomUi();
                }
            });
            elevatorSystem->bindPuzzles();
            elevatorSystem->bindEvents();
            itemViewContext.dynamicCodes = &roomManager->dynamicCodes();
            if (sidebar != nullptr)
                sidebar->bindMiniMap(roomManager, camera, &mapState);

            // 转动魔方：站在被旋转的楼层上时，玩家跟着楼层一起转过去。
            roomManager->events().on(QStringLiteral("floors.rotated"), [this] {
                if (camera == nullptr || roomManager == nullptr)
                    return;
                Room *room = roomManager->room(currentRoom);
                if (room == nullptr
                    || !roomManager->levelRotates(room->def.cell[2])) {
                    return;
                }
                const Transform world = camera->getGlobalTransform()
                    * roomManager->floorsRotationWorldDelta();
                player.applyWorldTransform(stage, camera, world);
                setHoveredTarget(-1);
                updateRoomUi();
            });
        }

        StoryDirector::Context storyCtx;
        storyCtx.roomManager = roomManager;
        storyCtx.storyView = storyView;
        storyCtx.stageOverlay = stageOverlay;
        storyCtx.world = &worldState;
        storyCtx.currentRoom = [this] { return currentRoom; };
        storyCtx.showStoryOverlay = [this](StoryView *view) { showOverlay(view); };
        storyCtx.hideStoryOverlay = [this](StoryView *view) { hideOverlay(view); };
        storyCtx.showNotice = [this](const QString &text, int ms) { showGameNotice(text, ms); };
        storyCtx.itemName = [this](const QString &id) {
            const Item *item = itemDb.item(id);
            return item != nullptr ? item->name() : id;
        };
        storyCtx.grantItem = [this](const QString &id) { addItem(id); };
        storyCtx.teleportPlayer = [this](const Vec3 &pos, const std::optional<Vec3> &lookAt) {
            hasSavedStoryCamera = false;
            player.teleport(stage, camera, pos, lookAt);
            setHoveredTarget(-1);
            if (roomManager != nullptr) {
                if (Room *r = roomManager->roomAt(pos))
                    currentRoom = r->def.id;
                else
                    currentRoom.clear();
            }
            updateRoomUi();
        };
        storyCtx.setStoryCamera = [this](const Vec3 &pos, const Vec3 &lookAt) {
            if (camera == nullptr)
                return;
            if (!hasSavedStoryCamera) {
                savedStoryCamera = camera->getGlobalTransform();
                hasSavedStoryCamera = true;
            }
            player.teleport(stage, camera, pos, lookAt);
            setHoveredTarget(-1);
        };
        storyCtx.resetStoryCamera = [this]() {
            if (!hasSavedStoryCamera || camera == nullptr)
                return;
            hasSavedStoryCamera = false;
            player.applyWorldTransform(stage, camera, savedStoryCamera);
            setHoveredTarget(-1);
        };
        storyCtx.showCast = [this]() {
            if (castView == nullptr || rootStack == nullptr)
                return;
            rootStack->setCurrentWidget(castView);
            updateMouseCapture();
            castView->start();
        };
        storyCtx.returnToTitle = [this]() {
            if (rootStack != nullptr && titleView != nullptr)
                rootStack->setCurrentWidget(titleView);
            updateMouseCapture();
        };
        storyCtx.clearInventory = [this]() {
            qDebug() << "story clear inventory:" << inventory.size();
            inventory.clear();
            inventoryIndex = -1;
            inventoryPage = 0;
            activeItemId.clear();
            refreshInventoryUi();
        };
        storyCtx.playerEye = [this]() {
            return camera != nullptr ? camera->camInfo.pos : Vec3{};
        };
        storyCtx.gameActive = [this]() {
            return rootStack == nullptr
                || (rootStack->currentWidget() != titleView
                    && rootStack->currentWidget() != castView);
        };
        storyDirector = new StoryDirector(std::move(storyCtx), this);

        const QString storyFile = resolveAssetPath("assets/story/plots.json");
        if (!storyFile.isEmpty()) {
            storyDirector->loadCatalog(QFileInfo(storyFile).absolutePath());
            storyDirector->installTriggers();
        } else {
            qWarning() << "story data not found";
        }

        bindPuzzles();

        const Transform defaultCam = lookAtTransform({800.0f, -500.0f, -700.0f},
                                                     {-600.0f, -300.0f, 400.0f});
        camera->setTransform(defaultCam);
        camera->updatePosition(defaultCam);
    }

    if (roomManager != nullptr) {
        stage->updateFrame();
        roomManager->buildStaticCollisionBVHs();
        if (Room *r = roomManager->roomAt(camera->camInfo.pos))
            currentRoom = r->def.id;
        qDebug() << "current room:" << currentRoom;
    } else {
        stage->buildStaticBVH();
    }
    updateRoomUi();

    // 底部状态栏只曾用来放 fps 文本，现已由 F3 显示实际帧率。
    ui->statusbar->hide();

    saveController = new SaveController(*this);
    DevHooks::startup(*this);

    const QString cgDir = !charaDir.isEmpty()
        ? QFileInfo(charaDir).dir().filePath(QStringLiteral("cg")) : QString();
    titleView = new TitleView(cgDir, rootStack);
    rootStack->addWidget(titleView);
    const QString castFile = resolveAssetPath("assets/story/cast.txt");
    castView = new CastView(cgDir, castFile, rootStack);
    rootStack->addWidget(castView);
    connect(castView, &CastView::finished, this, [this] {
        if (titleView != nullptr)
            rootStack->setCurrentWidget(titleView);
        else
            rootStack->setCurrentIndex(0);
        updateMouseCapture();
    });
    connect(titleView, &TitleView::newGameRequested, this, [this] {
        enterGame(GameEntry::NewGame);
    });
    connect(titleView, &TitleView::timelineLoadRequested, this,
            [this](const QString &slotId, int nodeId) {
        QString error;
        if (!enterGame(GameEntry::Load, slotId, nodeId, &error)
            && titleView != nullptr) {
            titleView->showNotice(error.isEmpty() ? QStringLiteral("读取失败。")
                                                  : error);
        }
    });
    connect(titleView, &TitleView::timelineStorageChanged, this, [this] {
        MediaPool::sweepOrphans(livePhotoRefs());
    });

    const bool skipTitle = qEnvironmentVariableIsSet("PIG4_STORY")
        || qEnvironmentVariableIsSet("PIG4_OPEN_MAP")
        || qEnvironmentVariableIsSet("PIG4_OPEN_PUZZLE")
        || qEnvironmentVariableIsSet("PIG4_OPEN_ITEM")
        || qEnvironmentVariableIsSet("PIG4_LOAD")
        || qEnvironmentVariableIsSet("PIG4_SAVE")
        || qEnvironmentVariableIsSet("PIG4_SKIP_INTRO")
        || qEnvironmentVariableIsSet("PIG4_DUST2")
        || qEnvironmentVariableIsSet("PIG4_DEBUG_OVERLAY")
        || qEnvironmentVariableIsSet("PIG4_OPEN_TIMELINE")
        || qEnvironmentVariableIsSet("PIG4_TIMELINE_SAVE")
        || qEnvironmentVariableIsSet("PIG4_TIMELINE_LOAD")
        || qEnvironmentVariableIsSet("PIG4_OPEN_OPTIONS")
        || qEnvironmentVariableIsSet("PIG4_MOVE_PROBE")
        || qEnvironmentVariableIsSet("PIG4_SKIP_TITLE");

    if (skipTitle) {
        beginNewGame();
        rootStack->setCurrentIndex(0);
        QTimer::singleShot(0, this, [this] {
            if (storyDirector != nullptr)
                storyDirector->startIntro();
        });
    } else {
        rootStack->setCurrentWidget(titleView);
    }
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    textureStreamer.shutdown();
    delete saveController;
    saveController = nullptr;
    delete storyDirector;
    storyDirector = nullptr;
    delete elevatorSystem;
    elevatorSystem = nullptr;
    delete roomManager;
    roomManager = nullptr;
    delete ui;
}

namespace pig4_detail {
template<>
void MainWindowLayoutGuard<unsigned(sizeof(MainWindow))>::check() {}
}

bool MainWindow::raycastTarget(const InteractTarget &target, const Ray &ray, float &dis) const
{
    float best = 1e30f;
    bool hit = false;

    if (target.hotspot != nullptr) {
        float d = 0.0f;
        if (rayOBB(ray, target.hotspot->getGlobalTransform(),
                   target.hotspot->halfSize, d) && d < best) {
            best = d;
            hit = true;
        }
    }
    auto checkMeshActor = [&](MeshActor *actor) {
        if (actor == nullptr)
            return;
        const SceneRayHit r = stage->raytestMesh(actor, ray);
        if (!r.miss() && r.dis < best) {
            best = r.dis;
            hit = true;
        }
    };

    if (target.door != nullptr)
        target.door->forEach(checkMeshActor);
    checkMeshActor(target.sprite);
    for (MeshActor *actor : target.interactMeshes)
        checkMeshActor(actor);

    dis = best;
    return hit;
}

void MainWindow::setTargetHighlight(const InteractTarget &target, bool on)
{
    if (target.puzzle != nullptr && !target.puzzle->highlightsOnHover())
        return;

    auto apply = [&](GameObject *obj) {
        if (obj == nullptr)
            return;
        obj->forEach([&](MeshActor *actor) {
            if (on)
                actor->shaderConfigOverride |= ShaderConfig::Highlight;
            else
                actor->shaderConfigOverride &= ushort(~ShaderConfig::Highlight);
        });
    };
    apply(target.door);
    apply(target.sprite);
    for (MeshActor *actor : target.interactMeshes) {
        if (actor == nullptr)
            continue;
        if (on)
            actor->shaderConfigOverride |= ShaderConfig::Highlight;
        else
            actor->shaderConfigOverride &= ushort(~ShaderConfig::Highlight);
    }
}

void MainWindow::setHoveredTarget(int index)
{
    const QList<InteractTarget> &targets = roomManager != nullptr
        ? roomManager->interactables() : emptyInteractTargets();
    if (roomManager == nullptr || index < 0 || index >= targets.size())
        index = -1;

    if (index != hoveredTarget) {
        if (roomManager != nullptr && hoveredTarget >= 0
            && hoveredTarget < targets.size()) {
            setTargetHighlight(targets[hoveredTarget], false);
        }
        hoveredTarget = index;
        if (hoveredTarget >= 0) {
            setTargetHighlight(targets[hoveredTarget], true);
            qDebug() << "interact hover:" << targets[hoveredTarget].id;
        }
    }
    refreshHoveredPrompt();
}

void MainWindow::refreshHoveredPrompt()
{
    if (stage == nullptr)
        return;

    const QList<InteractTarget> &targets = roomManager != nullptr
        ? roomManager->interactables() : emptyInteractTargets();
    if (hoveredTarget < 0 || hoveredTarget >= targets.size()) {
        stage->interactionPrompt.clear();
        stage->interactionHover = false;
        return;
    }

    const InteractTarget &target = targets[hoveredTarget];
    QString prompt;
    if (target.puzzle != nullptr) {
        const QString text = target.puzzle->promptText(selectedItemId());
        if (text.isEmpty()) {
            stage->interactionPrompt.clear();
            stage->interactionHover = true;
            return;
        }
        prompt = QStringLiteral("[F] ") + text;
    } else if (target.door != nullptr && roomManager != nullptr
               && roomManager->doorSystem() != nullptr) {
        prompt = roomManager->doorSystem()->query(
            target.door, selectedItemId(), currentRoom).prompt;
    } else if (target.room != nullptr
               && target.room->def.id == QLatin1String("room_pool")
               && target.id == QLatin1String("water")
               && selectedItemId() == QLatin1String("paper")) {
        prompt = QStringLiteral("[F] 将纸团浸入池水");
    } else if (!target.prompt.isEmpty()) {
        // 显式配置的提示优先于通用文案：同一个目标可以既配 interactions
        // 提示、又配 pickups 拾取（例如枕头 —— “[F] 翻开枕头”）。
        prompt = QStringLiteral("[F] ") + target.prompt;
    } else if (!target.pickupItem.isEmpty()) {
        const Item *item = itemDb.item(target.pickupItem);
        prompt = QStringLiteral("[F] 拾取 ")
               + (item != nullptr ? item->name() : target.pickupItem);
    } else if (!target.id.isEmpty()) {
        prompt = QStringLiteral("[F] 查看 ") + target.id;
    } else {
        prompt = QStringLiteral("[F] 交互");
    }

    stage->interactionPrompt = prompt;
    stage->interactionHover = true;
}

void MainWindow::updateInteraction()
{
    if (stage == nullptr || camera == nullptr)
        return;
    if (roomManager == nullptr) {
        setHoveredTarget(-1);
        return;
    }

    const QList<InteractTarget> &targets = roomManager->interactables();
    const int cw = camera->camInfo.width * tileSize;
    const int ch = camera->camInfo.height * tileSize;
    const Ray ray = camera->pixelToRay(cw / 2, ch / 2);

    const StaticRayHit staticHit = stage->raytestStatic(ray);
    float bestDis = staticHit.hit ? staticHit.dis : 1e30f;
    constexpr float maxInteractDis = 900.0f;
    constexpr float surfaceTolerance = 0.2f;

    int best = -1;
    for (int i = 0; i < targets.size(); ++i) {
        if (targets[i].collected)
            continue;
        if (!targetAvailable(targets[i]))
            continue;
        if (targets[i].puzzle != nullptr && !targets[i].puzzle->targetable())
            continue;
        float dis = 0.0f;
        if (raycastTarget(targets[i], ray, dis) && dis <= maxInteractDis
            && dis <= bestDis + surfaceTolerance) {
            bestDis = std::min(bestDis, dis);
            best = i;
        }
    }

    setHoveredTarget(best);
}

bool MainWindow::targetAvailable(const InteractTarget &target) const
{
    if (target.room == nullptr)
        return true;
    const QString &room = target.room->def.id;
    // 原版隐藏物品：日记第 2 页 -> 302 枕头下的金币；第 10 页 -> 401 衣服里的钥匙。
    if (room == QLatin1String("room_302") && target.id == QLatin1String("pillow"))
        return worldState.hasFact(QStringLiteral("event.diary.page.2"));
    if (room == QLatin1String("room_401") && target.id == QLatin1String("dress"))
        return worldState.hasFact(QStringLiteral("event.diary.page.10"));
    return true;
}

QString MainWindow::selectedItemId() const
{
    if (inventoryIndex < 0 || inventoryIndex >= inventory.size())
        return {};
    return inventory[inventoryIndex];
}

void MainWindow::refreshInventoryUi()
{
    if (sidebar == nullptr)
        return;

    // 背包只存 id；侧栏显示用的名称/图标在这里从道具库解析。
    QList<InventorySlot> slotList;
    slotList.reserve(inventory.size());
    for (const QString &id : inventory) {
        const Item *item = itemDb.item(id);
        InventorySlot slot;
        slot.id = id;
        slot.name = item != nullptr ? item->name() : id;
        slot.icon = item != nullptr ? item->icon() : QImage();
        slotList.push_back(slot);
    }

    if (slotList.isEmpty()) {
        inventoryIndex = -1;
        inventoryPage = 0;
        sidebar->setInventory(slotList);
        sidebar->setPage(0);
        sidebar->setSelection(-1);
        return;
    }

    inventoryIndex = std::clamp(inventoryIndex, 0, int(slotList.size()) - 1);
    inventoryPage = std::clamp(inventoryIndex / GameSidebar::SlotsPerPage,
                               0, GameSidebar::PageCount - 1);
    const int localIndex = inventoryIndex - inventoryPage * GameSidebar::SlotsPerPage;

    sidebar->setInventory(slotList);
    sidebar->setPage(inventoryPage);
    sidebar->setSelection(localIndex);
}

void MainWindow::addItem(const QString &id)
{
    if (!inventory.contains(id)) {
        if (itemDb.item(id) == nullptr)
            qWarning() << "addItem: unknown item id" << id;
        inventory.push_back(id);
    }
    worldState.setFact(QStringLiteral("got.") + id);
    inventoryIndex = inventory.indexOf(id);
    refreshInventoryUi();
    if (storyDirector != nullptr)
        storyDirector->checkRoomTriggers();
}

bool MainWindow::removeItem(const QString &id)
{
    const int index = inventory.indexOf(id);
    if (index < 0)
        return false;
    inventory.removeAt(index);
    if (inventoryIndex > index)
        --inventoryIndex;
    else if (inventoryIndex >= inventory.size())
        inventoryIndex = inventory.size() - 1;
    refreshInventoryUi();
    if (storyDirector != nullptr)
        storyDirector->checkRoomTriggers();
    return true;
}

void MainWindow::cycleInventory(int delta)
{
    if (inventory.isEmpty())
        return;
    const int count = inventory.size();
    if (inventoryIndex < 0)
        inventoryIndex = delta > 0 ? -1 : 0;
    inventoryIndex = (inventoryIndex + delta + count) % count;
    inventoryPage = inventoryIndex / GameSidebar::SlotsPerPage;

    qDebug() << "inventory select:" << inventoryIndex
             << (inventoryIndex < inventory.size() ? inventory[inventoryIndex] : QString())
             << "page" << inventoryPage + 1;
    if (sidebar != nullptr) {
        sidebar->setPage(inventoryPage);
        sidebar->setSelection(inventoryIndex - inventoryPage * GameSidebar::SlotsPerPage);
    }
    refreshHoveredPrompt();
}

void MainWindow::selectInventoryPage(int page)
{
    page = std::clamp(page, 0, GameSidebar::PageCount - 1);
    const int first = page * GameSidebar::SlotsPerPage;
    const int last = std::min(first + GameSidebar::SlotsPerPage, int(inventory.size()));
    if (page != inventoryPage || inventoryIndex < first || inventoryIndex >= last) {
        inventoryPage = page;
        inventoryIndex = first < inventory.size() ? first : -1;
    }

    if (sidebar != nullptr) {
        sidebar->setPage(inventoryPage);
        sidebar->setSelection(inventoryIndex >= 0
            ? inventoryIndex - inventoryPage * GameSidebar::SlotsPerPage : -1);
    }
    refreshHoveredPrompt();
}

void MainWindow::showGameNotice(const QString &text, int durationMs)
{
    // 剧情全屏覆盖时只显示剧情；提示条会 raise 到覆盖层之上，必须让位。
    // 剧情自己的提示由 StoryDirector 收集，结束时统一补显示。
    if (storyView != nullptr && stageOverlay != nullptr
        && stageOverlay->content() == storyView) {
        return;
    }
    if (dialogueBar != nullptr)
        dialogueBar->showNotice(text, durationMs);
}

void MainWindow::updateRoomUi()
{
    if (!currentRoom.isEmpty())
        mapState.markVisited(currentRoom);
    if (roomManager != nullptr) {
        roomManager->updateRenderRooms(currentRoom);
        roomManager->updateCollisionRooms(currentRoom);
        if (DoorSystem *ds = roomManager->doorSystem())
            ds->onRoomEntered(currentRoom);
    }
    if (storyDirector != nullptr)
        storyDirector->checkRoomTriggers();
    if (roomLabel == nullptr)
        return;
    if (currentRoom.isEmpty()) {
        roomLabel->clear();
        return;
    }

    if (roomManager != nullptr) {
        if (Room *room = roomManager->room(currentRoom)) {
            roomLabel->setText(roomDisplayLabel(room->def));
            return;
        }
    }

    QString digits;
    for (QChar c : currentRoom)
        if (c.isDigit())
            digits += c;

    if (digits.isEmpty()) {
        roomLabel->setText(currentRoom);
        return;
    }

    const int floor = digits.at(0).digitValue();
    static const QStringList floorNames = {
        QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
        QStringLiteral("四"), QStringLiteral("五")
    };
    const QString floorName = (floor >= 1 && floor <= floorNames.size())
        ? floorNames.at(floor - 1) : QString::number(floor);
    roomLabel->setText(floorName + QStringLiteral("楼·") + digits + QStringLiteral("房"));
}

void MainWindow::interactHovered()
{
    if (roomManager == nullptr)
        return;
    QList<InteractTarget> &targets = roomManager->interactables();
    if (hoveredTarget < 0 || hoveredTarget >= targets.size())
        return;
    InteractTarget &target = targets[hoveredTarget];
    if (target.collected)
        return;

    if (target.puzzle != nullptr) {
        if (!target.puzzle->targetable())
            return;
        target.puzzle->interact(selectedItemId());
        if (!target.puzzle->targetable())
            setHoveredTarget(-1);
        return;
    }

    if (target.door != nullptr && roomManager->doorSystem() != nullptr) {
        QString notice;
        const auto action = roomManager->doorSystem()->interact(
            target.door, selectedItemId(), currentRoom, &notice);
        if (!notice.isEmpty()) {
            showGameNotice(notice);
            return;
        }
        if (action == DoorSystem::Action::Unlock) {
            showGameNotice(QStringLiteral("门锁解除"));
            if (roomManager != nullptr) {
                const QString roomId = target.room != nullptr
                    ? target.room->def.id : currentRoom;
                roomManager->events().publish(
                    QStringLiteral("door.unlocked.") + roomId
                    + QLatin1Char('.') + target.id);
            }
            return;
        }
        if (action == DoorSystem::Action::Climb) {
            const PortalDef *portal =
                player.usablePortal(roomManager, currentRoom, target);
            if (portal != nullptr) {
                if (player.startPortalTransition(roomManager, camera,
                                                 currentRoom, hoveredTarget, *portal)) {
                    setHoveredTarget(-1);
                }
            } else {
                showGameNotice(QStringLiteral("无法从这里翻过去。"));
            }
        }
        return;
    }

    if (!target.pickupItem.isEmpty()) {
        const Item *item = itemDb.item(target.pickupItem);
        const QString name = item != nullptr ? item->name() : target.pickupItem;
        addItem(target.pickupItem);
        if (target.room != nullptr) {
            worldState.setFact(QStringLiteral("taken.")
                + target.room->def.id + QLatin1Char('.') + target.id);
        }
        if (target.sprite != nullptr)
            target.sprite->setRenderVisible(false);
        target.collected = true;
        setHoveredTarget(-1);
        qDebug() << "picked up:" << target.pickupItem
                 << "inventory size:" << inventory.size();
        showGameNotice(QStringLiteral("获得 ") + name);
        if (roomManager != nullptr) {
            roomManager->events().publish(
                QStringLiteral("pickup.") + target.pickupItem);
        }
        return;
    }

    if (target.room != nullptr
        && target.room->def.id == QLatin1String("room_pool")
        && target.id == QLatin1String("water")
        && selectedItemId() == QLatin1String("paper")) {
        removeItem(QStringLiteral("paper"));
        addItem(QStringLiteral("paper_wet"));
        showGameNotice(QStringLiteral("把纸团浸入池水，纸上的红字渐渐变成了新的图案……"));
        return;
    }

    if (!target.story.isEmpty()) {
        if (!target.storyPlayed) {
            target.storyPlayed = true;
            if (target.room != nullptr) {
                worldState.setFact(QStringLiteral("flag.story.")
                    + target.room->def.id + QLatin1Char('.') + target.id);
            }
            playStoryRequest(target.story);
        } else if (!target.notice.isEmpty()) {
            showGameNotice(target.notice);
        }
        return;
    }

    if (!target.notice.isEmpty()) {
        showGameNotice(target.notice);
        return;
    }

    showGameNotice(QStringLiteral("暂时无法交互"));
}

void MainWindow::showOverlay(OverlayContent *content)
{
    if (content == nullptr || stageOverlay == nullptr || stageOverlay->hasContent())
        return;
    if (metaOverlay != nullptr && metaOverlay->hasContent())
        closeMetaOverlay();

    if (dialogueBar != nullptr)
        dialogueBar->clearLine();

    // 剧情播放期间顶栏全黑，挡住房间名和图标。
    if (content == storyView) {
        if (roomLabel != nullptr)
            roomLabel->hide();
        if (topActions != nullptr)
            topActions->hide();
        if (topBar != nullptr) {
            topBar->setStyleSheet(
                QStringLiteral("QWidget#topBar { background-color: #000000; border: none; }"));
        }
    }

    stageOverlay->setGeometry(stage->rect());
    stageOverlay->raise();
    setHoveredTarget(-1);
    stage->interactionPrompt.clear();
    stage->interactionHover = false;
    stage->reticleVisible = false;
    player.resetInput();

    if (sidebar != nullptr)
        sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, content->blocksSidebar());

    stageOverlay->setContent(content);
    updateTopActionsEnabled();
    updateMouseCapture();
}

void MainWindow::hideOverlay(OverlayContent *content)
{
    if (content == nullptr || stageOverlay == nullptr)
        return;
    if (stageOverlay->content() != content)
        return;
    if (metaOverlay != nullptr && metaOverlay->hasContent())
        closeMetaOverlay();

    stageOverlay->takeContent();

    if (content == storyView) {
        if (roomLabel != nullptr)
            roomLabel->show();
        if (topActions != nullptr)
            topActions->show();
        if (topBar != nullptr) {
            topBar->setStyleSheet(
                QStringLiteral("QWidget#topBar { background-color: #09090b;"
                               " border-bottom: 1px solid #24242a; }"));
        }
    }

    if (sidebar != nullptr)
        sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, false);

    if (stage != nullptr) {
        stage->reticleVisible = true;
        stage->interactionPrompt.clear();
        stage->interactionHover = false;
    }
    player.resetInput();
    setFocus(Qt::OtherFocusReason);
    updateTopActionsEnabled();
    updateMouseCapture();
}

bool MainWindow::metaOverlayAllowed() const
{
    if (stageOverlay == nullptr)
        return false;
    if (!stageOverlay->hasContent())
        return true;
    return activePuzzleView != nullptr
        && stageOverlay->content() == activePuzzleView;
}

void MainWindow::showMetaOverlay(OverlayContent *content)
{
    if (content == nullptr || metaOverlay == nullptr || !metaOverlayAllowed())
        return;
    if (metaOverlay->hasContent())
        closeMetaOverlay();

    if (dialogueBar != nullptr)
        dialogueBar->clearLine();

    metaOverlay->setGeometry(stage->rect());
    metaOverlay->raise();

    if (!stageOverlay->hasContent()) {
        setHoveredTarget(-1);
        stage->interactionPrompt.clear();
        stage->interactionHover = false;
        stage->reticleVisible = false;
        player.resetInput();
    }

    if (sidebar != nullptr)
        sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    metaOverlay->setContent(content);
    updateTopActionsEnabled();
    updateMouseCapture();
}

void MainWindow::closeMetaOverlay()
{
    if (metaOverlay == nullptr || !metaOverlay->hasContent())
        return;

    QWidget *content = metaOverlay->takeContent();
    if (content != nullptr)
        content->deleteLater();

    if (stageOverlay != nullptr && stageOverlay->hasContent()) {
        stageOverlay->raise();
        stageOverlay->setFocus(Qt::OtherFocusReason);
        if (QWidget *under = stageOverlay->content())
            under->setFocus(Qt::OtherFocusReason);
        if (sidebar != nullptr) {
            const auto *overlay =
                qobject_cast<OverlayContent *>(stageOverlay->content());
            const bool block = overlay != nullptr && overlay->blocksSidebar();
            sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, block);
        }
    } else {
        if (sidebar != nullptr)
            sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, false);
        if (stage != nullptr) {
            stage->reticleVisible = true;
            stage->interactionPrompt.clear();
            stage->interactionHover = false;
        }
        player.resetInput();
        setFocus(Qt::OtherFocusReason);
    }
    updateTopActionsEnabled();
    updateMouseCapture();
}

void MainWindow::updateTopActionsEnabled()
{
    if (topActions == nullptr)
        return;
    const bool metaOpen = metaOverlay != nullptr && metaOverlay->hasContent();
    const bool stageOpen = stageOverlay != nullptr && stageOverlay->hasContent();
    const bool puzzleOpen = stageOpen && activePuzzleView != nullptr
        && stageOverlay->content() == activePuzzleView;
    topActions->setEnabled(!metaOpen && (!stageOpen || puzzleOpen));
}

QStringList MainWindow::livePhotoRefs() const
{
    QStringList refs;
    for (const PhotoEntry &photo : photos) {
        if (!photo.media.isEmpty())
            refs.append(photo.media);
    }
    return refs;
}

void MainWindow::openAlbum()
{
    if (metaOverlay == nullptr || metaOverlay->hasContent())
        return;
    if (!metaOverlayAllowed()) {
        showGameNotice(QStringLiteral("先关闭当前界面。"), 1600);
        return;
    }

    auto *view = new AlbumView(&photos);
    connect(view, &OverlayContent::closeRequested,
            this, &MainWindow::closeMetaOverlay);
    connect(view, &AlbumView::photoRemoved, this,
            [this](const QString &) {
                MediaPool::sweepOrphans(livePhotoRefs());
            });
    showMetaOverlay(view);
}

void MainWindow::openNotes()
{
    if (metaOverlay == nullptr || metaOverlay->hasContent())
        return;
    if (!metaOverlayAllowed()) {
        showGameNotice(QStringLiteral("先关闭当前界面。"), 1600);
        return;
    }

    const QString path = activeSlotId.isEmpty()
        ? SaveSlotStore::pendingNotesPath()
        : SaveSlotStore::slotNotesPath(activeSlotId);
    auto *view = new NotesView(path);
    connect(view, &OverlayContent::closeRequested,
            this, &MainWindow::closeMetaOverlay);
    showMetaOverlay(view);
}

void MainWindow::takePhoto()
{
    if (photoFlash != nullptr)
        return;
    if ((metaOverlay != nullptr && metaOverlay->hasContent())
        || !metaOverlayAllowed()) {
        showGameNotice(QStringLiteral("先关闭当前界面。"), 1600);
        return;
    }
    if (photos.size() >= 24) {
        showGameNotice(QStringLiteral("相册已满（24 张）。"), 2000);
        return;
    }
    if (stage == nullptr || stage->frameBuffer.isNull()) {
        showGameNotice(QStringLiteral("现在不能拍照。"), 1600);
        return;
    }

    QString error;
    const QString media = MediaPool::storeImage(stage->frameBuffer, &error);
    if (media.isEmpty()) {
        showGameNotice(error.isEmpty() ? QStringLiteral("拍照失败。") : error,
                       2200);
        return;
    }

    QString roomLabel;
    if (roomManager != nullptr) {
        if (Room *room = roomManager->room(currentRoom))
            roomLabel = roomDisplayLabel(room->def);
    }

    PhotoEntry entry;
    entry.media = media;
    entry.at = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    entry.room = currentRoom;
    entry.label = roomLabel;
    photos.append(entry);

    auto *flash = new QLabel(stage);
    flash->setObjectName(QStringLiteral("photoFlash"));
    flash->setAlignment(Qt::AlignCenter);
    flash->setText(QStringLiteral("拍照中..."));
    flash->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    flash->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(0, 0, 0, 190); color: #ffffff;"
        " font-size: 22px; }"));
    flash->setGeometry(stage->rect());
    flash->show();
    flash->raise();
    photoFlash = flash;

    const int count = photos.size();
    QTimer::singleShot(260, this, [this, flash, count] {
        flash->hide();
        flash->deleteLater();
        if (photoFlash == flash)
            photoFlash = nullptr;
        showGameNotice(QStringLiteral("已存入相册（%1/24）").arg(count), 1400);
    });
}

void MainWindow::movePendingNotesToSlot(const QString &slotId)
{
    const QString pending = SaveSlotStore::pendingNotesPath();
    if (!QFileInfo::exists(pending))
        return;

    const QString target = SaveSlotStore::slotNotesPath(slotId);
    if (QFile::exists(target)) {
        QFile::remove(pending);
        return;
    }
    if (!QFile::rename(pending, target)) {
        if (!QFile::copy(pending, target)) {
            qWarning() << "notes: cannot move pending notes to" << target;
            return;
        }
        QFile::remove(pending);
    }
}

void MainWindow::bindPuzzles()
{
    if (roomManager == nullptr)
        return;

    for (Puzzle *puzzle : roomManager->puzzles()) {
        connect(puzzle, &Puzzle::openViewRequested, this, [this, puzzle] {
            openPuzzle(puzzle);
        });
        connect(puzzle, &Puzzle::closeViewRequested, this, [this, puzzle] {
            if (activePuzzle == puzzle)
                closePuzzle();
        });
        connect(puzzle, &Puzzle::eventPublished, this,
                [this](const QString &event) {
            if (roomManager != nullptr && !event.isEmpty())
                roomManager->events().publish(event);
        });
        connect(puzzle, &Puzzle::noticeRequested, this,
                [this](const QString &text, int durationMs) {
            if (!text.isEmpty())
                showGameNotice(text, durationMs);
        });
        connect(puzzle, &Puzzle::itemGranted, this,
                [this](const QString &id) { addItem(id); });
        connect(puzzle, &Puzzle::itemConsumed, this,
                [this](const QString &id) {
            removeItem(id);
        });
    }
}

void MainWindow::openPuzzle(Puzzle *puzzle)
{
    if (puzzle == nullptr || stageOverlay == nullptr || puzzle->isDisplay()
        || !puzzle->targetable())
        return;
    if (stageOverlay->hasContent())
        return;
    if (elevatorSystem != nullptr && !elevatorSystem->canOpenPuzzle(puzzle))
        return;

    PuzzleView *view = puzzle->createView(stageOverlay);
    if (view == nullptr) {
        showGameNotice(QStringLiteral("这个机关还没有实现。"));
        return;
    }

    activePuzzle = puzzle;
    activePuzzleView = view;
    if (elevatorSystem != nullptr)
        elevatorSystem->attachOpenPanel(puzzle, view);

    connect(view, &PuzzleView::closeRequested, this, &MainWindow::closePuzzle);
    connect(view, &PuzzleView::appearanceChanged,
            puzzle, &Puzzle::setWorldTexture);

    view->syncAppearance();
    showOverlay(view);
    qDebug() << "puzzle open:" << puzzle->markerId();
}

void MainWindow::closePuzzle()
{
    if (elevatorSystem != nullptr)
        elevatorSystem->detachOpenPanel();
    activePuzzle = nullptr;

    PuzzleView *view = activePuzzleView;
    activePuzzleView = nullptr;
    if (view != nullptr) {
        hideOverlay(view);
        view->deleteLater();
    }
    qDebug() << "puzzle closed";
}

void MainWindow::openMap()
{
    if (roomManager == nullptr || camera == nullptr || stageOverlay == nullptr)
        return;
    if (stageOverlay->hasContent())
        return;
    if (mapView != nullptr)
        return;

    mapView = new MapView(roomManager, camera, &mapState, this);
    connect(mapView, &OverlayContent::closeRequested,
            this, &MainWindow::closeMap);
    if (sidebar != nullptr)
        sidebar->hide();
    showOverlay(mapView);
}

void MainWindow::closeMap()
{
    if (mapView == nullptr)
        return;
    MapView *view = mapView;
    mapView = nullptr;
    hideOverlay(view);
    if (sidebar != nullptr)
        sidebar->show();
    view->deleteLater();
}

void MainWindow::openOptionsMenu()
{
    if (stageOverlay == nullptr || stageOverlay->hasContent())
        return;
    if (optionsOverlay != nullptr)
        return;

    optionsOverlay = new OptionsOverlay(gameSettings.mouseSensitivity,
                                        gameSettings.fpsLimit, this);
    connect(optionsOverlay, &OverlayContent::closeRequested,
            this, &MainWindow::closeOptionsMenu);
    connect(optionsOverlay, &OptionsOverlay::timelineRequested, this, [this] {
        closeOptionsMenu();
        openSaveTimeline();
    });
    connect(optionsOverlay, &OptionsOverlay::sensitivityChanged, this,
            [this](double sensitivity) {
        gameSettings.mouseSensitivity = sensitivity;
        player.setLookSensitivity(float(sensitivity));
    });
    connect(optionsOverlay, &OptionsOverlay::fpsLimitChanged, this,
            [this](int limit) {
        gameSettings.fpsLimit = limit;
        timer->start(fpsIntervalMs(limit));
    });
    connect(optionsOverlay, &OptionsOverlay::quitRequested,
            this, &QWidget::close);
    showOverlay(optionsOverlay);
}

void MainWindow::closeOptionsMenu()
{
    if (optionsOverlay == nullptr)
        return;
    OptionsOverlay *view = optionsOverlay;
    optionsOverlay = nullptr;
    hideOverlay(view);
    view->deleteLater();
    gameSettings.save();
}

void MainWindow::openItemDetail()
{
    if (itemDetailView == nullptr || stageOverlay == nullptr)
        return;
    if (stageOverlay->hasContent())
        return;
    if (inventoryIndex < 0 || inventoryIndex >= inventory.size())
        return;

    const QString id = inventory[inventoryIndex];
    Item *item = itemDb.item(id);
    if (item == nullptr) {
        qWarning() << "openItemDetail: unknown item id" << id;
        return;
    }
    activeItemId = id;

    QStringList candidates;
    for (const ItemCombine &combine : item->combines()) {
        if (inventory.contains(combine.with))
            candidates.push_back(combine.with);
    }

    itemDetailView->setItem(item, candidates);
    showOverlay(itemDetailView);
}

void MainWindow::closeItemDetail()
{
    activeItemId.clear();
    if (itemDetailView == nullptr)
        return;
    hideOverlay(itemDetailView);
    itemDetailView->clearItem();
    itemDetailView->hide();
}

void MainWindow::combineItem(const QString &otherId)
{
    if (activeItemId.isEmpty() || activeItemId == otherId)
        return;

    const Item *base = itemDb.item(activeItemId);
    if (base == nullptr)
        return;

    const ItemCombine *recipe = nullptr;
    for (const ItemCombine &candidate : base->combines()) {
        if (candidate.with == otherId) {
            recipe = &candidate;
            break;
        }
    }
    if (recipe == nullptr)
        return;
    if (!inventory.contains(activeItemId) || !inventory.contains(otherId))
        return;

    const QString notice = recipe->notice.isEmpty()
        ? QStringLiteral("组合成功。") : recipe->notice;

    removeItem(activeItemId);
    removeItem(otherId);
    addItem(recipe->result);
    closeItemDetail();
    showGameNotice(notice);
}

void MainWindow::playStoryRequest(const QString &request)
{
    if (storyDirector != nullptr)
        storyDirector->playRequest(request);
}

void MainWindow::maybeRefreshDebugOverlay()
{
    if (debugOverlay == nullptr || !debugOverlay->isVisible())
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastDebugUpdateMs >= 150) {
        lastDebugUpdateMs = now;
        updateDebugOverlay();
    }
}

void MainWindow::updateDebugOverlay()
{
    if (debugOverlay == nullptr)
        return;

    DebugOverlaySnapshot snap;
    snap.stage = stage;
    snap.camera = camera;
    snap.roomManager = roomManager;
    snap.currentRoom = currentRoom;
    snap.roomLabelText = roomLabel != nullptr ? roomLabel->text() : QString();
    snap.hoveredTarget = hoveredTarget;
    snap.inventoryCount = int(inventory.size());
    snap.inventoryIndex = inventoryIndex;
    snap.inventoryPage = inventoryPage;
    snap.world = &worldState;
    snap.actualFps = actualFps;
    if (inventoryIndex >= 0 && inventoryIndex < inventory.size()) {
        const QString id = inventory.at(inventoryIndex);
        const Item *item = itemDb.item(id);
        snap.selectedItem = item != nullptr
            ? item->name() + QStringLiteral(" (") + id + QStringLiteral(")")
            : id;
    }
    snap.raycastTarget = [this](const InteractTarget &target, const Ray &ray, float &dis) {
        return raycastTarget(target, ray, dis);
    };

    const auto [left, right] = buildDebugOverlayColumns(snap);
    debugOverlay->setColumns(left, right);
}

bool MainWindow::mouseCaptureDesired() const
{
    if (stage == nullptr || rootStack == nullptr)
        return false;
    if (!isVisible() || !isActiveWindow())
        return false;
    if (rootStack->currentWidget() == titleView
        || rootStack->currentWidget() == castView) {
        return false;
    }
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return false;
    if (metaOverlay != nullptr && metaOverlay->hasContent())
        return false;
    return true;
}

void MainWindow::updateMouseCapture()
{
    const bool want = mouseCaptureDesired();
    if (want == m_mouseCaptured)
        return;
    m_mouseCaptured = want;
    player.setLookCaptured(want);
    m_ignoreNextMove = true;
    if (want) {
        QGuiApplication::setOverrideCursor(Qt::BlankCursor);
        m_warpingMouse = true;
        QCursor::setPos(stage->mapToGlobal(stage->rect().center()));
        m_warpingMouse = false;
    } else {
        QGuiApplication::restoreOverrideCursor();
    }
    qDebug() << "mouse capture:" << (want ? "on" : "off");
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // 捕获期间光标钉在画面中心：所有移动都换算成视角增量后吞掉，
    // HUD 悬停/点击则交给捕获中心处的场景内容。
    if (m_mouseCaptured && event->type() == QEvent::MouseMove) {
        auto *moveEvent = static_cast<QMouseEvent *>(event);
        const QPoint center = stage->mapToGlobal(stage->rect().center());
        if (m_warpingMouse || m_ignoreNextMove) {
            // 刚进入捕获时的第一个事件：丢弃增量，但照样把光标拨回中心，
            // 否则光标会先漏到别处一次。
            m_ignoreNextMove = false;
            m_warpingMouse = true;
            QCursor::setPos(center);
            m_warpingMouse = false;
            return true;
        }
        const QPoint delta = moveEvent->globalPosition().toPoint() - center;
        if (!delta.isNull())
            player.addLookDelta(delta.x(), delta.y());
        m_warpingMouse = true;
        QCursor::setPos(center);
        m_warpingMouse = false;
        return true;
    }

    if (watched == this
        && (event->type() == QEvent::WindowActivate
            || event->type() == QEvent::WindowDeactivate)) {
        updateMouseCapture();
    }

    if (watched == stage && event->type() == QEvent::Resize) {
        if (stageOverlay != nullptr)
            stageOverlay->setGeometry(stage->rect());
        if (metaOverlay != nullptr)
            metaOverlay->setGeometry(stage->rect());
        if (m_mouseCaptured) {
            m_warpingMouse = true;
            QCursor::setPos(stage->mapToGlobal(stage->rect().center()));
            m_warpingMouse = false;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    gameSettings.save();
    QMainWindow::closeEvent(event);
}

void MainWindow::updateFrame()
{
    // 帧率上限只影响渲染节奏；移动/重力按真实帧时长缩放，
    // 60/120/不限下速度一致（基准是原来 16ms 一帧的手感）。
    static QElapsedTimer frameClock;
    if (!frameClock.isValid())
        frameClock.start();
    const qint64 frameNs = frameClock.nsecsElapsed();
    frameClock.restart();
    const float frameSeconds =
        std::min(float(frameNs) / 1e9f, 0.1f);
    const float frameScale = frameSeconds / 0.016f;

    // 实际交付帧率：每 500ms 用墙钟结算一次。
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (fpsWindowStartMs == 0)
        fpsWindowStartMs = nowMs;
    ++fpsWindowFrames;
    if (nowMs - fpsWindowStartMs >= 500) {
        actualFps = fpsWindowFrames * 1000.0
                  / double(nowMs - fpsWindowStartMs);
        fpsWindowStartMs = nowMs;
        fpsWindowFrames = 0;
    }

    if ((metaOverlay != nullptr && metaOverlay->hasContent())
        || (stageOverlay != nullptr && stageOverlay->hasContent())) {
        stage->updateFrame();
        DevHooks::updateOverlay(*this);
        return;
    }

    if (player.inPortalTransition()) {
        QString arrivedRoom;
        player.stepPortalTransition(camera, &arrivedRoom);
        if (!arrivedRoom.isEmpty()) {
            currentRoom = arrivedRoom;
            updateRoomUi();
        }
        stage->updateFrame();
        maybeRefreshDebugOverlay();
        return;
    }

    player.stepMovement(stage, camera, frameScale);
    stage->updateFrame();

    if (roomManager != nullptr) {
        if (Room *r = roomManager->roomAt(camera->camInfo.pos);
            r != nullptr && r->def.id != currentRoom) {
            currentRoom = r->def.id;
            updateRoomUi();
        }
        roomManager->tickTextureStreaming();
    }
    if (storyDirector != nullptr)
        storyDirector->checkHazards();
    updateInteraction();
    if (sidebar != nullptr)
        sidebar->refreshMiniMap();
    maybeRefreshDebugOverlay();

    DevHooks::updateGameplay(*this);
}

void MainWindow::keyPressEvent(QKeyEvent *evt)
{
    if (rootStack != nullptr
        && (rootStack->currentWidget() == titleView
            || rootStack->currentWidget() == castView)) {
        return;
    }

    if (evt->key() == Qt::Key_F3) {
        if (!evt->isAutoRepeat() && debugOverlay != nullptr) {
            const bool show = !debugOverlay->isVisible();
            debugOverlay->setVisible(show);
            if (show) {
                lastDebugUpdateMs = 0;
                updateDebugOverlay();
                debugOverlay->raise();
            }
        }
        return;
    }

    if (stageOverlay != nullptr && stageOverlay->hasContent()) {
        if (auto *content = qobject_cast<OverlayContent *>(stageOverlay->content()))
            content->handleContentKey(evt);
        return;
    }

    if (DevHooks::handleKey(*this, evt))
        return;

    if (evt->key() == Qt::Key_Escape) {
        if (!evt->isAutoRepeat())
            openOptionsMenu();
        return;
    }

    if (evt->key() == Qt::Key_M) {
        if (!evt->isAutoRepeat())
            openMap();
        return;
    }

    if ((evt->key() == Qt::Key_F || evt->key() == Qt::Key_Space)
        && dialogueBar != nullptr && dialogueBar->advance()) {
        return;
    }

    // 顶栏四个图标的快捷键；背包翻页交给 Q/E（自动跨页）和侧栏点击。
    if (!evt->isAutoRepeat()) {
        if (evt->key() == Qt::Key_1) {
            openAlbum();
            return;
        }
        if (evt->key() == Qt::Key_2) {
            takePhoto();
            return;
        }
        if (evt->key() == Qt::Key_3) {
            openNotes();
            return;
        }
    }

    if (evt->key() == Qt::Key_R) {
        if (!evt->isAutoRepeat())
            openItemDetail();
        return;
    }

    if (player.handleKeyPress(evt->key()))
        return;

    if (evt->key() == Qt::Key_Q)
        cycleInventory(-1);
    else if (evt->key() == Qt::Key_E)
        cycleInventory(1);
    else if (evt->key() == Qt::Key_F)
        interactHovered();
}

void MainWindow::keyReleaseEvent(QKeyEvent *evt)
{
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return;
    player.handleKeyRelease(evt->key());
}

void MainWindow::mousePressEvent(QMouseEvent *evt)
{
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return;
    if (evt->button() == Qt::LeftButton
        && dialogueBar != nullptr && dialogueBar->advance()) {
        return;
    }
    player.handleMousePress(evt);
}

void MainWindow::mouseMoveEvent(QMouseEvent *evt)
{
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return;
    player.handleMouseMove(evt);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *evt)
{
    player.handleMouseRelease(evt);
}

bool MainWindow::saveGame(const QString &path, QString *errorMessage)
{
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }
    return saveController->save(path, errorMessage);
}

bool MainWindow::loadGame(const QString &path, QString *errorMessage)
{
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }
    return saveController->load(path, errorMessage);
}

bool MainWindow::enterGame(GameEntry entry, const QString &slotId, int nodeId,
                           QString *errorMessage)
{
    if (entry == GameEntry::NewGame) {
        resetWorld();
        // 固定出生点；在 beginNewGame() 记录新游戏根之前应用。
        if (stage != nullptr && camera != nullptr && roomManager != nullptr) {
            player.applyWorldTransform(stage, camera, newGameSpawnTransform());
            setHoveredTarget(-1);
            if (Room *spawnRoom = roomManager->roomAt(camera->camInfo.pos))
                currentRoom = spawnRoom->def.id;
            updateRoomUi();
            qDebug() << "new game spawn:"
                     << camera->camInfo.pos.to_string().c_str()
                     << "room" << currentRoom;
        }
        beginNewGame();
        if (rootStack != nullptr)
            rootStack->setCurrentIndex(0);
        updateMouseCapture();
        if (storyDirector != nullptr)
            storyDirector->startIntro();
        return true;
    }

    if (!loadTimelineNode(slotId, nodeId, errorMessage))
        return false;
    if (rootStack != nullptr)
        rootStack->setCurrentIndex(0);
    updateMouseCapture();
    showGameNotice(QStringLiteral("存档已读取。"), 1800);
    return true;
}

void MainWindow::resetWorld()
{
    worldState.restoreState(QJsonObject());

    inventory.clear();
    inventoryIndex = -1;
    inventoryPage = 0;
    activeItemId.clear();
    hasSavedStoryCamera = false;

    mapState.clear();
    photos.clear();

    if (roomManager != nullptr) {
        roomManager->setFloorsRotated(false);
        // 机关全部重建：门/挡板/拾取等运行时状态也要回到开局。
        roomManager->resetPuzzles();
        const QList<RoomManager::BlockerState> blockers =
            roomManager->blockerStates();
        for (const RoomManager::BlockerState &blocker : blockers)
            roomManager->setBlockerEnabled(blocker.room, blocker.marker, true);
        if (DoorSystem *doorSystem = roomManager->doorSystem()) {
            for (Door *door : doorSystem->doors()) {
                const bool locked = !door->lockType().isEmpty();
                door->restoreState(
                    locked ? DoorState::Locked : DoorState::Closed,
                    locked ? 0 : 1);
                doorSystem->syncCollider(door);
            }
        }
        roomManager->applyInteractionFacts(worldState);
        bindPuzzles();
    }
    if (elevatorSystem != nullptr) {
        elevatorSystem->reset();
        elevatorSystem->bindPuzzles();
    }

    player.stopMotion();
    setHoveredTarget(-1);
    refreshInventoryUi();
}

void MainWindow::beginNewGame()
{
    activeSlotId.clear();
    hasNewGameRoot = false;
    newGameRootState = QJsonObject();
    newGameRootRoom.clear();
    // 旧的新游戏还没落盘就作废了，笔记一起清掉。
    QFile::remove(SaveSlotStore::pendingNotesPath());
    if (saveController == nullptr)
        return;

    newGameRootState = saveController->captureState();
    newGameRootRoom = currentRoom;
    newGameStartedAt = QDateTime::currentDateTime();
    hasNewGameRoot = !newGameRootState.isEmpty();
}

void MainWindow::openSaveTimeline()
{
    if (stageOverlay == nullptr || stageOverlay->hasContent()
        || saveTimelineView != nullptr) {
        return;
    }
    saveTimelineView = new SaveTimelineView(activeSlotId, true,
                                            hasNewGameRoot ? newGameStartedAt
                                                           : QDateTime(),
                                            this);
    connect(saveTimelineView, &OverlayContent::closeRequested,
            this, &MainWindow::closeSaveTimeline);
    connect(saveTimelineView, &SaveTimelineView::saveRequested, this, [this] {
        closeSaveTimeline();
        QString error;
        if (saveToTimeline(&error))
            showGameNotice(QStringLiteral("已保存到时间线。"), 1800);
        else
            showGameNotice(error.isEmpty() ? QStringLiteral("保存失败。") : error,
                           2600);
    });
    connect(saveTimelineView, &SaveTimelineView::loadRequested, this,
            [this](const QString &slotId, int nodeId) {
        closeSaveTimeline();
        QString error;
        if (!enterGame(GameEntry::Load, slotId, nodeId, &error)) {
            showGameNotice(error.isEmpty() ? QStringLiteral("读取失败。") : error,
                           2600);
        }
    });
    connect(saveTimelineView, &SaveTimelineView::storageChanged, this, [this] {
        MediaPool::sweepOrphans(livePhotoRefs());
    });
    showOverlay(saveTimelineView);
}

void MainWindow::closeSaveTimeline()
{
    if (saveTimelineView == nullptr)
        return;
    SaveTimelineView *view = saveTimelineView;
    saveTimelineView = nullptr;
    hideOverlay(view);
    view->deleteLater();
}

bool MainWindow::saveToTimeline(QString *errorMessage)
{
    if (stageOverlay != nullptr && stageOverlay->hasContent()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("请先关闭当前界面再存档。");
        return false;
    }
    if (player.inPortalTransition()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("翻窗过场中不能存档。");
        return false;
    }
    if (saveController == nullptr || stage == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }

    const QJsonObject state = saveController->captureState();
    QImage thumbnail;
    if (!stage->frameBuffer.isNull()) {
        const QImage scaled = stage->frameBuffer.scaled(
            320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const QRect crop((scaled.width() - 320) / 2,
                         (scaled.height() - 180) / 2, 320, 180);
        thumbnail = scaled.copy(crop);
    }

    QString label = currentRoom;
    if (roomManager != nullptr) {
        if (Room *room = roomManager->room(currentRoom))
            label = roomDisplayLabel(room->def);
    }

    SaveSlotStore store;
    if (activeSlotId.isEmpty()) {
        SaveSlotInfo created;
        if (hasNewGameRoot) {
            const QString rootRoom = newGameRootRoom.isEmpty()
                ? currentRoom : newGameRootRoom;
            if (!store.createSlot(newGameRootState, rootRoom,
                                  QStringLiteral("新建游戏"), 0, QImage(),
                                  &created, errorMessage, newGameStartedAt)) {
                return false;
            }
            activeSlotId = created.id;
            hasNewGameRoot = false;
            movePendingNotesToSlot(created.id);
            return store.appendNode(activeSlotId, state, QStringLiteral("manual"),
                                    currentRoom, label, 0, thumbnail, nullptr,
                                    errorMessage);
        }
        if (!store.createSlot(state, currentRoom, label, 0, thumbnail,
                              &created, errorMessage)) {
            return false;
        }
        activeSlotId = created.id;
        movePendingNotesToSlot(created.id);
    } else if (!store.appendNode(activeSlotId, state, QStringLiteral("manual"),
                                 currentRoom, label, 0, thumbnail, nullptr,
                                 errorMessage)) {
        return false;
    }
    return true;
}

bool MainWindow::loadTimelineNode(const QString &slotId, int nodeId,
                                  QString *errorMessage)
{
    if (stageOverlay != nullptr && stageOverlay->hasContent()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("请先关闭当前界面再读档。");
        return false;
    }
    if (saveController == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("存档系统尚未初始化。");
        return false;
    }

    if (slotId.isEmpty()) {
        // 尚未落盘的新游戏根节点：直接应用开局快照。
        if (!hasNewGameRoot || nodeId != 1) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("新游戏存档节点已失效。");
            return false;
        }
        QJsonObject root = newGameRootState;
        root.insert(QStringLiteral("format"), QStringLiteral("pig4-save"));
        root.insert(QStringLiteral("version"), SaveGame::FormatVersion);
        return saveController->apply(root, errorMessage);
    }

    SaveSlotStore store;
    if (!store.setHead(slotId, nodeId, errorMessage))
        return false;
    QJsonObject state;
    if (!store.loadNodeState(slotId, nodeId, &state, errorMessage))
        return false;

    QJsonObject root = state;
    root.insert(QStringLiteral("format"), QStringLiteral("pig4-save"));
    root.insert(QStringLiteral("version"), SaveGame::FormatVersion);
    activeSlotId = slotId;
    hasNewGameRoot = false;
    return saveController->apply(root, errorMessage);
}
