#include "loopcount.h"
#include "worldstate.h"

#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>

namespace {

// m42_tips (Symbol 1650) 的动态文本框。保留原行宽，裁掉下方空白。
// 字体是原作 1648「陈静的字完整版」的数字子集，直接读字形以免系统替换字体。
QImage wallNumbers(int count)
{
    constexpr int width = 338, height = 220, scale = 3;
    QImage image(width * scale, height * scale, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(scale, scale);
    const QColor ink(0x99, 0, 0);

    const QString path = QStringLiteral("assets/fonts/loop_digits.ttf");
    const QString resource = QStringLiteral(":/") + path;
    QRawFont font(QFile::exists(resource) ? resource : path, 29, QFont::PreferNoHinting);
    if (!font.isValid()) {
        QFont fallback(QStringLiteral("Comic Sans MS"));
        fallback.setPixelSize(18);
        font = QRawFont::fromFont(fallback);
        if (!font.isValid())
            return image;
    }
    // 部分字体后端会忽略原字库的行间距，按原始上升部和行距计算基线。
    constexpr qreal line = 29.0 * (702 + 170) / 1024;
    const qreal space = font.advancesForGlyphIndexes(font.glyphIndexesForString(" ")).value(0).x();
    qreal x = 2, y = 2 + 29.0 * 702 / 1024;
    for (int i = 1; i <= count; ++i) {
        const auto glyphs = font.glyphIndexesForString(QString::number(i));
        const auto advances = font.advancesForGlyphIndexes(glyphs);
        qreal length = 0;
        for (const auto &advance : advances)
            length += advance.x();
        if (x + length > width - 2) {
            x = 2;
            y += line;
            if (y > height)
                break;
        }
        for (int j = 0; j < glyphs.size(); ++j) {
            painter.fillPath(font.pathForGlyph(glyphs[j]).translated(x, y), ink);
            x += advances[j].x();
        }
        x += space;
    }
    return image;
}

class LoopCountPuzzle final : public Puzzle
{
public:
    using Puzzle::Puzzle;

    void applyWorldAppearance(MeshActor *) override
    {
        setWorldTexture(wallNumbers(worldState() ? worldState()->loopCount() : WorldState::FirstLoop));
    }
};

} // namespace

QImage initialLoopCountImage()
{
    // 建网格时只占位，绑定 WorldState 后再绘制。
    QImage placeholder(169, 110, QImage::Format_ARGB32);
    placeholder.fill(Qt::transparent);
    return placeholder;
}

Puzzle *createLoopCountPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new LoopCountPuzzle(def, sprite);
}
