#include "smileboy.h"
#include "itemicons.h"

#include <QPainter>
#include <QPainterPath>
#include <QTimer>

namespace {
// 原作 m31，元件 848。盖板在圆形遮罩内下移，露出背后的手电筒。
QImage faceImage(bool inserted, bool taken, int frame)
{
    QImage image(256, 256, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.scale(2.56, 2.56);
    QPainterPath hole;
    hole.addEllipse(QRectF(0, 0, 100, 100));
    p.fillPath(hole, Qt::black);
    p.setClipPath(hole);
    if (inserted && !taken) {
        static const QImage torch = ItemIcons::imageIcon(QStringLiteral("flashlight.png"));
        p.drawImage(QRectF(25, 10, 50, 26), torch);
    }
    p.translate(0, qMax(0, frame - 9) * 1.95);
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(QColor(51, 51, 51));
    p.drawPath(hole);
    p.setBrush(QColor(inserted ? 255 : 153, 0, 0));
    p.drawEllipse(QPointF(26, 38), 10, 10);
    p.drawEllipse(QPointF(69, 38), 10, 10);

    QPainterPath moon;
    moon.moveTo(25, 58);
    moon.cubicTo(31, 84, 66, 84, 74, 61);
    moon.cubicTo(75, 98, 20, 99, 25, 58);
    p.setBrush(inserted ? QColor(255, 204, 0) : QColor(Qt::black));
    p.drawPath(moon);
    return image;
}

class SmileBoyPuzzle final : public Puzzle
{
public:
    SmileBoyPuzzle(const PuzzleDef &def, MeshActor *sprite) : Puzzle(def, sprite)
    {
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (++m_frame >= 29)
                m_timer.stop();
            if (m_frame >= 10)
                refreshWorldState();
        });
    }

    bool targetable() const override { return !m_taken && !m_timer.isActive(); }
    QString promptText(const QString &item) const override
    {
        if (m_inserted)
            return QStringLiteral("拿取手电筒");
        return item == QLatin1String("moon_block")
            ? QStringLiteral("嵌入月亮积木") : QStringLiteral("查看凹槽");
    }

    void interact(const QString &item) override
    {
        if (!targetable())
            return;
        if (m_inserted) {
            m_taken = true;
            emit itemGranted(QStringLiteral("flashlight"));
        } else if (item == QLatin1String("moon_block")) {
            m_inserted = true;
            m_timer.start(33);
            emit itemConsumed(item);
        } else {
            emit noticeRequested(QStringLiteral("笑脸的嘴是一道月牙形的凹槽。"));
            return;
        }
        refreshWorldState();
    }

    void applyWorldAppearance(MeshActor *) override
    {
        setWorldTexture(faceImage(m_inserted, m_taken, m_frame));
    }

    QJsonObject saveState() const override
    {
        return {{"inserted", m_inserted}, {"taken", m_taken}};
    }

    bool restoreState(const QJsonObject &state, QString *) override
    {
        m_timer.stop();
        m_taken = state.value("taken").toBool();
        m_inserted = m_taken || state.value("inserted").toBool();
        m_frame = m_inserted ? 29 : 0;
        return true;
    }

private:
    QTimer m_timer;
    int m_frame = 0;
    bool m_inserted = false;
    bool m_taken = false;
};
} // namespace

QImage initialSmileBoyImage()
{
    return faceImage(false, false, 0);
}

Puzzle *createSmileBoyPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new SmileBoyPuzzle(def, sprite);
}
