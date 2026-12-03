#include "tvart.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <algorithm>

namespace {

constexpr int kCanvasW = 640;
constexpr int kCanvasH = 520;
constexpr int kScreenX = 40;
constexpr int kScreenY = 50;
constexpr int kScreenW = 560;
constexpr int kScreenH = 420;

const QStringList kCharacters = {
    QStringLiteral("2"), QStringLiteral("0"), QStringLiteral("4"),
    QStringLiteral("4"), QStringLiteral("年"), QStringLiteral("4"),
    QStringLiteral("月"), QStringLiteral("4"), QStringLiteral("日")
};
const QVector<int> kPositions = {5, 9, 1, 2, 7, 4, 6, 3, 8};

// 简单的 xorshift，雪花帧只需要快，不需要密码学随机。
quint32 nextNoise(quint32 &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

QRectF scaledScreenRect(const QSizeF &canvasSize)
{
    const qreal sx = canvasSize.width() / kCanvasW;
    const qreal sy = canvasSize.height() / kCanvasH;
    return QRectF(kScreenX * sx, kScreenY * sy,
                  kScreenW * sx, kScreenH * sy);
}

void paintCanvasShell(QPainter &painter, const QSize &size)
{
    const QRectF body(2, 2, size.width() - 4, size.height() - 4);

    QLinearGradient shell(body.topLeft(), body.bottomRight());
    shell.setColorAt(0.0, QColor(48, 49, 52));
    shell.setColorAt(0.45, QColor(30, 31, 34));
    shell.setColorAt(1.0, QColor(14, 15, 17));
    painter.setPen(QPen(QColor(8, 8, 9), 2));
    painter.setBrush(shell);
    painter.drawRoundedRect(body, 18, 18);

    // 外壳高光/暗边。
    painter.setPen(QPen(QColor(120, 122, 126, 75), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(body.adjusted(4, 4, -4, -4), 15, 15);
    painter.setPen(QPen(QColor(0, 0, 0, 180), 1));
    painter.drawRoundedRect(body.adjusted(8, 8, -8, -8), 12, 12);
}

void paintScreenFrame(QPainter &painter, const QRectF &screen)
{
    painter.setPen(QPen(QColor(4, 4, 5), 3));
    painter.setBrush(QColor(5, 6, 7));
    painter.drawRect(screen.adjusted(-5, -5, 5, 5));
}

void paintGlass(QPainter &painter, const QRectF &screen)
{
    painter.save();
    painter.setClipRect(screen);

    QLinearGradient reflection(screen.topLeft(), screen.bottomRight());
    reflection.setColorAt(0.0, QColor(255, 255, 255, 14));
    reflection.setColorAt(0.35, QColor(255, 255, 255, 3));
    reflection.setColorAt(1.0, QColor(255, 255, 255, 0));
    painter.fillRect(screen, reflection);

    QRadialGradient vignette(screen.center(), screen.width() * 0.62);
    vignette.setColorAt(0.55, QColor(0, 0, 0, 0));
    vignette.setColorAt(1.00, QColor(0, 0, 0, 95));
    painter.fillRect(screen, vignette);

    painter.setPen(QPen(QColor(0, 0, 0, 20), 1));
    for (int y = int(screen.top()); y < int(screen.bottom()); y += 4)
        painter.drawLine(QPointF(screen.left(), y),
                         QPointF(screen.right(), y));

    painter.restore();
}

void paintCharacter(QPainter &painter, const QRectF &screen,
                    const QString &character, int position)
{
    if (character.isEmpty() || position < 1 || position > 9)
        return;

    const QRectF cell = TVArt::tvCellRect(position, screen);
    if (cell.isEmpty())
        return;

    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(std::max(18, int(cell.height() * 0.68)));
    font.setBold(false);
    font.setStyleHint(QFont::SansSerif);
    painter.setFont(font);

    // 参考图里的字符是半透明的深灰，像直接烧在雪花信号里。
    const QRectF textRect = cell.adjusted(cell.width() * 0.06,
                                         cell.height() * 0.06,
                                         -cell.width() * 0.06,
                                         -cell.height() * 0.06);
    painter.setPen(QColor(0, 0, 0, 32));
    painter.drawText(textRect.translated(2, 3), Qt::AlignCenter, character);
    painter.setPen(QColor(28, 28, 28, 195));
    painter.drawText(textRect, Qt::AlignCenter, character);
}

} // namespace

namespace TVArt {

QSize tvCanvasSize()
{
    return {kCanvasW, kCanvasH};
}

QRectF tvScreenRect(const QSizeF &canvasSize)
{
    return scaledScreenRect(canvasSize);
}

QRectF tvCellRect(int position, const QRectF &screenRect)
{
    if (position < 1 || position > 9)
        return {};
    const int row = (position - 1) / 3;
    const int col = (position - 1) % 3;
    const qreal w = screenRect.width() / 3.0;
    const qreal h = screenRect.height() / 3.0;
    return QRectF(screenRect.left() + col * w,
                  screenRect.top() + row * h, w, h);
}

QImage tvSnowImage(quint32 seed)
{
    QImage image(kScreenW, kScreenH, QImage::Format_RGB32);
    quint32 state = seed ? seed : 0x9e3779b9u;
    for (int y = 0; y < image.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const quint32 n = nextNoise(state);
            int v = 88 + int((n >> 8) & 0x9f);
            // 少量暗噪点，接近老电视雪花。
            if ((n & 0x1f) == 0)
                v -= int((n >> 13) & 0x3f);
            v = std::clamp(v, 0, 255);
            line[x] = qRgb(v, v, v);
        }
    }
    return image;
}

QImage tvCanvasImage(quint32 seed, const QString &character, int position)
{
    const QSize size = tvCanvasSize();
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    paintCanvasShell(painter, size);

    const QRectF screen = tvScreenRect(size);
    paintScreenFrame(painter, screen);
    painter.drawImage(screen, tvSnowImage(seed));
    paintGlass(painter, screen);
    paintCharacter(painter, screen, character, position);

    // 电源指示灯。
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(190, 38, 32, 210));
    painter.drawEllipse(QPointF(size.width() - 28, size.height() - 18), 3.2, 3.2);

    return image;
}

QImage tvOffImage()
{
    const QSize size = tvCanvasSize();
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    paintCanvasShell(painter, size);

    const QRectF screen = tvScreenRect(size);
    paintScreenFrame(painter, screen);
    painter.fillRect(screen, QColor(4, 6, 8));
    paintGlass(painter, screen);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(60, 20, 18, 150));
    painter.drawEllipse(QPointF(size.width() - 28, size.height() - 18), 3.2, 3.2);

    return image;
}

QStringList tvSequenceCharacters()
{
    return kCharacters;
}

QVector<int> tvSequencePositions()
{
    return kPositions;
}

} // namespace TVArt
