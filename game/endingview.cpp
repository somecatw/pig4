#include "endingview.h"
#include "saveslot.h"

#include <QDir>
#include <QPainter>
#include <QPushButton>
#include <algorithm>
#include <cmath>

namespace {
const QRectF loadRect(590, 28, 128, 40);
const QRectF backRect(590, 73, 128, 40);
const QColor colors[] = {QColor(255, 0, 255), QColor(255, 235, 0), QColor(0, 245, 255)};

QString timeText(int seconds)
{
    if (seconds < 0)
        return "-- : -- : --";
    return QStringLiteral("%1 : %2 : %3")
        .arg(seconds / 3600, 2, 10, QChar('0'))
        .arg(seconds / 60 % 60, 2, 10, QChar('0'))
        .arg(seconds % 60, 2, 10, QChar('0'));
}

void drawStars(QPainter &p, QPointF origin, const QString &grade)
{
    static const QStringList levels{"D", "C", "B", "A", "S", "SS", "SSS"};
    const int rank = levels.indexOf(grade);
    for (int i = 0; i * 2 < rank; ++i) {
        const bool filled = i * 2 + 1 < rank;
        QPolygonF star;
        for (int j = 0; j < 10; ++j) {
            const qreal angle = j * 3.141592653589793 / 5;
            const qreal radius = j % 2 == 0 ? 10.5 : 5;
            star << origin + QPointF(22 * i + radius * std::sin(angle), -radius * std::cos(angle));
        }
        p.setBrush(filled ? Qt::yellow : Qt::black);
        p.setPen(QPen(filled ? Qt::black : Qt::yellow, 1));
        p.drawPolygon(star);
    }
    p.setBrush(Qt::NoBrush);
}
} // namespace

EndingView::EndingView(const QString &cgDirectory, const QString &selected, QWidget *parent)
    : QWidget(parent)
{
    setObjectName("endingView");
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    const QDir dir(QDir(cgDirectory).filePath("endings"));
    m_background.load(dir.filePath("background.jpg"));
    setStyleSheet(
        "QPushButton { background: transparent; border: none; color: #ddd; }"
        "QPushButton:hover, QPushButton:focus { color: #ff7050; }"
        "QPushButton[tile=true]:hover, QPushButton[tile=true]:focus {"
        "  border: 2px solid white; background: rgba(255,255,255,28); }");
    auto button = [this](const QString &text) {
        auto *b = new QPushButton(text, this);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    for (const auto &def : endingDefinitions()) {
        const EndingResult result = SaveSlotStore::endingResult(def.id);
        if (def.id == "loop" && !result.unlocked)
            continue;
        const int index = m_tiles.size();
        const QRectF area(224 + def.column * 86, 76 + def.row * 71, 62, 50);
        auto *b = button({});
        b->setProperty("tile", true);
        b->setAccessibleName(result.unlocked ? def.title : QStringLiteral("未达成"));
        connect(b, &QPushButton::clicked, this, [this, index] {
            m_selected = index;
            update();
        });
        QPixmap icon;
        if (result.unlocked) {
            const QString file = def.id.startsWith("shadow") ? "shadow" : def.id;
            icon.load(dir.filePath(file + ".jpg"));
            m_percent += def.weight();
            m_total += result.score;
            if (def.id == selected)
                m_selected = index;
        }
        m_tiles.append(Tile{def, result, icon, b, area});
    }

    m_load = button("读取游戏");
    m_back = button("回主菜单");
    connect(m_load, &QPushButton::clicked, this, &EndingView::loadRequested);
    connect(m_back, &QPushButton::clicked, this, &EndingView::backRequested);
}

QTransform EndingView::toScreen() const
{
    const qreal scale = std::min(width() / 750.0, height() / 450.0);
    QTransform t;
    t.translate((width() - 750 * scale) / 2, (height() - 450 * scale) / 2);
    return t.scale(scale, scale);
}

void EndingView::resizeEvent(QResizeEvent *)
{
    const auto t = toScreen();
    for (const auto &tile : m_tiles)
        tile.button->setGeometry(t.mapRect(tile.rect).toRect());
    QFont font = this->font();
    font.setPixelSize(std::max(1, qRound(21 * t.m11())));
    m_load->setFont(font);
    m_back->setFont(font);
    m_load->setGeometry(t.mapRect(loadRect).toRect());
    m_back->setGeometry(t.mapRect(backRect).toRect());
}

void EndingView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), Qt::black);
    p.setTransform(toScreen());
    p.drawPixmap(QRect(0, 0, 750, 450), m_background);

    const QColor muted(170, 170, 170);
    auto text = [&](QRectF area, const QString &str, QColor color, int size = 15,
                    int flags = Qt::AlignLeft | Qt::AlignVCenter) {
        QFont font = this->font();
        font.setPixelSize(size);
        p.setFont(font);
        p.setPen(color);
        p.drawText(area, flags, str);
    };
    auto panel = [&](QRectF area) {
        p.fillRect(area.translated(4, 4), QColor(54, 50, 50));
        p.fillRect(area, Qt::black);
    };
    panel({47, 16, 248, 40});
    panel({318, 16, 246, 40});
    text({78, 16, 98, 40}, "总成绩：", muted);
    text({181, 16, 100, 40}, QString::number(m_total), Qt::white, 16);
    text({348, 16, 98, 40}, "完成度：", muted);
    text({451, 16, 100, 40}, QString::number(m_percent) + "%", Qt::white, 16);

    const QStringList cn{"主线结局", "支线结局", "其它结局"};
    const QStringList en{"Main Ending", "Branch Ending", "Other Ending"};
    for (int i = 0; i < 3; ++i) {
        const qreal y = 86 + i * 71;
        text({58, y, 144, 20}, cn[i], colors[i]);
        text({76, y + 18, 144, 20}, en[i], colors[i]);
    }

    for (int i = 0; i < m_tiles.size(); ++i) {
        const auto &tile = m_tiles[i];
        const QRectF area = tile.rect;
        const auto &def = tile.ending;
        const QColor border = tile.result.unlocked ? colors[def.row] : colors[0];
        p.fillRect(area, border);
        const QRectF inner = area.adjusted(1, 1, -1, -1);
        p.fillRect(inner, Qt::black);
        if (!tile.icon.isNull()) {
            p.drawPixmap(inner, tile.icon, tile.icon.rect());
            if (def.id.startsWith("shadow"))
                text(inner.adjusted(4, 17, 0, 0), def.id.right(1), colors[1], 19);
        } else {
            text(inner, "?", QColor(205, 205, 205), 29, Qt::AlignCenter);
        }
        if (i == m_selected) {
            p.setPen(QPen(Qt::white, 1.5));
            p.drawRect(area.adjusted(-3, -3, 3, 3));
        }
        drawStars(p, area.bottomLeft() + QPointF(9, 1), tile.result.grade);
    }

    panel({47, 290, 517, 147});
    const QStringList labels{"结局名称（Ending）：", "最好成绩（Best Score）：",
                             "完成时间（Time）：", "综合评定（Level）：", "玩家ID（Player）："};
    const Tile *tile = m_selected < 0 ? nullptr : &m_tiles[m_selected];
    const EndingResult best = tile ? tile->result : EndingResult{};
    const QStringList values{best.unlocked ? tile->ending.title : "--",
                             best.score ? QString::number(best.score) : "--",
                             timeText(best.seconds), best.grade.isEmpty() ? "--" : best.grade,
                             best.unlocked ? "Player" : "--"};
    for (int i = 0; i < labels.size(); ++i) {
        const qreal y = 296 + i * 27;
        text({78, y, 212, 27}, labels[i], muted);
        text({296, y, 260, 27}, values[i], Qt::white, 16);
    }
}
