#include "mainwindow.h"
#ifdef Q_OS_WASM
#include <QWindow>
#endif
#include "inputmode.h"
#include "gamesession.h"
#include "inventorywidget.h"
#include "photowidget.h"
#include "./ui_mainwindow.h"

#include "albumview.h"
#include "debugoverlayinfo.h"
#include "dev/devhooks.h"
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
#include "touchcontrols.h"
#include <QScreen>
#endif
#ifdef PIG4_FRAME_PROBE
#include "dev/frameprobe.h"
#endif
#include "dialoguepanel.h"
#include "door.h"
#include "doorsystem.h"
#include "elevatorsystem.h"
#include "itemui.h"
#include "castview.h"
#include "map/mapview.h"
#include "notesview.h"
#include "optionsui.h"
#include "parallel_render.h"
#include "overlayui.h"
#include "puzzle/views/keypad/keypadpuzzle.h"
#include "titleview.h"
#include "puzzle.h"
#include "puzzle/views/gas/gaspuzzle.h"
#include "puzzleui.h"
#include "room.h"
#include "roommanifest.h"
#include "saveslot.h"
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
#include <QWindow>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include "androidvsync.h"

namespace {

#ifdef Q_OS_ANDROID
qint64 mainThreadCpuNs()
{
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

struct MainThreadCpuScope {
    explicit MainThreadCpuScope(double &d)
        : t0(mainThreadCpuNs()), dst(d) {}
    qint64 t0;
    double &dst;
    ~MainThreadCpuScope()
    {
        const double ms = (mainThreadCpuNs() - t0) / 1e6;
        dst = dst > 0.0 ? dst * 0.85 + ms * 0.15 : ms;
    }
};
#endif

// 短暂占用场景输入，避免搜索中跨门、切换背包或重复按 F。
class RoomActionOverlay final : public OverlayContent
{
public:
    using OverlayContent::OverlayContent;
    bool blocksSidebar() const override { return true; }
};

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
    , session(std::make_unique<GameSession>(*this))
{
    ui->setupUi(this);
    ui->centralwidget->setStyleSheet(QStringLiteral("QWidget#centralwidget { background-color: #000000; }"));
    this->setWindowTitle("泞之翼 2");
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

    sidebar = new GameSidebar(itemDb, frameContent);
    inventory = sidebar->inventory();
    mainRow->addWidget(sidebar, 0);

    rootStack->addWidget(frameContent);

    auto *centralLayout = new QVBoxLayout(ui->centralwidget);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    auto *host = new AspectFrameHost(rootStack, 60, sidebar->width(), 1.5, ui->centralwidget);
    centralLayout->addWidget(host, 1);
    connect(sidebar, &GameSidebar::mapRequested, this, &MainWindow::openMap);
    connect(inventory, &InventoryWidget::inspectRequested, this, &MainWindow::openItemDetail);
    connect(inventory, &InventoryWidget::closeDetailRequested, this, &MainWindow::closeItemDetail);
    connect(inventory, &InventoryWidget::selectionChanged, this, &MainWindow::refreshHoveredPrompt);
    connect(inventory, &InventoryWidget::noticeRequested, this,
            [this](const QString &text) { showGameNotice(text); });
    connect(inventory, &InventoryWidget::itemGranted, this, [this](const QString &id) {
        // 取回临时放入机关的道具不算新奖励。
        const QString fact = QStringLiteral("got.") + id;
        if (!worldState.hasFact(fact)) session->requestAutoSave();
        worldState.setFact(fact);
    });
    connect(inventory, &InventoryWidget::contentsChanged, this, [this](bool gameplay) {
        if (camera && session->rooms()) {
            camera->camInfo.flashlightRange = inventory->contains("flashlight_with_battery")
                ? 55.0f * session->rooms()->building().scale : 0.0f;
        }
        if (gameplay && session->story()) session->story()->checkRoomTriggers();
    });
    photoWidget = new PhotoWidget(stage);
    connect(photoWidget, &PhotoWidget::noticeRequested, this, &MainWindow::showGameNotice);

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

            if (usesTouchControls())
                return;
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
#if (defined(Q_OS_ANDROID) || defined(Q_OS_WASM)) && !defined(PIG4_FRAME_PROBE)
    if (usesTouchControls()) {
        touchControls = new TouchControls(stage, player, dialogueBar);
        connect(touchControls, &TouchControls::interactRequested, this, &MainWindow::interactHovered);
    }
#endif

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

    auto &itemViewContext = inventory->context();
    itemViewContext.hasFact = [this](const QString &fact) { return worldState.hasFact(fact); };
    itemViewContext.showNotice = [this](const QString &text, int ms) {
        showGameNotice(text, ms);
    };
    itemViewContext.publishEvent = [this](const QString &event) {
        if (session->rooms() != nullptr && !event.isEmpty())
            session->rooms()->events().publish(event);
    };
    worldState.registerResolver(QStringLiteral("completed"),
        [](const QStringList &parts) {
            return parts.size() == 2 && SaveSlotStore::hasEnding(parts.at(1));
        });
    worldState.registerResolver(QStringLiteral("item"),
        [this](const QStringList &parts) {
            return parts.size() == 2 && inventory->contains(parts.at(1));
        });
    worldState.registerResolver(QStringLiteral("selected"),
        [this](const QStringList &parts) {
            return parts.size() == 2 && inventory->selectedId() == parts.at(1);
        });
    worldState.registerResolver(QStringLiteral("here"),
        [this](const QStringList &parts) {
            return parts.size() == 2 && currentRoom == parts.at(1);
        });
    connect(&mapState, &MapState::roomVisited, this, [this](const QString &roomId) {
        worldState.setFact(QStringLiteral("visited.") + roomId);
    });

    storyView = new StoryView(stage);
    connect(storyView, &StoryView::shakeOffsetChanged, stage, [this](qreal offset) {
        storyOffsetY = offset;
        updateSceneShake();
        stage->update();
    });
    const QString charaDir = resolveAssetPath("assets/chara");
    if (!charaDir.isEmpty()) {
        storyView->setPortraitDirectory(charaDir);
        storyView->setCgDirectory(QFileInfo(charaDir).dir().filePath(QStringLiteral("cg")));
    }
    storyView->hide();

    connect(stageOverlay, &StageOverlay::closeRequested, this, [this] {
        QWidget *content = stageOverlay->content();
        if (content == inventory->detail())
            closeItemDetail();
        else if (content == storyView)
            storyView->fastForward();
        else if (content == activePuzzleView)
            closePuzzle();
        else if (auto *panel = qobject_cast<OverlayContent *>(content))
            emit panel->closeRequested();
    });

    resize(1200, 760);

    gameSettings = GameSettings::load();
#ifdef Q_OS_ANDROID
    // Create the automatic pool before pinning the GUI thread or opening ADPF.
    // New native threads inherit their creator's affinity.
    applyRenderThreads();
#else
    if (gameSettings.renderThreads < 0 || gameSettings.renderThreads > maxRenderThreads())
        gameSettings.renderThreads = 0;
    requestRenderThreads(gameSettings.renderThreads);
#endif
    player.setLookSensitivity(float(gameSettings.mouseSensitivity));
    debugOverlay->setVisible(gameSettings.debugInfo);
    qDebug() << "settings: sensitivity" << gameSettings.mouseSensitivity
             << "fps limit" << gameSettings.fpsLimit;

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateFrame);
#ifdef Q_OS_ANDROID
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this] {
        // The allowed cpuset can change in both directions.
        frameHints.stop();
        cpuAffinity.reset();
    });
#endif
#if defined(Q_OS_ANDROID) && !defined(PIG4_FRAME_PROBE)
    vsync = std::make_unique<AndroidVsync>(this);
    vsync->setFpsLimit(gameSettings.fpsLimit);
#else
    timer->start(fpsIntervalMs(gameSettings.fpsLimit));
#endif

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

    // 底部状态栏只曾用来放 fps 文本，现已由 F3 显示实际帧率。
    ui->statusbar->hide();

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
        session->requestGameEntry(GameSession::GameEntry::NewGame);
    });
    connect(titleView, &TitleView::timelineLoadRequested, this,
            [this](const QString &slotId, int nodeId) {
        session->requestGameEntry(GameSession::GameEntry::Load, slotId, nodeId);
    });
    connect(titleView, &TitleView::timelineStorageChanged, this, [this] {
        photoWidget->sweepOrphans();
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

    session->start(skipTitle);
}

std::unique_ptr<StoryDirector> MainWindow::createStoryDirector()
{
    StoryDirector::Context storyCtx;
    storyCtx.roomManager = session->rooms();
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
    storyCtx.grantItem = [this](const QString &id) { inventory->addItem(id); };
    storyCtx.consumeItem = [this](const QString &id) { inventory->removeItem(id); };
    storyCtx.teleportPlayer = [this](const Vec3 &pos, const std::optional<Vec3> &lookAt) {
        hasSavedStoryCamera = false;
        player.teleport(stage, camera, pos, lookAt);
        setHoveredTarget(-1);
        if (session->rooms() != nullptr) {
            if (Room *r = session->rooms()->roomAt(pos))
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
        // 跨房间切镜仅切换可见场景，不触发到访、碰撞、单向门等入房逻辑。
        if (session->rooms()) {
            if (Room *shot = session->rooms()->roomAt(pos))
                session->rooms()->updateRenderRooms(shot->def.id);
        }
        setHoveredTarget(-1);
    };
    storyCtx.resetStoryCamera = [this]() {
        if (!hasSavedStoryCamera || camera == nullptr)
            return;
        hasSavedStoryCamera = false;
        player.applyWorldTransform(stage, camera, savedStoryCamera);
        if (session->rooms())
            session->rooms()->updateRenderRooms(currentRoom);
        setHoveredTarget(-1);
    };
    storyCtx.showCast = [this]() {
        session->cancelAutoSave();
        if (castView == nullptr || rootStack == nullptr)
            return;
        rootStack->setCurrentWidget(castView);
        updateMouseCapture();
        castView->start();
    };
    storyCtx.returnToTitle = [this]() {
        session->cancelAutoSave();
        if (rootStack != nullptr && titleView != nullptr)
            rootStack->setCurrentWidget(titleView);
        updateMouseCapture();
    };
    storyCtx.clearInventory = [this]() {
        inventory->restore({}, -1);
        photoWidget->clearPhotos();
    };
    storyCtx.resetMap = [this]() {
        for (const QString &room : mapState.visitedRooms())
            worldState.setFact("visited." + room, false);
        mapState.clear();
    };
    storyCtx.playerEye = [this]() {
        return camera != nullptr ? camera->camInfo.pos : Vec3{};
    };
    storyCtx.markerVisible = [this](const QString &id) {
        const auto *target = session->rooms()->findInteractableById(id);
        if (!target || !target->room || target->room->def.id != currentRoom)
            return false;
        // 烘焙在房间内的图案只需要一个视线触发点，不必另外叠图。
        const GameObject *point = target->sprite;
        if (!point)
            point = target->hotspot;
        if (!point)
            return false;
        const auto &cam = camera->camInfo;
        const Vec3 to = point->getGlobalTransform().translation - cam.pos;
        const float depth = to.dot(cam.frame.axisZ);
        // 原作切到特写机位。这里让字进入画面中部即可，不用准星点中。
        if (depth <= 0
            || std::abs(to.dot(cam.frame.axisX)) * cam.focalLength > 0.35f * cam.screenSize.x * depth
            || std::abs(to.dot(cam.frame.axisY)) * cam.focalLength > 0.35f * cam.screenSize.y * depth)
            return false;
        const float distance = to.len();
        const auto hit = stage->raytestStatic({cam.pos, to / distance});
        return !hit.hit || hit.dis + 0.2f >= distance;
    };
    storyCtx.gameActive = [this]() {
        return session->ready() && rootStack->currentIndex() == 0;
    };
    return std::make_unique<StoryDirector>(std::move(storyCtx), this);
}

MainWindow::~MainWindow()
{
#ifdef Q_OS_ANDROID
    vsync.reset();
#endif
    qApp->removeEventFilter(this);
    session.reset();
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
    const QList<InteractTarget> &targets = session->rooms() != nullptr
        ? session->rooms()->interactables() : emptyInteractTargets();
    if (session->rooms() == nullptr || index < 0 || index >= targets.size())
        index = -1;

    if (index != hoveredTarget) {
        if (session->rooms() != nullptr && hoveredTarget >= 0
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

    const QList<InteractTarget> &targets = session->rooms() != nullptr
        ? session->rooms()->interactables() : emptyInteractTargets();
    if (hoveredTarget < 0 || hoveredTarget >= targets.size()) {
        const auto action = selectedRoomAction();
        stage->interactionPrompt = action.finish ? action.prompt : QString();
        if (!usesTouchControls() && action.finish)
            stage->interactionPrompt.prepend(QStringLiteral("[F] "));
        stage->interactionHover = false;
        return;
    }

    const InteractTarget &target = targets[hoveredTarget];
    QString prompt;
    if (target.puzzle != nullptr) {
        const QString text = target.puzzle->promptAt(target.id, inventory->selectedId());
        if (text.isEmpty()) {
            stage->interactionPrompt.clear();
            stage->interactionHover = true;
            return;
        }
        prompt = QStringLiteral("[F] ") + text;
    } else if (target.door != nullptr && session->rooms() != nullptr
               && session->rooms()->doorSystem() != nullptr) {
        prompt = session->rooms()->doorSystem()->query(
            target.door, inventory->selectedId(), currentRoom).prompt;
    } else if (target.room != nullptr
               && target.room->def.id == QLatin1String("room_pool")
               && target.id == QLatin1String("water")
               && worldState.hasFact("event.paper.unfolded")
               && inventory->selectedId() == QLatin1String("paper")) {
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

    if (usesTouchControls() && prompt.startsWith(QStringLiteral("[F] ")))
        prompt.remove(0, 4);
    stage->interactionPrompt = prompt;
    stage->interactionHover = true;
}

void MainWindow::updateInteraction()
{
    if (stage == nullptr || camera == nullptr)
        return;
    if (session->rooms() == nullptr) {
        setHoveredTarget(-1);
        return;
    }

    const QList<InteractTarget> &targets = session->rooms()->interactables();
    const int cw = camera->camInfo.width * tileSize;
    const int ch = camera->camInfo.height * tileSize;
    const Ray ray = camera->pixelToRay(cw / 2, ch / 2);

    const StaticRayHit staticHit = stage->raytestStatic(ray);
    float bestDis = staticHit.hit ? staticHit.dis : 1e30f;
    constexpr float surfaceTolerance = 0.2f;

    int best = -1;
    for (int i = 0; i < targets.size(); ++i) {
        if (targets[i].collected)
            continue;
        if (!targetAvailable(targets[i]))
            continue;
        if (targets[i].puzzle != nullptr && !targets[i].puzzle->targetableAt(targets[i].id))
            continue;
        float dis = 0.0f;
        if (raycastTarget(targets[i], ray, dis) && dis <= targets[i].maxInteractDistance
            && dis <= bestDis + surfaceTolerance) {
            bestDis = std::min(bestDis, dis);
            best = i;
        }
    }

    setHoveredTarget(best);
}

bool MainWindow::targetAvailable(const InteractTarget &target) const
{
    if (target.storyPlayed && !target.story.isEmpty() && target.notice.isEmpty())
        return false;
    if (target.hotspot && target.hotspot->objectName().startsWith("PH_TRIG_")
        && target.story.isEmpty() && target.prompt.isEmpty() && target.pickupItem.isEmpty())
        return false;
    if (target.room == nullptr)
        return true;
    if (target.room->def.flashlightOnly && camera->camInfo.flashlightRange <= 0.0f
        && !(currentRoom == QLatin1String("room_402") && target.id == QLatin1String("4N_402")))
        return false;
    const QString &room = target.room->def.id;
    // 原版隐藏物品：日记第 2 页 -> 302 枕头下的金币；第 10 页 -> 401 衣服里的钥匙。
    if (room == QLatin1String("room_302") && target.id == QLatin1String("pillow"))
        return worldState.hasFact("event.diary.page.2") && !worldState.hasFact("got.coin");
    if (room == QLatin1String("room_401") && target.id == QLatin1String("dress"))
        return worldState.hasFact("event.diary.page.10") && !worldState.hasFact("got.key_4");
    return true;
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
        dialogueBar->showNotice(text, durationMs, activePuzzleView != nullptr);
}

void MainWindow::updateRoomUi(const QString &passageFrom)
{
    if (!currentRoom.isEmpty())
        mapState.markVisited(currentRoom);
    if (session->rooms() != nullptr) {
        session->rooms()->updateRenderRooms(currentRoom);
        session->rooms()->updateCollisionRooms(currentRoom);
        for (Puzzle *puzzle : session->rooms()->puzzles())
            puzzle->onRoomEntered(currentRoom);
        if (DoorSystem *ds = session->rooms()->doorSystem()) {
            ds->onRoomEntered(currentRoom);
            // 两扇门的模型分属不同房间，站在明亮的客房里看自己的门时才用烘焙光。
            auto lightDoor = [this](Door *door, const QString &bedroom) {
                if (!door)
                    return;
                const bool dark = currentRoom != bedroom;
                door->forEach([dark](MeshActor *actor) {
                    if (dark)
                        actor->shaderConfigOverride |= ShaderConfig::FlashlightSurface;
                    else
                        actor->shaderConfigOverride &= ~ShaderConfig::FlashlightSurface;
                });
            };
            lightDoor(ds->findDoor(QStringLiteral("room_401"), QStringLiteral("4n")),
                      QStringLiteral("room_401"));
            lightDoor(ds->findDoor(QStringLiteral("room_4ncorridor"), QStringLiteral("4N_402")),
                      QStringLiteral("room_402"));
        }
    }
    if (session->story() != nullptr) {
        if (!passageFrom.isEmpty() && passageFrom != currentRoom)
            session->story()->onRoomCrossed(passageFrom, currentRoom);
        session->story()->checkRoomTriggers();
    }
    if (roomLabel == nullptr)
        return;
    if (currentRoom.isEmpty()) {
        roomLabel->clear();
        return;
    }

    if (session->rooms() != nullptr) {
        if (Room *room = session->rooms()->room(currentRoom)) {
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

ItemRoomAction MainWindow::selectedRoomAction() const
{
    if (!session->rooms() || !session->rooms()->room(currentRoom) || player.inPortalTransition()
        || !stageOverlay || stageOverlay->hasContent() || (metaOverlay && metaOverlay->hasContent()))
        return {};
    const Item *item = itemDb.item(inventory->selectedId());
    return item ? item->roomAction() : ItemRoomAction{};
}

void MainWindow::useItemInRoom()
{
    const auto action = selectedRoomAction();
    if (!action.finish)
        return;
    auto *overlay = new RoomActionOverlay(stageOverlay);
    showOverlay(overlay);
    showGameNotice(action.progress, action.durationMs);
    QTimer::singleShot(action.durationMs, Qt::PreciseTimer, overlay,
        [this, overlay, action, room = currentRoom, id = inventory->selectedId()] {
            overlay->deleteLater();
            if (stageOverlay->content() != overlay)
                return;
            hideOverlay(overlay);
            if (currentRoom == room && inventory->selectedId() == id)
                action.finish(room, worldState, inventory->context());
            refreshHoveredPrompt();
        });
}

void MainWindow::interactHovered()
{
    if (session->rooms() == nullptr)
        return;
    if (hoveredTarget < 0) {
        useItemInRoom();
        return;
    }
    QList<InteractTarget> &targets = session->rooms()->interactables();
    if (hoveredTarget >= targets.size())
        return;
    InteractTarget &target = targets[hoveredTarget];
    if (target.collected)
        return;

    if (target.puzzle != nullptr) {
        if (!target.puzzle->targetableAt(target.id))
            return;
        target.puzzle->interactAt(target.id, inventory->selectedId());
        if (!target.puzzle->targetableAt(target.id))
            setHoveredTarget(-1);
        return;
    }

    if (target.door != nullptr && session->rooms()->doorSystem() != nullptr) {
        // 解锁仍是独立的一步，只有真正准备推开门窗时才询问。
        if (session->story() && !target.door->isLocked() && !target.door->isOpen()
            && session->story()->confirmDangerousDoor(target.door))
            return;
        QString notice;
        const auto action = session->rooms()->doorSystem()->interact(
            target.door, inventory->selectedId(), currentRoom, &notice);
        if (!notice.isEmpty()) {
            showGameNotice(notice);
            return;
        }
        if (action == DoorSystem::Action::Unlock) {
            // d70 使用的是研究室的 49 号卡，和泳池的 20 号卡不能互换。
            if (target.door->lockId() == "loop_keycard" && currentRoom != target.door->lockDirectRoom())
                inventory->removeItem("loop_keycard");
            showGameNotice(QStringLiteral("门锁解除"));
            if (session->rooms() != nullptr) {
                const QString roomId = target.room != nullptr
                    ? target.room->def.id : currentRoom;
                session->rooms()->events().publish(
                    QStringLiteral("door.unlocked.") + roomId
                    + QLatin1Char('.') + target.id);
                if (session->story())
                    session->story()->checkRoomTriggers();
            }
            return;
        }
        if (action == DoorSystem::Action::Climb) {
            const PortalDef *portal =
                player.usablePortal(session->rooms(), currentRoom, target);
            if (portal != nullptr) {
                if (player.startPortalTransition(session->rooms(), camera,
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
        // 原作 Item.getItem 单独检查水中取物。绝缘靴只保护踩水，不保护手。
        if (target.pickupItem == "key_7" && target.room && target.room->def.id == "room_locker"
            && !worldState.hasFact("event.puzzle_electro.solved")) {
            showGameNotice(worldState.hasFact("flag.known.ruxin")
                ? "水里带电，如心不敢触碰水里的东西。"
                : "水里带电，丹不敢触碰水里的东西。");
            return;
        }
        const Item *item = itemDb.item(target.pickupItem);
        const QString name = item != nullptr ? item->name() : target.pickupItem;
        inventory->addItem(target.pickupItem);
        if (target.room != nullptr) {
            worldState.setFact(QStringLiteral("taken.")
                + target.room->def.id + QLatin1Char('.') + target.id);
        }
        if (target.sprite != nullptr)
            target.sprite->setRenderVisible(false);
        target.collected = true;
        setHoveredTarget(-1);
        qDebug() << "picked up:" << target.pickupItem
                 << "inventory size:" << inventory->count();
        showGameNotice(QStringLiteral("获得 ") + name);
        if (session->rooms() != nullptr) {
            session->rooms()->events().publish(
                QStringLiteral("pickup.") + target.pickupItem);
        }
        return;
    }

    if (target.room != nullptr
        && target.room->def.id == QLatin1String("room_pool")
        && target.id == QLatin1String("water")
        && worldState.hasFact("event.paper.unfolded")
        && inventory->selectedId() == QLatin1String("paper")) {
        inventory->removeItem(QStringLiteral("paper"));
        inventory->addItem(QStringLiteral("paper_wet"));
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

    if (content->hidesSidebar()) sidebar->hide();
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
    if (content->hidesSidebar()) sidebar->show();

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
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    if (touchControls) {
        if (metaOpen || stageOpen)
            touchControls->cancel();
        touchControls->setVisible(!metaOpen && !stageOpen);
    }
#endif
}

void MainWindow::openAlbum()
{
    if (metaOverlay == nullptr || metaOverlay->hasContent())
        return;
    if (!metaOverlayAllowed()) {
        showGameNotice(QStringLiteral("先关闭当前界面。"), 1600);
        return;
    }

    auto *view = photoWidget->createAlbum();
    connect(view, &OverlayContent::closeRequested, this, &MainWindow::closeMetaOverlay);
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

    auto *view = new NotesView(session->notesPath());
    connect(view, &OverlayContent::closeRequested,
            this, &MainWindow::closeMetaOverlay);
    showMetaOverlay(view);
}

void MainWindow::takePhoto()
{
    if ((metaOverlay != nullptr && metaOverlay->hasContent())
        || !metaOverlayAllowed()) {
        showGameNotice(QStringLiteral("先关闭当前界面。"), 1600);
        return;
    }
    const Room *room = session->rooms() ? session->rooms()->room(currentRoom) : nullptr;
    photoWidget->capture(currentRoom, room ? roomDisplayLabel(room->def) : QString());
}

void MainWindow::bindPuzzles()
{
    if (session->rooms() == nullptr)
        return;

    for (Puzzle *puzzle : session->rooms()->puzzles()) {
        if (auto *rack = dynamic_cast<GasPuzzle *>(puzzle)) {
            auto *doors = session->rooms()->doorSystem();
            rack->bindEntrances(doors->findDoor("room_4ncorridor", "4N_402"),
                                doors->findDoor("room_402", "window_1"));
        }
        connect(puzzle, &Puzzle::openViewRequested, this, [this, puzzle](const QString &marker) {
            openPuzzle(puzzle, marker);
        });
        connect(puzzle, &Puzzle::closeViewRequested, this, [this, puzzle] {
            if (activePuzzle == puzzle)
                closePuzzle();
        });
        connect(puzzle, &Puzzle::eventPublished, this,
                [this](const QString &event) {
            if (session->rooms() != nullptr && !event.isEmpty())
                session->rooms()->events().publish(event);
        });
        connect(puzzle, &Puzzle::noticeRequested, this,
                [this](const QString &text, int durationMs) {
            if (!text.isEmpty())
                showGameNotice(text, durationMs);
        });
        connect(puzzle, &Puzzle::itemGranted, inventory, &InventoryWidget::addItem);
        connect(puzzle, &Puzzle::itemConsumed, inventory, &InventoryWidget::removeItem);
    }
}

void MainWindow::openPuzzle(Puzzle *puzzle, const QString &marker)
{
    if (puzzle == nullptr || stageOverlay == nullptr || puzzle->isDisplay())
        return;
    const QString source = marker.isEmpty() ? puzzle->markerId() : marker;
    if (!puzzle->targetableAt(source) || stageOverlay->hasContent())
        return;
    if (session->elevator() != nullptr && !session->elevator()->canOpenPuzzle(puzzle))
        return;

    PuzzleView *view = puzzle->createView(stageOverlay, source);
    if (view == nullptr) {
        showGameNotice(QStringLiteral("这个机关还没有实现。"));
        return;
    }

    activePuzzle = puzzle;
    activePuzzleView = view;
    if (session->elevator() != nullptr)
        session->elevator()->attachOpenPanel(puzzle);

    connect(view, &PuzzleView::closeRequested, this, &MainWindow::closePuzzle);
    connect(view, &PuzzleView::appearanceChanged, puzzle,
            [puzzle, source](const QImage &image) { puzzle->setWorldTexture(source, image); });
    view->syncAppearance();
    showOverlay(view);
    qDebug() << "puzzle open:" << source;
}

void MainWindow::closePuzzle()
{
    if (session->elevator() != nullptr)
        session->elevator()->detachOpenPanel();
    activePuzzle = nullptr;

    PuzzleView *view = activePuzzleView;
    activePuzzleView = nullptr;
    if (view != nullptr) {
        hideOverlay(view);
        view->deleteLater();
    }
    qDebug() << "puzzle closed";
}

// 地图和设置都是临时全屏页，统一处理 Escape、遮挡和释放。
void MainWindow::showPanel(OverlayContent *view)
{
    connect(view, &OverlayContent::closeRequested, this, [this, view] {
        hideOverlay(view);
        view->deleteLater();
    });
    showOverlay(view);
}

void MainWindow::openMap()
{
    if (session->rooms() && camera && !stageOverlay->hasContent())
        showPanel(new MapView(session->rooms(), camera, &mapState, this));
}

void MainWindow::openOptionsMenu()
{
    if (stageOverlay->hasContent()) return;
    auto *menu = new OptionsOverlay(gameSettings, this);
    connect(menu, &OptionsOverlay::debugInfoChanged, this, &MainWindow::setDebugInfoEnabled);
    connect(menu, &OptionsOverlay::timelineRequested, this, [this, menu] {
        emit menu->closeRequested();
        session->openSaveTimeline();
    });
    connect(menu, &OptionsOverlay::sensitivityChanged, this, [this](double sensitivity) {
        player.setLookSensitivity(float(sensitivity));
    });
    connect(menu, &OptionsOverlay::fpsLimitChanged, this, [this](int limit) {
#ifdef Q_OS_ANDROID
        if (vsync)
            vsync->setFpsLimit(limit);
        else
#endif
            timer->start(fpsIntervalMs(limit));
    });
    connect(menu, &OptionsOverlay::quitRequested, this, &QWidget::close);
    showPanel(menu);
}

void MainWindow::openItemDetail()
{
    if (!stageOverlay->hasContent() && inventory->prepareDetail())
        showOverlay(inventory->detail());
}

void MainWindow::closeItemDetail()
{
    hideOverlay(inventory->detail());
    inventory->clearDetail();
}

void MainWindow::playStoryRequest(const QString &request)
{
    if (session->story() != nullptr)
        session->story()->playRequest(request);
}

void MainWindow::setDebugInfoEnabled(bool enabled)
{
    gameSettings.debugInfo = enabled;
    if (auto *options = qobject_cast<OptionsOverlay *>(stageOverlay->content()))
        options->setDebugInfoChecked(enabled);
    debugOverlay->setVisible(enabled);
    if (enabled) {
        lastDebugUpdateMs = 0;
        updateDebugOverlay();
        // Keep modal content above the HUD, including the options checkbox.
        if (!stageOverlay->hasContent() && !metaOverlay->hasContent())
            debugOverlay->raise();
    }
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
    snap.roomManager = session->rooms();
    snap.currentRoom = currentRoom;
    snap.roomLabelText = roomLabel != nullptr ? roomLabel->text() : QString();
    snap.hoveredTarget = hoveredTarget;
    snap.inventoryCount = int(inventory->count());
    snap.inventoryIndex = inventory->index();
    snap.inventoryPage = inventory->page();
    snap.world = &worldState;
    snap.actualFps = actualFps;
#ifdef Q_OS_ANDROID
    snap.mainCpuMs = mainCpuMs;
    snap.adpf = frameHints.status() + QLatin1Char('\n') + cpuAffinity.status();
#endif
    if (inventory->index() >= 0 && inventory->index() < inventory->count()) {
        const QString id = inventory->selectedId();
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
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM) || defined(PIG4_FRAME_PROBE)
    // Touch uses drag look. An unattended benchmark must not grab the cursor.
    return false;
#else
    if (stage == nullptr || rootStack == nullptr)
        return false;
    if (!isVisible() || !isActiveWindow())
        return false;
    if (!session->ready() || rootStack->currentIndex() != 0) {
        return false;
    }
    if (stageOverlay != nullptr && stageOverlay->hasContent()
        && !(activePuzzleView && activePuzzleView->usesMouseLook()))
        return false;
    if (metaOverlay != nullptr && metaOverlay->hasContent())
        return false;
    return true;
#endif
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

#ifdef Q_OS_ANDROID
bool MainWindow::event(QEvent *event)
{
    if (event->type() != QEvent::UpdateRequest)
        return QMainWindow::event(event);
    // Like Stage3D, include the letterbox margins in the Android backing-store
    // flush. The title and its subpages don't run the Stage3D frame loop.
    if (titleView && titleView->isVisible())
        update();

    // Stage3D schedules an asynchronous full-window repaint. Include the widget
    // composition and backing-store flush, but not the wait for the next timer.
    const bool handled = QMainWindow::event(event);
    frameHints.finishFrame();
    return handled;
}
#endif

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    auto *input = windowHandle();
#ifdef Q_OS_WASM
    if (inputWindow) input = inputWindow;
#endif
    if (touchControls && watched == input && touchControls->handleWindowEvent(event))
        return true;
#endif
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
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        if (touchControls && event->type() == QEvent::WindowDeactivate)
            touchControls->cancel();
#endif
        updateMouseCapture();
    }

    if (watched == stage && event->type() == QEvent::Resize) {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        if (touchControls && touchControls->geometry() != stage->rect()) {
            touchControls->cancel();
            touchControls->setGeometry(stage->rect());
        }
#endif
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

void MainWindow::updateSceneShake()
{
    stage->frameOffsetY = storyOffsetY;
    if (!cubeShakeClock.isValid())
        return;

    // MoFang 的“地震”段 [40, 175)，30 fps。上下极值各停留两帧。
    constexpr int offsets[] = {-5, -5, 0, 5, 5, 0};
    const qint64 frame = cubeShakeClock.elapsed() * 30 / 1000;
    if (frame >= 175 - 40) {
        cubeShakeClock.invalidate();
        return;
    }
    stage->frameOffsetY += offsets[frame % 6] / 400.0;
}

void MainWindow::updateFrame()
{
    if (!session->ready() || rootStack->currentWidget() == titleView)
        return;
    if (session->rooms())
        session->rooms()->refreshRenderRoomsIfNeeded();
#ifdef Q_OS_ANDROID
    MainThreadCpuScope cpuTick(mainCpuMs);
#endif
#if defined(Q_OS_ANDROID) && !defined(PIG4_FRAME_PROBE)
    if (stage->isVisible() && QGuiApplication::applicationState() == Qt::ApplicationActive) {
        if (cpuAffinity.requested() != gameSettings.cpuMode) {
            stage->waitForRenderIdle();
            frameHints.stop();
            cpuAffinity.apply(gameSettings.cpuMode);
        }
        // Worker count changes are applied inside drawFrame on the render thread.
        // For uncapped rendering use the display period as the work budget.
        int fps = gameSettings.fpsLimit;
        if (fps <= 0 && screen())
            fps = qRound(screen()->refreshRate());
        frameHints.beginFrame(fps > 0 ? fps : 60);
    } else {
        frameHints.stop();
        if (cpuAffinity.requested() != CpuMode::System)
            cpuAffinity.reset();
    }
#endif
#ifdef PIG4_FRAME_PROBE
    FrameProbe::begin(this, stage, timer);
    FrameProbe::Scope tick(FrameProbe::row.tick);
    FrameProbe::CpuScope tickCpu(FrameProbe::row.tickCpu);
#endif
    updateSceneShake();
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

    // 游戏循环频率。Qt 可能合并多个 update()，实际窗口重绘次数另计。
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    // 原作 jingBao（元件 734）在场景上循环叠加暗红色，立绘和字幕不染色。
    if (worldState.hasFact(QStringLiteral("got.energy_source"))
        && !worldState.hasFact(QStringLiteral("ending.escape"))
        && !worldState.hasFact(QStringLiteral("ending.explosion"))) {
        if (!alarmClock.isValid())
            alarmClock.start();
        static constexpr int alpha[] = {
            7,15,22,29,36,44,51,58,66,73,80,87,95,102,95,
            88,82,75,68,61,54,48,41,34,27,20,14,7,0,0
        };
        stage->sceneTint = QColor(153, 0, 0, alpha[(alarmClock.elapsed() % 1000) * 30 / 1000]);
    } else {
        alarmClock.invalidate();
        stage->sceneTint = Qt::transparent;
    }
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
        if (activePuzzleView && activePuzzleView->usesMouseLook()) {
            activePuzzleView->stepMouseLook(player);
            if (!activePuzzleView || !activePuzzleView->usesMouseLook())
                updateMouseCapture();
        }
        stage->updateFrame();
        DevHooks::updateOverlay(*this);
        return;
    }

    if (player.inPortalTransition()) {
#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
        if (touchControls && !touchControls->isHidden()) {
            touchControls->cancel();
            touchControls->hide();
        }
#endif
        QString arrivedRoom;
        player.stepPortalTransition(camera, &arrivedRoom);
        if (!arrivedRoom.isEmpty()) {
            const QString from = currentRoom;
            currentRoom = arrivedRoom;
            updateRoomUi(from);
        }
        stage->updateFrame();
        maybeRefreshDebugOverlay();
        return;
    }

#if defined(Q_OS_ANDROID) || defined(Q_OS_WASM)
    if (touchControls && touchControls->isHidden())
        touchControls->show();
#endif
    player.stepMovement(stage, camera, frameScale);
    stage->updateFrame();

    if (session->rooms() != nullptr) {
        if (Room *r = session->rooms()->roomAt(camera->camInfo.pos);
            r != nullptr && r->def.id != currentRoom) {
            const QString from = currentRoom;
            currentRoom = r->def.id;
            updateRoomUi(player.flyMode() ? QString() : from);
        }
        session->rooms()->tickTextureStreaming();
    }
    if (session->story() != nullptr)
        session->story()->checkPlayerTriggers();
    session->flushAutoSave();
    updateInteraction();
    if (sidebar != nullptr)
        sidebar->refreshMiniMap();
    maybeRefreshDebugOverlay();

    DevHooks::updateGameplay(*this);
}

void MainWindow::keyPressEvent(QKeyEvent *evt)
{
    if (!session->ready() || (rootStack && rootStack->currentIndex() != 0)) {
        return;
    }

    if (evt->key() == Qt::Key_F3) {
        if (!evt->isAutoRepeat())
            setDebugInfoEnabled(debugOverlay->isHidden());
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
        inventory->cycle(-1);
    else if (evt->key() == Qt::Key_E)
        inventory->cycle(1);
    else if (evt->key() == Qt::Key_F && !evt->isAutoRepeat())
        interactHovered();
}

void MainWindow::keyReleaseEvent(QKeyEvent *evt)
{
    if (!session->ready() || rootStack->currentIndex() != 0) return;
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return;
    player.handleKeyRelease(evt->key());
}

void MainWindow::mousePressEvent(QMouseEvent *evt)
{
    if (!session->ready() || rootStack->currentIndex() != 0) return;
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
    if (!session->ready() || rootStack->currentIndex() != 0) return;
    if (stageOverlay != nullptr && stageOverlay->hasContent())
        return;
    player.handleMouseMove(evt);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *evt)
{
    if (!session->ready() || rootStack->currentIndex() != 0) return;
    player.handleMouseRelease(evt);
}


bool MainWindow::saveGame(const QString &path, QString *errorMessage)
{
    return session->saveGame(path, errorMessage);
}

bool MainWindow::loadGame(const QString &path, QString *errorMessage)
{
    return session->loadGame(path, errorMessage);
}
