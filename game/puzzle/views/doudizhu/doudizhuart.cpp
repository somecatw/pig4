#include "doudizhuart.h"

#include "itemicons.h"

#include <QHash>
#include <QPainter>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>

namespace {

constexpr int CardWidth = 86;
constexpr int CardHeight = 120;
constexpr int PlayerFanX = 410;
constexpr int PlayerFanY = 252;
constexpr int PlayerFanStep = 24;
constexpr int ComputerFanX = 24;
constexpr int ComputerFanY = 18;
constexpr int ComputerFanStep = 22;
constexpr int PlayCenterX = 373;
constexpr int PlayTopY = 58;
constexpr int PlayStep = 38;
constexpr int SelectedLift = 15;

const char *kPlayerFiles[Doudizhu::PlayerCardCount] = {
    "spade3.jpg", "heart5.jpg", "spade5.jpg", "heart7.jpg", "spade7.jpg",
    "heart9.jpg", "spade9.jpg", "heartj.jpg", "spadej.jpg", "heartk.jpg"
};
const char *kComputerFiles[Doudizhu::ComputerCardCount] = {
    "spade8.jpg", "diamondq.jpg", "spadeq.jpg"
};
const char *kPlayerLabels[Doudizhu::PlayerCardCount] = {
    "3♠", "5♥", "5♠", "7♥", "7♠", "9♥", "9♠", "J♥", "J♠", "K♥"
};
const char *kComputerLabels[Doudizhu::ComputerCardCount] = {
    "8♠", "Q♦", "Q♠"
};

const QImage &cachedCard(const char *file)
{
    static QHash<QString, QImage> cache;
    const QString key = QString::fromLatin1(file);
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();
    return *cache.insert(key, ItemIcons::imageIcon(key));
}

void drawCard(QPainter &painter, const QPoint &pos, const QImage &image,
              const QString &label, bool selected)
{
    const QRect rect(pos, QSize(CardWidth, CardHeight));
    if (!image.isNull()) {
        painter.drawImage(pos, image);
    } else {
        painter.setPen(QPen(QColor(40, 40, 40), 2));
        painter.setBrush(QColor(250, 248, 242));
        painter.drawRoundedRect(rect.adjusted(1, 1, -1, -1), 6, 6);
        QFont font = painter.font();
        font.setFamily(QStringLiteral("Microsoft YaHei"));
        font.setPixelSize(26);
        painter.setFont(font);
        painter.setPen(Qt::black);
        painter.drawText(rect, Qt::AlignCenter, label);
    }
    if (selected) {
        painter.setPen(QPen(QColor(255, 226, 120), 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect.adjusted(1, 1, -2, -2));
    }
}

void drawButton(QPainter &painter, const QRect &rect, const QString &text)
{
    painter.setPen(QPen(QColor(245, 245, 245), 2));
    painter.setBrush(QColor(18, 20, 18, 235));
    painter.drawRect(rect);
    QFont font = painter.font();
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(24);
    painter.setFont(font);
    painter.setPen(QColor(245, 245, 245));
    painter.drawText(rect, Qt::AlignCenter, text);
}

void drawGear(QPainter &painter, const QRectF &rect, bool enabled)
{
    const QPointF center = rect.center();
    const qreal outer = qMin(rect.width(), rect.height()) * 0.5;
    const QColor color = enabled ? QColor(225, 225, 220) : QColor(110, 112, 108);

    painter.save();
    painter.translate(center);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    for (int i = 0; i < 8; ++i) {
        painter.save();
        painter.rotate(i * 45.0);
        painter.drawRoundedRect(QRectF(-outer * 0.13, -outer, outer * 0.26,
                                       outer * 0.42), 2, 2);
        painter.restore();
    }
    painter.drawEllipse(QPointF(0, 0), outer * 0.62, outer * 0.62);
    painter.setBrush(QColor(24, 40, 24));
    painter.drawEllipse(QPointF(0, 0), outer * 0.28, outer * 0.28);
    painter.restore();
}

} // namespace

namespace Doudizhu {

int playerRank(int index)
{
    return (index >= 0 && index < PlayerCardCount) ? PlayerRanks[index] : 0;
}

int computerRank(int index)
{
    return (index >= 0 && index < ComputerCardCount) ? ComputerRanks[index] : 0;
}

QPoint playerCardPos(int index, bool selected)
{
    return {PlayerFanX + index * PlayerFanStep,
            PlayerFanY - (selected ? SelectedLift : 0)};
}

QPoint computerCardPos(int index)
{
    return {ComputerFanX + index * ComputerFanStep, ComputerFanY};
}

QRect lastPlayRect(int index, int count)
{
    if (count < 1 || index < 0 || index >= count)
        return {};
    const int groupWidth = CardWidth + (count - 1) * PlayStep;
    const int x0 = PlayCenterX - groupWidth / 2;
    return {x0 + index * PlayStep, PlayTopY, CardWidth, CardHeight};
}

QRect playButtonRect()
{
    // 原版位置：玩家手牌下方。
    return {470, 386, 120, 34};
}

QRect passButtonRect()
{
    return {598, 386, 120, 34};
}

QRect gearRect()
{
    return {10, 376, 44, 44};
}

QRect difficultyEasyRect()
{
    return {250, 120, 246, 56};
}

QRect difficultyHardRect()
{
    return {250, 196, 246, 56};
}

bool selectionBeats(const Snapshot &state, const QVector<int> &selection)
{
    if (state.result != 0 || selection.isEmpty() || selection.size() > 2)
        return false;
    const int rank = playerRank(selection.first());
    for (int index : selection) {
        if (index < 0 || index >= PlayerCardCount || !state.playerAlive[index])
            return false;
        if (playerRank(index) != rank)
            return false;
    }
    if (state.responding) {
        if (selection.size() != state.activeSize)
            return false;
        if (rank <= state.activeRank)
            return false;
    }
    return true;
}

Snapshot initialState()
{
    Snapshot state;
    for (int i = 0; i < PlayerCardCount; ++i)
        state.playerAlive[i] = true;
    for (int i = 0; i < ComputerCardCount; ++i)
        state.computerAlive[i] = true;
    state.hard = true;
    return state;
}

QImage tableImage(const Snapshot &state, const QVector<int> &selection)
{
    QImage image(CanvasWidth, CanvasHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(24, 96, 30));

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 台面暗角，避免纯色太平。
    painter.setPen(QPen(QColor(0, 0, 0, 60), 10));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(image.rect().adjusted(5, 5, -5, -5));

    // 电脑手牌（明牌，与原版一致）。
    for (int i = 0; i < ComputerCardCount; ++i) {
        if (!state.computerAlive[i])
            continue;
        drawCard(painter, computerCardPos(i), cachedCard(kComputerFiles[i]),
                 QString::fromUtf8(kComputerLabels[i]), false);
    }

    // 桌面上的最后一手牌。
    if (state.hasLastPlay && state.lastPlayCount > 0) {
        for (int k = 0; k < state.lastPlayCount; ++k) {
            const int index = state.lastPlayIndices[k];
            const QImage &card = state.lastPlayByPlayer
                ? cachedCard(kPlayerFiles[index])
                : cachedCard(kComputerFiles[index]);
            const QString label = state.lastPlayByPlayer
                ? QString::fromUtf8(kPlayerLabels[index])
                : QString::fromUtf8(kComputerLabels[index]);
            drawCard(painter, lastPlayRect(k, state.lastPlayCount).topLeft(),
                     card, label, false);
        }
    }

    // 玩家手牌。
    for (int i = 0; i < PlayerCardCount; ++i) {
        if (!state.playerAlive[i])
            continue;
        const bool selected = selection.contains(i);
        drawCard(painter, playerCardPos(i, selected), cachedCard(kPlayerFiles[i]),
                 QString::fromUtf8(kPlayerLabels[i]), selected);
    }

    // 按钮。
    if (state.result == 0 && selectionBeats(state, selection))
        drawButton(painter, playButtonRect(), QStringLiteral("出牌"));
    if (state.result == 0 && state.responding)
        drawButton(painter, passButtonRect(), QStringLiteral("不出"));

    // 难度齿轮。
    drawGear(painter, gearRect(), state.gearUnlocked);

    // 电脑不出提示。
    if (state.aiPassed) {
        QFont font = painter.font();
        font.setFamily(QStringLiteral("Microsoft YaHei"));
        font.setPixelSize(26);
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(QRect(56, 186, 120, 34), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("不出"));
    }

    // 结算文字。
    if (state.result != 0) {
        QFont font = painter.font();
        font.setFamily(QStringLiteral("Microsoft YaHei"));
        font.setPixelSize(30);
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(QRect(0, 6, CanvasWidth, 40), Qt::AlignCenter,
                         state.result == 1
                             ? QStringLiteral("玩家获胜 得分:1860")
                             : QStringLiteral("电脑获胜"));
    }

    return image;
}

} // namespace Doudizhu
