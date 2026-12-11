#include "mainwindow.h"
#include "texturestreamer.h"
#include "./ui_mainwindow.h"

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
#include "optionsui.h"
#include "overlayui.h"
#include "puzzle/views/keypad/keypadpuzzle.h"
#include "titleview.h"
#include "puzzle.h"
#include "puzzleui.h"
#include "room.h"
#include "roommanifest.h"
#include "savecontroller.h"
#include "storydirector.h"
#include "storyui.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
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

QString resolveAssetPath(const QString &rel)
{
    const QFileInfo direct(rel);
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

    auto *topBar = new QWidget(leftContainer);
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
        enum class Kind { Album, Camera, Options };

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
        }

    private:
        Kind m_kind;
    };

    auto addTopBtn = [&](TopIconButton::Kind kind, const QString &tip, auto handler) {
        auto *btn = new TopIconButton(kind, tip, topActionsWidget);
        connect(btn, &QToolButton::clicked, this, handler);
        topActionsLayout->addWidget(btn);
    };
    addTopBtn(TopIconButton::Kind::Album, QStringLiteral("相册（待实现）"), [this] {
        showGameNotice(QStringLiteral("相册功能暂未实现。"), 1800);
    });
    addTopBtn(TopIconButton::Kind::Camera, QStringLiteral("拍照（待实现）"), [this] {
        showGameNotice(QStringLiteral("拍照功能暂未实现。"), 1800);
    });
    addTopBtn(TopIconButton::Kind::Options, QStringLiteral("选项（Esc）"), [this] {
        openOptionsMenu();
    });

    hud->setRowStretch(1, 1);

    dialogueBar = new DialogueBar(stage);
    hud->addWidget(dialogueBar, 2, 0);

    debugOverlay = new DebugOverlay(stage);
    hud->addWidget(debugOverlay, 1, 0, Qt::AlignTop | Qt::AlignLeft);

    stageOverlay = new StageOverlay(stage);
    hud->addWidget(stageOverlay, 0, 0, 3, 1);
    stageOverlay->hide();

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

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateFrame);
    timer->start(std::chrono::milliseconds(16));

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
            itemViewContext.dynamicCodes = &roomManager->dynamicCodes();
            if (sidebar != nullptr)
                sidebar->bindMiniMap(roomManager, camera, &mapState);
        }

        StoryDirector::Context storyCtx;
        storyCtx.roomManager = roomManager;
        storyCtx.storyView = storyView;
        storyCtx.stageOverlay = stageOverlay;
        storyCtx.currentRoom = [this] { return currentRoom; };
        storyCtx.inventoryIds = [this]() -> QStringList { return inventory; };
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
            castView->start();
        };
        storyDirector = new StoryDirector(std::move(storyCtx), this);

        const QString storyFile = resolveAssetPath("assets/story/plots.json");
        const QString storyOpening = storyFile.isEmpty()
            ? resolveAssetPath("assets/story/opening.json") : storyFile;
        if (!storyOpening.isEmpty()) {
            storyDirector->loadCatalog(QFileInfo(storyOpening).absolutePath());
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

    ui->statusbar->setStyleSheet(
        "QStatusBar { background-color: #101013; color: #8f8f98;"
        "  border-top: 1px solid #26262c; }"
        "QStatusBar::item { border: none; }");
    fpsLabel = new QLabel();
    fpsLabel->setFont(QFont("Times New Roman", 15));
    fpsLabel->setStyleSheet("color: #8f8f98; background: transparent;");
    fpsLabel->setText("114514");
    ui->statusbar->insertWidget(0, fpsLabel);

    saveController = new SaveController(*this);
    DevHooks::startup(*this);

    auto resolveRoomName = [this](const QString &roomId) -> QString {
        if (roomManager != nullptr) {
            if (Room *room = roomManager->room(roomId))
                return roomDisplayLabel(room->def);
        }
        return roomId;
    };
    const QString cgDir = !charaDir.isEmpty()
        ? QFileInfo(charaDir).dir().filePath(QStringLiteral("cg")) : QString();
    titleView = new TitleView(cgDir, resolveRoomName, rootStack);
    rootStack->addWidget(titleView);
    const QString castFile = resolveAssetPath("assets/story/cast.txt");
    castView = new CastView(cgDir, castFile, rootStack);
    rootStack->addWidget(castView);
    connect(castView, &CastView::finished, this, [this] {
        if (titleView != nullptr)
            rootStack->setCurrentWidget(titleView);
        else
            rootStack->setCurrentIndex(0);
    });
    connect(titleView, &TitleView::newGameRequested, this, [this] {
        rootStack->setCurrentIndex(0);
        if (storyDirector != nullptr)
            storyDirector->startIntro();
    });
    connect(titleView, &TitleView::loadSlotRequested, this, [this](const QString &path) {
        rootStack->setCurrentIndex(0);
        QString error;
        if (loadGame(path, &error))
            showGameNotice(QStringLiteral("存档已读取。"), 1800);
        else
            showGameNotice(error.isEmpty() ? QStringLiteral("读取失败。") : error, 2600);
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
        || qEnvironmentVariableIsSet("PIG4_SKIP_TITLE");

    if (skipTitle) {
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
    } else if (!target.pickupItem.isEmpty()) {
        const Item *item = itemDb.item(target.pickupItem);
        prompt = QStringLiteral("[F] 拾取 ")
               + (item != nullptr ? item->name() : target.pickupItem);
    } else if (!target.prompt.isEmpty()) {
        prompt = QStringLiteral("[F] ") + target.prompt;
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

    if (!target.story.isEmpty()) {
        if (!target.storyPlayed) {
            target.storyPlayed = true;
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

    if (dialogueBar != nullptr)
        dialogueBar->clearLine();

    setHoveredTarget(-1);
    stage->interactionPrompt.clear();
    stage->interactionHover = false;
    stage->reticleVisible = false;
    player.resetInput();

    if (sidebar != nullptr)
        sidebar->setAttribute(Qt::WA_TransparentForMouseEvents, content->blocksSidebar());

    stageOverlay->setContent(content);
}

void MainWindow::hideOverlay(OverlayContent *content)
{
    if (content == nullptr || stageOverlay == nullptr)
        return;
    if (stageOverlay->content() != content)
        return;

    stageOverlay->takeContent();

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
    if (puzzle == nullptr || stageOverlay == nullptr || !puzzle->targetable())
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

    auto resolveRoomName = [this](const QString &roomId) -> QString {
        if (roomManager != nullptr) {
            if (Room *room = roomManager->room(roomId))
                return roomDisplayLabel(room->def);
        }
        return roomId;
    };

    optionsOverlay = new OptionsOverlay(resolveRoomName, this);
    connect(optionsOverlay, &OverlayContent::closeRequested,
            this, &MainWindow::closeOptionsMenu);
    connect(optionsOverlay, &OptionsOverlay::saveSlotRequested,
            this, [this](const QString &path) {
        closeOptionsMenu();
        QString error;
        if (saveGame(path, &error))
            showGameNotice(QStringLiteral("游戏已保存。"), 1800);
        else
            showGameNotice(error.isEmpty() ? QStringLiteral("保存失败。") : error, 2600);
    });
    connect(optionsOverlay, &OptionsOverlay::loadSlotRequested,
            this, [this](const QString &path) {
        closeOptionsMenu();
        QString error;
        if (loadGame(path, &error))
            showGameNotice(QStringLiteral("存档已读取。"), 1800);
        else
            showGameNotice(error.isEmpty() ? QStringLiteral("读取失败。") : error, 2600);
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

void MainWindow::updateFpsLabel()
{
    if (fpsLabel == nullptr || stage == nullptr)
        return;
    fpsLabel->setText(QString::asprintf(
        "%.1f fps (render %.0f us, total %.0f us)",
        1e6 / stage->avgFrameTime, stage->avgRenderTime, stage->avgFrameTime));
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

void MainWindow::updateFrame()
{
    if (stageOverlay != nullptr && stageOverlay->hasContent()) {
        updateFpsLabel();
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
        updateFpsLabel();
        stage->updateFrame();
        maybeRefreshDebugOverlay();
        return;
    }

    player.stepMovement(stage, camera);
    updateFpsLabel();
    stage->updateFrame();

    if (roomManager != nullptr) {
        if (Room *r = roomManager->roomAt(camera->camInfo.pos);
            r != nullptr && r->def.id != currentRoom) {
            currentRoom = r->def.id;
            updateRoomUi();
        }
        roomManager->tickTextureStreaming();
    }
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

    if (evt->key() >= Qt::Key_1 && evt->key() <= Qt::Key_5) {
        selectInventoryPage(evt->key() - Qt::Key_1);
        return;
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
