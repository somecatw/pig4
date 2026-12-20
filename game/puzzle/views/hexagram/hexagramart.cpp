#include "hexagramart.h"

#include "itemicons.h"
#include "shardart.h"
#include <QPainter>

namespace HexagramArt {
namespace {
constexpr int Scale = 3;
QImage canvas(int w, int h)
{
    QImage image(w * Scale, h * Scale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

void drawShard(QPainter &p, bool photo)
{
    const QRectF box = photo ? QRectF(70, 41, 60, 30) : QRectF(45.5, 24.5, 27.5, 27.5);
    if (photo) {
        p.translate(box.center());
        p.rotate(-90);
        ShardArt::drawGreenShard(p, {-box.height()/2, -box.width()/2, box.height(), box.width()});
    } else {
        ShardArt::drawSkyBlueShard(p, box);
    }
}
}

// 1065 的灯条在黑色面板上半部，颜色只取决于开关和楼层。
QImage button(int floor)
{
    QImage image = canvas(45, 60);
    QPainter p(&image);
    p.fillRect(image.rect(), QColor(51, 51, 51));
    p.fillRect(image.rect().adjusted(5, 5, -5, -5), Qt::black);
    p.fillRect(22, 21, 90, 45, floor == 3 ? ShardArt::greenColor()
                              : floor == 4 ? QColor(0, 153, 255) : QColor(Qt::red));
    return image;
}

QImage board(int variant, Cover state)
{
    // 1489 的两帧相差 77。左侧 1484 指起点，右侧 1487 标出四个目标格。
    QImage image = canvas(250, 227);
    QPainter p(&image);
    p.scale(Scale, Scale);
    p.setRenderHint(QPainter::Antialiasing);
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(18);
    p.setFont(font);
    if (state != Cover::Closed) {
        p.fillRect(QRectF(10, 2, 230, 78), QColor(40, 33, 27));
        p.fillRect(QRectF(13, 5, 224, 75), QColor(90, 75, 60));
        p.setPen(Qt::white);
        p.drawText(QRectF(135, 0, 90, 77), Qt::AlignCenter, QStringLiteral("5,3,1"));
        if (state == Cover::Available)
            drawShard(p, false);
        p.translate(0, 77);
    }
    p.fillRect(QRectF(0, 0, 250, 150), QColor(98, 71, 45));
    p.fillRect(QRectF(2, 2, 246, 146), Qt::black);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 12, 250, 28), Qt::AlignCenter, QStringLiteral("R=RIGHT"));
    p.setPen(QPen(Qt::white, 1.4));
    p.drawLine(QPointF(115, 91), QPointF(124, 91));
    p.drawPolyline(QPolygonF{{126, 84}, {134, 91}, {126, 98}});
    static const char *const cells[] = {"2R","1R","1D", "1U","1R","2L", "2U","1L","2L"};
    constexpr int start[] = {3, 0, 2, 5, 3};
    const QColor active = variant == 0 ? ShardArt::greenColor() : QColor(0, 153, 255);
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < 9; ++i) {
            const bool lit = side == 0 ? i == start[variant] : (i == 0 || i == 2 || i == 3 || i == 5);
            p.setPen(lit ? active : QColor(Qt::white));
            const QRectF cell(15 + side * 128 + (i % 3) * 30, 58 + (i / 3) * 22, 30, 22);
            p.drawText(cell, Qt::AlignCenter, QString::fromLatin1(cells[i]));
        }
    }
    return image;
}

QImage photo(Cover state)
{
    // 元件 1190 将照片下移 105.95，背后的绿片横放。
    static const QImage original = ItemIcons::imageIcon(QStringLiteral("cta_travel.jpg"));
    QImage image = canvas(200, 346);
    QPainter p(&image);
    p.scale(Scale, Scale);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    if (state != Cover::Closed) {
        p.fillRect(QRectF(0, 0, 200, 109), QColor(39, 33, 27));
        p.fillRect(QRectF(3, 3, 194, 106), QColor(90, 75, 60));
        if (state == Cover::Available) {
            p.save();
            drawShard(p, true);
            p.restore();
        }
        p.translate(0, 106);
    }
    p.drawImage(QRectF(0, 0, 200, 240), original,
                QRectF(0, 0, original.width(), original.width() * 1.2));
    return image;
}
}
