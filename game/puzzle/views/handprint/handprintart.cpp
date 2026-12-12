#include "handprintart.h"
#include "itemicons.h"

#include <algorithm>

namespace {

QImage whiteTint(const QImage &src)
{
    const QImage base = src.convertToFormat(QImage::Format_ARGB32);
    QImage out(base.size(), QImage::Format_ARGB32);
    out.fill(Qt::transparent);

    int minLum = 255;
    int maxLum = 0;
    for (int y = 0; y < base.height(); ++y) {
        for (int x = 0; x < base.width(); ++x) {
            const QRgb px = base.pixel(x, y);
            if (qAlpha(px) == 0)
                continue;
            const int lum = qGray(px);
            minLum = std::min(minLum, lum);
            maxLum = std::max(maxLum, lum);
        }
    }
    const int span = std::max(1, maxLum - minLum);

    for (int y = 0; y < base.height(); ++y) {
        for (int x = 0; x < base.width(); ++x) {
            const QRgb px = base.pixel(x, y);
            const int alpha = qAlpha(px);
            if (alpha == 0)
                continue;
            const int v = 175 + (qGray(px) - minLum) * 80 / span;
            out.setPixel(x, y, qRgba(v, v, v, alpha));
        }
    }
    return out;
}

} // namespace

namespace HandprintArt {

QImage handImage(bool white)
{
    const QImage src = ItemIcons::imageIcon(QStringLiteral("hand.png"));
    if (src.isNull())
        return {};
    return white ? whiteTint(src) : src;
}

} // namespace HandprintArt
