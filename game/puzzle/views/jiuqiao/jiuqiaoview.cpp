#include "jiuqiao.h"

#include "itemdrag.h"
#include "itemicons.h"
#include "puzzleui.h"
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolButton>
#include <array>

namespace Jiuqiao
{
namespace
{
// 元件 833 的局部坐标。PH 为正方形，给 255×206 的面板上下留透明边。
constexpr int Size = 460;
constexpr qreal Scale = Size / 255.0;
constexpr qreal Padding = 24.5;
constexpr int OpenFrame = 49;
const QRectF diamond(93, 88.8, 60, 36.3);
const QPolygonF outline{{26, 0}, {228, 0}, {255, 27}, {255, 178},
                        {227, 206}, {28, 206}, {0, 178}, {0, 26}};

// 四个 2×1 矩形各沿斜边切成两槽。绘制和命中共用顶点。
const std::array<QPolygonF, 9> shapes{{
    {{2,0}, {2,1}, {0,0}}, {{0,1}, {0,0}, {2,1}},
    {{0,1}, {1,1}, {0,3}}, {{1,3}, {0,3}, {1,1}},
    {{1,3}, {1,2}, {3,3}}, {{3,2}, {3,3}, {1,2}},
    {{3,2}, {2,2}, {3,0}}, {{2,0}, {3,0}, {2,2}},
    {{1,1}, {2,1}, {2,2}, {1,2}}
}};
const QTransform grid = QTransform::fromTranslate(77.75, 53.35).scale(33.25, 33.25);

QPointF local(const QPoint &pos)
{
    return QPointF(pos) / Scale - QPointF(0, Padding);
}

int hitSlot(const QPoint &pos)
{
    const auto point = grid.inverted().map(local(pos));
    for (int i = Center; i >= 0; --i)
        if (shapes[i].containsPoint(point, Qt::OddEvenFill))
            return i;
    return -1;
}

QImage metal()
{
    QImage image = ItemIcons::imageIcon("jiuqiao_metal.jpg").convertToFormat(QImage::Format_RGB32);
    QPainter p(&image);
    p.setCompositionMode(QPainter::CompositionMode_Multiply);
    p.fillRect(image.rect(), QColor(255, 128, 0));
    return image;
}

void drawBoard(QPainter &p, const QStringList &hints, const QStringList &pieces)
{
    static const QImage surface = metal();
    p.drawImage(QPointF(-68.45, -24.5), surface);
    p.setPen(QPen(Qt::black, 1));
    p.drawPolyline(QPolygonF{{95,35}, {95,71}, {159,71}, {159,35}});
    p.drawPolyline(QPolygonF{{95,172}, {95,137}, {159,137}, {159,172}});
    p.drawPolyline(QPolygonF{{56,71}, {95,71}, {95,137}, {56,137}});
    p.drawPolyline(QPolygonF{{199,71}, {159,71}, {159,137}, {200,137}});

    static const QPointF labels[] = {{94,23}, {31,71}, {31,137}, {94,189},
                                     {161,189}, {229,137}, {229,71}, {161,23}};
    QFont font("Microsoft YaHei");
    font.setPixelSize(21);
    p.setFont(font);
    for (int i = 0; i < Center; ++i)
        p.drawText(QRectF(labels[i] - QPointF(31, 16), QSizeF(62, 32)),
                   Qt::AlignCenter, hints.at(i));

    static const QColor colors[] = {QColor(0xff,0x9c,0x9c), QColor(0xff,0x66,0), Qt::cyan,
        Qt::blue, Qt::red, Qt::yellow, QColor(0x99,0,0xff), Qt::green, QColor(0,0x66,0xff)};
    for (int i = 0; i <= Center; ++i) {
        const auto polygon = grid.map(shapes[i]);
        const int index = ids.indexOf(pieces.at(i));
        p.setBrush(index >= 0 ? colors[index] : QColor(i == Center ? 0x202020 : 0x080808));
        p.setPen(QPen(index < 0 ? QColor(86, 86, 86) : QColor(Qt::black), 1));
        p.drawPolygon(polygon);
        p.setPen(QPen(QColor(255,255,255, index < 0 ? 100 : 200), 0.7));
        p.drawLine(polygon[0], polygon[1]);
        p.drawLine(polygon[0], polygon.last());
    }
}

void drawPanel(QPainter &p, const QStringList &hints, const QStringList &pieces,
               int frame, bool taken, int pulse = 0)
{
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.scale(Scale, Scale);
    p.translate(0, Padding);
    QPainterPath mask;
    mask.addPolygon(outline);
    p.setClipPath(mask);
    if (frame > 14) {
        static const QImage screen = ItemIcons::imageIcon("jiuqiao_screen.jpg");
        static const QImage gem = ItemIcons::imageIcon("energy_source.png");
        p.fillPath(mask, Qt::black);
        p.setOpacity(0.45 + 0.55 * qAbs(pulse - 20) / 20.0);
        p.drawImage(QRectF(-55.64, 3.66, 378.85, 212.15), screen);
        p.setOpacity(1);
        if (!taken)
            p.drawImage(diamond, gem);
    }
    // 元件 834 在第 16 帧开始上移，第 50 帧完全打开。
    if (frame < OpenFrame) {
        p.translate(0, -qMax(0, frame - 14) * 5.94);
        p.setClipPath(mask, Qt::IntersectClip);
        drawBoard(p, hints, pieces);
    }
}

class Board final : public ItemDropZone
{
public:
    using ItemDropZone::ItemDropZone;
    QStringList hints, pieces;
    bool taken = false;
    int frame = 0;
    int pulse = 0;

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        ItemDropZone::dragEnterEvent(event);
        updatePreview(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        ItemDropZone::dragMoveEvent(event);
        updatePreview(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        drawPanel(p, hints, pieces, frame, taken, pulse);
        if (highlighted() && m_preview >= 0) {
            p.setBrush(QColor(255, 209, 92, 82));
            p.setPen(QPen(QColor(255, 209, 92), 1.5));
            p.drawPolygon(grid.map(shapes[m_preview]));
        }
    }

private:
    void updatePreview(const QDropEvent *event)
    {
        int slot = hitSlot(event->position().toPoint());
        if (slot >= 0 && ItemDrag::itemId(event->mimeData()) == ids.at(Center))
            slot = Center;
        else if (slot == Center)
            slot = -1;
        if (slot != m_preview) {
            m_preview = slot;
            update();
        }
    }

    int m_preview = -1;
};

class JiuqiaoView final : public PuzzleView
{
public:
    explicit JiuqiaoView(QWidget *parent) : PuzzleView(parent), m_board(new Board(this))
    {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addStretch();
        m_board->setFixedSize(Size, Size);
        layout->addWidget(m_board, 0, Qt::AlignCenter);
        auto *close = new QToolButton(this);
        close->setText(QStringLiteral("×"));
        close->setStyleSheet("QToolButton {color:white; background:transparent; font-size:26px; border:none;}"
                             "QToolButton:hover {color:#ffd15c;}");
        close->setCursor(Qt::PointingHandCursor);
        auto *side = new QWidget(this);
        side->setFixedHeight(Size);
        auto *column = new QVBoxLayout(side);
        column->setContentsMargins(0, 44, 0, 0);
        column->addWidget(close);
        column->addStretch();
        layout->addWidget(side, 0, Qt::AlignCenter);
        layout->addStretch();
        connect(close, &QToolButton::clicked, this, &PuzzleView::closeRequested);

        m_board->setAcceptedIds(ids);
        m_board->setHitTest([](const QPoint &pos) { return hitSlot(pos) >= 0; });
        connect(m_board, &ItemDropZone::itemDroppedAt, this, [this](const QString &id, QPoint pos) {
            emit viewEvent({"place", {{"slot", hitSlot(pos)}, {"itemId", id}}});
        });
        connect(m_board, &ItemDropZone::clickedAt, this, [this](QPoint pos) {
            if (!m_board->acceptDrops()) {
                if (m_board->frame == OpenFrame && !m_board->taken && diamond.contains(local(pos)))
                    emit viewEvent({"collect", {}});
            } else if (const int slot = hitSlot(pos); slot >= 0) {
                emit viewEvent({"take", {{"slot", slot}}});
            }
        });
        connect(&m_timer, &QTimer::timeout, this, [this] {
            const int elapsed = int(m_clock.elapsed() * 30 / 1000);
            m_board->pulse = elapsed % 40;
            m_board->frame = qMin(OpenFrame, m_startFrame + elapsed);
            m_board->update();
        });
    }

    QWidget *appearanceWidget() const override { return m_board; }

    void applyEvent(const PuzzleViewEvent &event) override
    {
        if (event.type != "setState")
            return;
        m_board->hints = event.payload.value("hints").toStringList();
        m_board->pieces = event.payload.value("slots").toStringList();
        m_board->taken = event.payload.value("taken").toBool();
        const bool solved = event.payload.value("solved").toBool();
        m_board->setAcceptDrops(!solved);
        m_startFrame = solved && !event.payload.value("animate").toBool() ? OpenFrame : 0;
        m_board->frame = m_startFrame;
        if (solved) {
            m_clock.start();
            m_timer.start(33);
        }
        m_board->update();
        // 提前退出也要保留已打开的世界贴图，不把背景闪烁逐帧传给 3D。
        emit appearanceChanged(panelImage(m_board->hints, m_board->pieces, solved, m_board->taken));
    }

private:
    Board *m_board;
    QTimer m_timer;
    QElapsedTimer m_clock;
    int m_startFrame = 0;
};
}

QImage panelImage(const QStringList &hints, const QStringList &pieces, bool solved, bool taken)
{
    QImage image(Size, Size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    drawPanel(p, hints, pieces, solved ? OpenFrame : 0, taken);
    return image;
}

PuzzleView *createView(QWidget *parent)
{
    return new JiuqiaoView(parent);
}
}
