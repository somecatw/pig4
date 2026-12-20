#include "storyui.h"
#include "cgsequence.h"
#include "dialoguepanel.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {

// KuaiJin (元件 579) 在 50×30 黑底上将三角形推向固定的竖线，再退回。
class FastForwardButton final : public QPushButton
{
public:
    explicit FastForwardButton(QWidget *parent) : QPushButton(parent)
    {
        setObjectName(QStringLiteral("storyFastForward"));
        setFixedSize(65, 39);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setCheckable(true);
        m_timer.setTimerType(Qt::PreciseTimer);
        connect(&m_timer, &QTimer::timeout, this, [this] { update(); });
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QPushButton::showEvent(event);
        m_clock.start();
        m_timer.start(33);
    }

    void hideEvent(QHideEvent *event) override
    {
        m_timer.stop();
        QPushButton::hideEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        static constexpr qreal offsets[] = {
            0, 1.1, 2.2, 3.35, 4.45, 5.55, 6.65, 7.8, 8.9, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0
        };
        const int frame = m_clock.isValid() ? int((m_clock.elapsed() * 30 / 1000) % 20) : 0;
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(width() / 50.0, height() / 30.0);
        p.translate(6, 3);
        p.setPen(Qt::NoPen);
        const int green = 195 + qRound(6 * offsets[frame]);
        p.setBrush(isDown() ? QColor("#00a000") : underMouse() ? QColor("#aaffaa")
                                                            : QColor(0, green, 0));
        p.drawRect(QRectF(30, 0, 4, 23));
        if (isChecked()) {
            p.translate(offsets[frame] * 0.2, 0);
            p.scale(0.68, 1);
        } else {
            p.translate(offsets[frame], 0);
        }
        const QPolygonF arrow{QPointF(0, 0), QPointF(20, 11.6), QPointF(0, 23.1)};
        p.drawPolygon(arrow);
        if (isChecked()) {
            p.translate(20, 0);
            p.drawPolygon(arrow);
        }
    }

private:
    QTimer m_timer;
    QElapsedTimer m_clock;
};

QString canonicalPortraitBase(const QString &name)
{
    if (name == QStringLiteral("丹") || name == QStringLiteral("丹（本尊）"))
        return QStringLiteral("倪丹");
    if (name == QStringLiteral("布莉萝"))
        return QStringLiteral("小布");
    if (name == QStringLiteral("大玮"))
        return QStringLiteral("大伟");
    if (name == QStringLiteral("黑影"))
        return QStringLiteral("黑影1");
    return name;
}

bool speakerMatches(const QString &slotSpeaker, const QString &lineSpeaker)
{
    if (slotSpeaker.isEmpty() || lineSpeaker.isEmpty())
        return false;
    if (slotSpeaker == lineSpeaker)
        return true;
    return canonicalPortraitBase(slotSpeaker) == canonicalPortraitBase(lineSpeaker);
}

} // namespace

// 剧情场景背景：铺满整个视口，常驻在 CG/立绘层之下。
class StoryBackgroundLayer : public QWidget
{
public:
    explicit StoryBackgroundLayer(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        m_sequence.display = [this](const QPixmap &frame) {
            m_pixmap = frame;
            update();
        };
    }

    void setCgDirectory(const QString &directory)
    {
        m_directory = directory;
        m_cache.clear();
    }

    void setBackground(const QString &name)
    {
        m_sequence.stop();
        m_pixmap = {};
        m_active = true;
        if (name.endsWith(".json")) {
            m_mode = Mode::Image;
            if (!m_sequence.loop(m_directory, name.chopped(5)))
                qWarning() << "Invalid background sequence" << name;
        } else if (name == QStringLiteral("黑屏") || name == QStringLiteral("black")) {
            m_mode = Mode::SolidColor;
            m_solidColor = Qt::black;
        } else if (name == QStringLiteral("白屏")
                   || name == QStringLiteral("white")) {
            m_mode = Mode::SolidColor;
            m_solidColor = Qt::white;
        } else {
            m_mode = Mode::Image;
            m_pixmap = loadPixmap(name);
        }
        update();
    }

    void clearBackground()
    {
        m_sequence.stop();
        if (!m_active)
            return;
        m_active = false;
        m_pixmap = {};
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_active)
            return;
        QPainter painter(this);
        if (m_mode == Mode::SolidColor) {
            painter.fillRect(rect(), m_solidColor);
            return;
        }
        if (m_pixmap.isNull())
            return;
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QSize target = size();
        const QPixmap scaled = m_pixmap.scaled(
            target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawPixmap(QPoint((target.width() - scaled.width()) / 2,
                                  (target.height() - scaled.height()) / 2),
                           scaled);
    }

private:
    QPixmap loadPixmap(const QString &name)
    {
        if (name.isEmpty() || m_directory.isEmpty())
            return {};
        const auto cached = m_cache.constFind(name);
        if (cached != m_cache.constEnd())
            return cached.value();

        const QDir dir(m_directory);
        QStringList candidates;
        if (name.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)) {
            candidates << name;
        } else {
            candidates << (name + QStringLiteral(".png"))
                       << (name + QStringLiteral(".jpg"));
        }

        QPixmap pixmap;
        for (const QString &file : candidates) {
            const QString path = dir.filePath(file);
            if (QFileInfo::exists(path) && pixmap.load(path))
                break;
        }
        m_cache.insert(name, pixmap);
        return pixmap;
    }

    enum class Mode { Image, SolidColor };

    CgSequence m_sequence;
    QString m_directory;
    QHash<QString, QPixmap> m_cache;
    QPixmap m_pixmap;
    Mode m_mode = Mode::Image;
    QColor m_solidColor = Qt::black;
    bool m_active = false;
};

class StoryCgLayer : public QWidget
{
public:
    explicit StoryCgLayer(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);

        m_timer = new QTimer(this);
        m_timer->setInterval(30);
        connect(m_timer, &QTimer::timeout, this, &StoryCgLayer::stepFade);
        m_sequence.display = [this](const QPixmap &frame) {
            m_sequenceFrame = true;
            m_fade = Fade::Default;
            m_backdrop = {};
            m_pixmap = frame;
            m_active = !frame.isNull();
            m_mode = Mode::Image;
            m_removing = false;
            m_alpha = m_targetAlpha = m_active ? 1.0 : 0.0;
            update();
        };
        m_sequence.finished = [this] { m_onFinished(); };
    }

    bool playSequence(const QString &name, int first, int last, bool fast)
    {
        m_timer->stop();
        return m_sequence.play(m_directory, name, first, last, fast ? 8 : 1);
    }

    void setSequenceSpeed(int speed) { m_sequence.setSpeed(speed); }

    void setCgDirectory(const QString &directory)
    {
        m_directory = directory;
        m_cache.clear();
    }

    bool isAnimating() const
    {
        return m_timer->isActive() || m_sequence.playing();
    }

    void setOnFinished(std::function<void()> callback)
    {
        m_onFinished = std::move(callback);
    }

    void showCg(const QString &name, const QString &transition, const QJsonObject &frame)
    {
        m_sequence.stop();
        m_sequenceFrame = false;
        if (name.isEmpty() || name == QStringLiteral("clear")) {
            clearCg(isImmediate(transition));
            return;
        }

        // Flash 的外层黑白幕盖在上一张图上，内层黑白幕则从新图上揭开。
        const bool cover = transition == QStringLiteral("覆盖");
        m_backdrop = cover && m_active && m_mode == Mode::Image ? m_pixmap : QPixmap();
        m_active = true;
        m_removing = false;
        m_pixmap = {};
        if (name == QStringLiteral("黑屏") || name == QStringLiteral("black")) {
            m_mode = Mode::SolidColor;
            m_solidColor = Qt::black;
        } else if (name == QStringLiteral("白屏") || name == QStringLiteral("white")) {
            m_mode = Mode::SolidColor;
            m_solidColor = Qt::white;
        } else {
            m_mode = Mode::Image;
            m_solidColor = Qt::black;
            m_pixmap = loadPixmap(name);
            if (!frame.isEmpty() && !m_pixmap.isNull()) {
                // 元件矩阵以原作 600×400 舞台为基准，缓存保留未裁切的位图。
                QPixmap scene(600, 400);
                scene.fill(Qt::black);
                QPainter p(&scene);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.setOpacity(qBound(0., frame.value("brightness").toDouble(1), 1.));
                p.translate(frame.value("x").toDouble(), frame.value("y").toDouble());
                const qreal scale = frame.value("scale").toDouble(1);
                p.scale(scale, scale);
                if (frame.value("mirrorX").toBool()) {
                    p.translate(m_pixmap.width(), 0);
                    p.scale(-1, 1);
                }
                p.drawPixmap(0, 0, m_pixmap);
                const auto drawLayer = [&](const QJsonObject &layer) {
                    const auto matrix = layer.value("matrix").toArray();
                    if (matrix.size() != 6)
                        return;
                    QPixmap overlay = loadPixmap(layer.value("overlay").toString());
                    const qreal brightness = qBound(0., layer.value("brightnessOverlay").toDouble(1), 1.);
                    if (!overlay.isNull() && brightness < 1) {
                        QPainter shade(&overlay);
                        shade.setCompositionMode(QPainter::CompositionMode_SourceAtop);
                        shade.fillRect(overlay.rect(), QColor::fromRgbF(0, 0, 0, 1 - brightness));
                    }
                    p.save();
                    p.setTransform(QTransform(matrix.at(0).toDouble(), matrix.at(1).toDouble(),
                                              matrix.at(2).toDouble(), matrix.at(3).toDouble(),
                                              matrix.at(4).toDouble(), matrix.at(5).toDouble()), true);
                    p.drawPixmap(0, 0, overlay);
                    p.restore();
                };
                if (frame.contains("overlay"))
                    drawLayer(frame);
                // 同帧的多个元件共享底图坐标，各自应用独立矩阵。
                for (const auto &layer : frame.value("layers").toArray())
                    drawLayer(layer.toObject());
                if (frame.contains("tint")) {
                    p.resetTransform();
                    p.setOpacity(1);
                    p.setCompositionMode(QPainter::CompositionMode_Multiply);
                    p.fillRect(scene.rect(), QColor(frame.value("tint").toString()));
                }
                p.end();
                m_pixmap = scene;
            }
        }

        const bool immediate = isImmediate(transition);
        m_fade = cover ? Fade::Cover
            : transition == QStringLiteral("白屏") ? Fade::FromWhite
            : transition == QStringLiteral("黑底") ? Fade::FromBlack : Fade::Default;
        m_targetAlpha = 1.0;
        m_alpha = immediate ? 1.0 : 0.0;
        if (immediate)
            m_timer->stop();
        else
            m_timer->start(m_fade == Fade::Default ? 30 : 50);
        update();
    }

    void clearCg(bool immediate)
    {
        m_sequence.stop();
        m_fade = Fade::Default;
        m_backdrop = {};
        m_timer->setInterval(30);
        if (!m_active && m_alpha <= 0.001)
            return;
        if (immediate) {
            m_timer->stop();
            m_active = false;
            m_removing = false;
            m_alpha = 0.0;
            m_targetAlpha = 0.0;
            m_pixmap = {};
            update();
            return;
        }
        m_removing = true;
        m_targetAlpha = 0.0;
        m_timer->start();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_active || (m_fade == Fade::Default && m_alpha <= 0.001))
            return;

        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        // Flash pic(..., "白屏") 在整张 CG 上覆盖白色，20 次定时器逐步揭开。
        if (!m_backdrop.isNull()) {
            painter.fillRect(rect(), Qt::black);
            QRect target(QPoint(), m_backdrop.size().scaled(size(), Qt::KeepAspectRatio));
            target.moveCenter(rect().center());
            painter.drawPixmap(target, m_backdrop);
        }
        const bool reveal = m_fade == Fade::FromWhite || m_fade == Fade::FromBlack;
        painter.setOpacity(reveal ? 1.0 : m_alpha);

        if (m_mode == Mode::SolidColor) {
            painter.fillRect(rect(), m_solidColor);
            return;
        }

        // 透明序列帧用于从实时场景渐隐到黑屏。
        if (m_sequenceFrame && m_pixmap.hasAlphaChannel()) {
            painter.drawPixmap(rect(), m_pixmap);
            return;
        }
        // 图片 CG：黑底铺满，保持原图比例居中完整显示。
        painter.fillRect(rect(), Qt::black);
        if (m_pixmap.isNull())
            return;

        // 给右下角快进键留出黑边，片名右下角的署名也能完整显示。
        const int availableHeight = m_sequenceFrame ? qMax(1, height() - 60) : height();
        const QSizeF src = m_pixmap.size();
        const qreal scale = std::min(width() / std::max<qreal>(1.0, src.width()),
                                     availableHeight / std::max<qreal>(1.0, src.height()));
        const qreal drawW = src.width() * scale;
        const qreal drawH = src.height() * scale;
        const QRectF target((width() - drawW) * 0.5,
                            (availableHeight - drawH) * 0.5,
                            drawW,
                            drawH);
        painter.drawPixmap(target, m_pixmap,
                           QRectF(0.0, 0.0, src.width(), src.height()));
        if (reveal && m_alpha < 1.0) {
            QColor mask(m_fade == Fade::FromWhite ? Qt::white : Qt::black);
            mask.setAlphaF(1 - m_alpha);
            painter.fillRect(rect(), mask);
        }
    }

private:
    enum class Mode { SolidColor, Image };
    enum class Fade { Default, FromWhite, FromBlack, Cover };

    static bool isImmediate(const QString &transition)
    {
        return transition == QStringLiteral("迅速")
            || transition == QStringLiteral("立即")
            || transition == QStringLiteral("immediate");
    }

    void stepFade()
    {
        const qreal step = m_fade == Fade::Default ? 0.04 : 0.05;
        if (m_alpha < m_targetAlpha) {
            m_alpha = std::min(m_targetAlpha, m_alpha + step);
        } else if (m_alpha > m_targetAlpha) {
            m_alpha = std::max(m_targetAlpha, m_alpha - step);
        }

        if (std::fabs(m_alpha - m_targetAlpha) <= 0.001) {
            m_alpha = m_targetAlpha;
            m_timer->stop();
            if (m_removing) {
                m_active = false;
                m_removing = false;
                m_pixmap = {};
            }
            update();
            if (m_onFinished)
                m_onFinished();
            return;
        }
        update();
    }

    QPixmap loadPixmap(const QString &name)
    {
        if (name.isEmpty() || m_directory.isEmpty())
            return {};
        const auto cached = m_cache.constFind(name);
        if (cached != m_cache.constEnd())
            return cached.value();

        const QDir dir(m_directory);
        QStringList candidates;
        if (name.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)) {
            candidates << name;
        } else {
            candidates << (name + QStringLiteral(".png"))
                       << (name + QStringLiteral(".jpg"));
        }

        QPixmap pixmap;
        for (const QString &file : candidates) {
            const QString path = dir.filePath(file);
            if (QFileInfo::exists(path) && pixmap.load(path))
                break;
        }
        m_cache.insert(name, pixmap);
        return pixmap;
    }

    QString m_directory;
    QHash<QString, QPixmap> m_cache;
    Mode m_mode = Mode::SolidColor;
    QColor m_solidColor = Qt::black;
    QPixmap m_pixmap;
    bool m_active = false;
    bool m_removing = false;
    qreal m_alpha = 0.0;
    qreal m_targetAlpha = 0.0;
    QTimer *m_timer = nullptr;
    std::function<void()> m_onFinished;
    CgSequence m_sequence;
    bool m_sequenceFrame = false;
    Fade m_fade = Fade::Default;
    QPixmap m_backdrop;
};

class StoryPortraitLayer : public QWidget
{
public:
    explicit StoryPortraitLayer(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);

        m_timer = new QTimer(this);
        m_timer->setInterval(30);
        connect(m_timer, &QTimer::timeout, this, &StoryPortraitLayer::stepFade);
    }

    void setPortraitDirectory(const QString &directory)
    {
        m_directory = directory;
        m_cache.clear();
    }

    void setSpeedMultiplier(qreal mult)
    {
        m_speedMult = std::max<qreal>(1.0, mult);
    }

    void setPortraits(const QList<StoryPortraitSpec> &specs)
    {
        if (specs.isEmpty()) {
            clearPortraits(false);
            return;
        }

        // 已有槽位按 speaker 匹配，同角色连续出现时直接保持 alpha=1，不重新淡入。
        QList<Slot> next;
        next.reserve(specs.size());
        bool needAnim = false;
        for (const StoryPortraitSpec &spec : specs) {
            Slot slot;
            slot.speaker = spec.speaker;
            slot.imageKey = spec.imageKey;
            slot.pixmap = loadPixmap(spec.imageKey);
            if (!slot.pixmap.isNull() && !spec.overlay.isEmpty()) {
                QPainter p(&slot.pixmap);
                p.drawPixmap(0, 0, loadPixmap(spec.overlay));
            }
            if (spec.mirrorX)
                slot.pixmap = slot.pixmap.transformed(QTransform::fromScale(-1, 1));
            if (!slot.pixmap.isNull() && !spec.tint.isEmpty()) {
                // 用直通道乘色，避开透明像素，保留原始 alpha。
                const QColor tint(spec.tint);
                QImage image = slot.pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
                for (int y = 0; y < image.height(); ++y) {
                    auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
                    for (int x = 0; x < image.width(); ++x) {
                        const QRgb c = row[x];
                        row[x] = qRgba(qRed(c) * tint.red() / 255, qGreen(c) * tint.green() / 255,
                                       qBlue(c) * tint.blue() / 255, qAlpha(c));
                    }
                }
                slot.pixmap = QPixmap::fromImage(std::move(image));
            }
            if (!slot.pixmap.isNull() && spec.brightness < 1.0) {
                // 只调暗角色，保留透明边缘和缓存中的原图。
                QPainter painter(&slot.pixmap);
                painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
                painter.fillRect(slot.pixmap.rect(), QColor::fromRgbF(0, 0, 0, 1 - spec.brightness));
            }

            bool kept = false;
            if (!spec.speaker.isEmpty()) {
                for (const Slot &prev : m_slots) {
                    if (!prev.removing && speakerMatches(prev.speaker, spec.speaker)) {
                        kept = true;
                        break;
                    }
                }
            }
            slot.alpha = kept ? 1.0 : 0.0;
            slot.targetAlpha = 1.0;
            if (slot.alpha < 1.0)
                needAnim = true;
            next.append(slot);
        }

        m_slots = std::move(next);
        if (needAnim)
            m_timer->start();
        else
            m_timer->stop();
        update();
    }

    void clearPortraits(bool immediate)
    {
        if (m_slots.isEmpty())
            return;
        if (immediate) {
            m_timer->stop();
            m_slots.clear();
            update();
            return;
        }
        for (Slot &slot : m_slots) {
            slot.targetAlpha = 0.0;
            slot.removing = true;
        }
        m_timer->start();
        update();
    }

    void setActiveSpeaker(const QString &speaker)
    {
        if (m_activeSpeaker == speaker)
            return;
        m_activeSpeaker = speaker;
        if (!m_slots.isEmpty())
            update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_slots.isEmpty())
            return;

        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const int count = int(m_slots.size());
        const qreal slotWidth = width() / qreal(std::max(1, count));
        // AVG 立绘风格：立绘层铺满整个剧情界面（在对话框之下），
        // 人物头顶留约 8% 余量，底边延伸到屏幕底端之外，让对话框自然遮住下半身（只露到大腿左右）。
        const qreal topMargin = std::max<qreal>(28.0, height() * 0.08);
        const qreal desiredHeight = std::max<qreal>(120.0, height() * 1.25);
        const qreal maxWidth = std::max<qreal>(80.0, slotWidth * 0.95);

        bool anyActive = false;
        if (count > 1 && !m_activeSpeaker.isEmpty()) {
            for (const Slot &slot : m_slots) {
                if (!slot.removing && speakerMatches(slot.speaker, m_activeSpeaker)) {
                    anyActive = true;
                    break;
                }
            }
        }

        for (int i = 0; i < count; ++i) {
            const Slot &slot = m_slots.at(i);
            if (slot.pixmap.isNull() || slot.alpha <= 0.001)
                continue;

            const QSizeF src = slot.pixmap.size();
            const qreal scale = std::min(maxWidth / std::max<qreal>(1.0, src.width()),
                                         desiredHeight / std::max<qreal>(1.0, src.height()));
            const qreal drawW = src.width() * scale;
            const qreal drawH = src.height() * scale;
            const qreal centerX = slotWidth * (i + 0.5);
            const QRectF target(centerX - drawW * 0.5,
                                topMargin,
                                drawW,
                                drawH);

            const bool isActive = !slot.removing
                && speakerMatches(slot.speaker, m_activeSpeaker);
            const qreal opacity = (anyActive && !isActive)
                ? slot.alpha * 0.72 : slot.alpha;

            painter.save();
            painter.setOpacity(opacity);
            painter.drawPixmap(target, slot.pixmap,
                               QRectF(0.0, 0.0, src.width(), src.height()));
            painter.restore();

            // 说话人指示三角形（类似原作 jt）：只在两人及以上同屏时显示，
            // 位于对话框顶上，白色、朝上指向当前说话人。
            if (count >= 2 && isActive && slot.alpha > 0.2) {
                // 对话框底部边距 4px + 高度 166px = 170px。
                const qreal baseY = height() - 170.0;
                constexpr qreal halfW = 16.0;
                constexpr qreal triH = 22.0;
                QPolygonF arrow;
                arrow << QPointF(centerX, baseY - triH)
                      << QPointF(centerX - halfW, baseY)
                      << QPointF(centerX + halfW, baseY);
                painter.save();
                painter.setOpacity(slot.alpha);
                painter.setBrush(Qt::white);
                painter.setPen(QPen(QColor(0, 0, 0, 180), 1.5));
                painter.drawPolygon(arrow);
                painter.restore();
            }
        }
    }

private:
    struct Slot
    {
        QString speaker;
        QString imageKey;
        QPixmap pixmap;
        qreal alpha = 0.0;
        qreal targetAlpha = 1.0;
        bool removing = false;
    };

    void stepFade()
    {
        const qreal step = 0.1 * m_speedMult;
        bool stillAnimating = false;
        for (int i = int(m_slots.size()) - 1; i >= 0; --i) {
            Slot &slot = m_slots[i];
            if (slot.alpha < slot.targetAlpha) {
                slot.alpha = std::min(slot.targetAlpha, slot.alpha + step);
                if (slot.alpha < slot.targetAlpha)
                    stillAnimating = true;
            } else if (slot.alpha > slot.targetAlpha) {
                slot.alpha = std::max(slot.targetAlpha, slot.alpha - step);
                if (slot.alpha > slot.targetAlpha)
                    stillAnimating = true;
            }
            if (slot.removing && slot.alpha <= 0.001)
                m_slots.removeAt(i);
        }

        if (!stillAnimating)
            m_timer->stop();
        update();
    }

    QPixmap loadPixmap(const QString &imageKey)
    {
        if (imageKey.isEmpty() || m_directory.isEmpty())
            return {};
        const auto cached = m_cache.constFind(imageKey);
        if (cached != m_cache.constEnd())
            return cached.value();

        const QDir dir(m_directory);
        QStringList candidates;
        if (imageKey.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
            candidates << imageKey;
        } else {
            candidates << (imageKey + QStringLiteral(".png"));
            const QString canonical = canonicalPortraitBase(imageKey);
            if (canonical != imageKey)
                candidates << (canonical + QStringLiteral(".png"));
        }

        QPixmap pixmap;
        QString loadedName;
        for (const QString &name : candidates) {
            const QString path = dir.filePath(name);
            if (QFileInfo::exists(path) && pixmap.load(path)) {
                loadedName = name;
                break;
            }
        }
        // `*_差分*.png` 只是表情/头部的透明差分图层，需要叠加在对应的角色底图上。
        const int diffIdx = loadedName.indexOf(QStringLiteral("_差分"));
        if (!pixmap.isNull() && diffIdx > 0) {
            const QString basePath = dir.filePath(loadedName.left(diffIdx) + QStringLiteral(".png"));
            QPixmap base;
            if (QFileInfo::exists(basePath) && base.load(basePath)) {
                QPainter painter(&base);
                painter.drawPixmap(0, 0, pixmap);
                painter.end();
                pixmap = std::move(base);
            }
        }
        m_cache.insert(imageKey, pixmap);
        return pixmap;
    }

    QString m_directory;
    QHash<QString, QPixmap> m_cache;
    QList<Slot> m_slots;
    QString m_activeSpeaker;
    qreal m_speedMult = 1.0;
    QTimer *m_timer = nullptr;
};

StoryView::StoryView(QWidget *parent)
    : OverlayContent(parent)
{
    setObjectName(QStringLiteral("storyView"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "QWidget#storyView { background: transparent; }"
        "QPushButton#storyChoice {"
        "  background-color: rgba(10, 12, 10, 230);"
        "  color: #f2f2f2;"
        "  border: 2px solid rgba(242, 242, 242, 220);"
        "  padding: 10px 30px;"
        "  font-size: 20px;"
        "}"
        "QPushButton#storyChoice:hover {"
        "  color: #ffd15c;"
        "  border-color: #ffd15c;"
        "  background-color: rgba(46, 46, 54, 240);"
        "}");

    auto *outer = new QGridLayout(this);
    m_shakeTimer = new QTimer(this);
    connect(m_shakeTimer, &QTimer::timeout, this, [this] {
        const int offsets[] = {1, 0, -1, 0};
        emit shakeOffsetChanged(offsets[m_shakeStep++] * m_shakeAmplitude);
        if (m_shakeStep == 4) {
            m_shakeTimer->stop();
            continueAfterCg();
        }
    });
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // 场景背景在最底层，CG 层其次，立绘层在中间，对话框和快进按钮在最上层。
    m_backgroundLayer = new StoryBackgroundLayer(this);
    m_backgroundLayer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    outer->addWidget(m_backgroundLayer, 0, 0);

    m_cgLayer = new StoryCgLayer(this);
    m_cgLayer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_cgLayer->setOnFinished([this] { continueAfterCg(); });
    outer->addWidget(m_cgLayer, 0, 0);

    // 立绘层铺满整个 StoryView，位于对话框和快进按钮下方。
    m_portraitLayer = new StoryPortraitLayer(this);
    m_portraitLayer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    outer->addWidget(m_portraitLayer, 0, 0);

    auto *foreground = new QWidget(this);
    foreground->setAttribute(Qt::WA_NoSystemBackground, true);
    auto *root = new QVBoxLayout(foreground);
    // stageOverlay 现在铺满 Stage3D，而 DialogueBar 仍在 hud 内（16/10 边距）。
    // 这里把 16/10 补回来，保持与世界对话条相同的像素位置（左右 36px、底部 14px）。
    root->setContentsMargins(36, 26, 36, 14);
    root->setSpacing(0);

    root->addStretch(1);

    m_sequenceHint = new QLabel(QStringLiteral("点击 / 空格 / F 继续"), foreground);
    m_sequenceHint->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_sequenceHint->setStyleSheet("color: #b8b8c0; background: rgba(8,8,11,170);"
                                 "font-size: 12px; padding: 4px 10px; border-radius: 4px;");
    m_sequenceHint->hide();
    root->addWidget(m_sequenceHint, 0, Qt::AlignHCenter);

    // select 选项条：在对话框正上方居中，平时隐藏。
    m_choiceLayer = new QWidget(foreground);
    m_choiceLayout = new QHBoxLayout(m_choiceLayer);
    m_choiceLayout->setContentsMargins(0, 0, 0, 12);
    m_choiceLayout->setSpacing(18);
    m_choiceLayer->hide();
    root->addWidget(m_choiceLayer, 0, Qt::AlignHCenter);

    m_panel = new DialoguePanel(foreground);
    m_panel->setContentsMargins(0, 0, 60, 0);
    m_panel->setFixedHeight(166);
    m_panel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    root->addWidget(m_panel);

    outer->addWidget(foreground, 0, 0);
    foreground->raise();

    auto *controls = new QHBoxLayout();
    controls->setContentsMargins(0, 0, 44, 21);
    controls->addStretch(1);
    m_fastForwardButton = new FastForwardButton(this);
    connect(m_fastForwardButton, &QPushButton::clicked, this, &StoryView::toggleFastForward);
    controls->addWidget(m_fastForwardButton, 0, Qt::AlignRight | Qt::AlignBottom);
    outer->addLayout(controls, 0, 0);

    m_typeTimer = new QTimer(this);
    m_typeTimer->setInterval(35);
    connect(m_typeTimer, &QTimer::timeout, this, &StoryView::stepTypewriter);

    m_autoAdvanceTimer = new QTimer(this);
    m_autoAdvanceTimer->setSingleShot(true);
    connect(m_autoAdvanceTimer, &QTimer::timeout, this, [this] {
        if (m_fastForwarding && !m_finished)
            advance();
    });
}

void StoryView::setPortraitDirectory(const QString &directory)
{
    if (m_portraitLayer != nullptr)
        m_portraitLayer->setPortraitDirectory(directory);
}

void StoryView::setPortraits(const QList<StoryPortraitSpec> &portraits)
{
    if (m_portraitLayer != nullptr)
        m_portraitLayer->setPortraits(portraits);
}

void StoryView::clearPortraits(bool immediate)
{
    if (m_portraitLayer != nullptr)
        m_portraitLayer->clearPortraits(immediate);
}

void StoryView::setCgDirectory(const QString &directory)
{
    if (m_cgLayer != nullptr)
        m_cgLayer->setCgDirectory(directory);
    if (m_backgroundLayer != nullptr)
        m_backgroundLayer->setCgDirectory(directory);
}

void StoryView::setBackground(const QString &name)
{
    if (m_backgroundLayer != nullptr)
        m_backgroundLayer->setBackground(name);
}

void StoryView::clearBackground()
{
    if (m_backgroundLayer != nullptr)
        m_backgroundLayer->clearBackground();
}

void StoryView::shake(qreal amplitude, int interval)
{
    if (m_skipping || interval <= 0)
        return;
    m_afterCg = AfterCg::Advance;
    m_shakeAmplitude = amplitude;
    m_shakeStep = 0;
    m_shakeTimer->start(interval);
}

void StoryView::showCg(const QString &name, const QString &transition, const QJsonObject &frame)
{
    // 与原作 pic 行为一致：显示 CG 时清掉人物立绘。
    if (!name.isEmpty() && name != QStringLiteral("clear"))
        clearPortraits(true);
    if (transition == "黑底" || transition == "覆盖" || transition == "白屏") {
        m_panel->clearLine();
        m_panel->hide();
        m_afterCg = AfterCg::Prompt;
    }
    if (m_cgLayer != nullptr)
        m_cgLayer->showCg(name, m_skipping ? QStringLiteral("迅速") : transition, frame);
}

void StoryView::playCgSequence(const QString &name, int first, int last, bool waitForInput)
{
    // 同步跳过仍分发所有命令，但无需加载即将被清掉的动画。
    if (m_skipping || !m_cgLayer->playSequence(name, first, last, m_fastForwarding))
        return;
    clearPortraits(true);
    m_panel->clearLine();
    m_panel->hide();
    m_afterCg = waitForInput ? AfterCg::Prompt : AfterCg::Advance;
}

void StoryView::clearCg(bool immediate)
{
    if (m_cgLayer != nullptr)
        m_cgLayer->clearCg(immediate || m_skipping);
}

void StoryView::setScript(const StoryScript &script)
{
    m_panel->show();
    m_steps = script.steps;
    m_storyKey = script.key;
    m_index = -1;
    m_finished = false;
    m_waitingForCg = false;
    hideChoice();
    setFastForwarding(false);
    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();
    m_currentSpeaker.clear();
    m_currentFullText.clear();
    m_visibleChars = 0;
    m_panel->clearLine();
    clearPortraits(true);
    clearCg(true);
    clearBackground();

    // 第一行之前的命令也要执行；如果没有文本且没在等 CG，直接结束。
    if (!advanceToNextLine()) {
        if (!m_waitingForCg && !m_waitingForChoice)
            m_finished = true;
        return;
    }
    showCurrentLine();
}

void StoryView::clearScript()
{
    if (m_shakeTimer->isActive()) {
        m_shakeTimer->stop();
        emit shakeOffsetChanged(0);
    }
    m_sequenceHint->hide();
    m_steps.clear();
    m_storyKey.clear();
    m_index = -1;
    m_finished = false;
    m_waitingForCg = false;
    hideChoice();
    setFastForwarding(false);
    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();
    m_currentSpeaker.clear();
    m_currentFullText.clear();
    m_visibleChars = 0;
    m_panel->clearLine();
    clearPortraits(true);
    clearCg(true);
    clearBackground();
}

bool StoryView::advanceToNextLine()
{
    m_sequenceHint->hide();
    m_waitingForCg = false;
    while (++m_index < m_steps.size()) {
        const StoryStep &step = m_steps.at(m_index);
        if (step.kind == StoryStep::Line) {
            // 同步快进停在 select 时，保留紧邻选项的提问。
            if (m_skipping) {
                m_currentSpeaker = step.line.speaker;
                m_currentFullText = step.line.text;
            }
            return true;
        }
        if (step.kind == StoryStep::Command && !step.command.name.isEmpty()) {
            if (step.command.name == QLatin1String("select")) {
                QStringList options;
                for (const QJsonValue &value : step.command.args) {
                    if (value.isString())
                        options.append(value.toString());
                }
                if (!options.isEmpty()) {
                    setFastForwarding(false);
                    showChoice(options);
                    return false;
                }
                continue;
            }
            m_afterCg = AfterCg::Hold;
            emit commandRequested(step.command, m_storyKey);
            if (!m_skipping && (m_shakeTimer->isActive() || m_cgLayer->isAnimating())) {
                m_waitingForCg = true;
                return false;
            }
        }
    }
    return false;
}

void StoryView::showChoice(const QStringList &options)
{
    if (m_choiceLayer == nullptr || m_choiceLayout == nullptr)
        return;
    for (QPushButton *button : m_choiceButtons) {
        m_choiceLayout->removeWidget(button);
        button->deleteLater();
    }
    m_choiceButtons.clear();

    qDebug() << "story choice shown:" << options << "story" << m_storyKey;
    m_choiceOptions = options;
    m_waitingForChoice = true;
    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();
    if (m_panel != nullptr) {
        // 等待选择时收掉“点击继续”提示，避免误导。
        m_panel->show();
        m_panel->setLine(m_currentSpeaker, m_currentFullText, QString());
    }

    for (int i = 0; i < options.size(); ++i) {
        auto *button = new QPushButton(options.at(i), m_choiceLayer);
        button->setObjectName(QStringLiteral("storyChoice"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, this,
                [this, i] { chooseOption(i); });
        m_choiceLayout->addWidget(button);
        m_choiceButtons.append(button);
    }
    m_choiceLayer->show();
    m_choiceLayer->raise();
}

void StoryView::hideChoice()
{
    m_waitingForChoice = false;
    m_choiceOptions.clear();
    if (m_choiceLayer != nullptr)
        m_choiceLayer->hide();
}

void StoryView::chooseOption(int index)
{
    if (!m_waitingForChoice || index < 0 || index >= m_choiceOptions.size())
        return;
    const QString option = m_choiceOptions.at(index);
    const auto branch = m_steps.at(m_index).branches.value(index);
    for (int i = 0; i < branch.size(); ++i)
        m_steps.insert(m_index + 1 + i, branch.at(i));
    hideChoice();
    emit choiceSelected(index, option, m_storyKey);

    m_autoAdvanceTimer->stop();
    if (!advanceToNextLine()) {
        if (!m_waitingForCg && !m_waitingForChoice)
            finishStory();
        return;
    }
    showCurrentLine();
}

void StoryView::continueAfterCg()
{
    if (m_finished || !m_waitingForCg)
        return;
    m_waitingForCg = false;
    if (m_afterCg == AfterCg::Advance) {
        advance();
        return;
    }
    if (m_afterCg == AfterCg::Prompt && !m_fastForwarding)
        m_sequenceHint->show();
    // CG 淡入/淡出完成后停住，等待玩家点击/按键推进；快进模式下自动继续。
    if (m_fastForwarding)
        m_autoAdvanceTimer->start(120);
}

bool StoryView::nextLineExists() const
{
    for (int i = m_index + 1; i < m_steps.size(); ++i) {
        if (m_steps.at(i).kind == StoryStep::Line || m_steps.at(i).command.name == "select")
            return true;
    }
    return false;
}

void StoryView::showCurrentLine()
{
    if (m_index < 0 || m_index >= m_steps.size())
        return;
    const StoryStep &step = m_steps.at(m_index);
    if (step.kind != StoryStep::Line)
        return;

    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();
    m_currentSpeaker = step.line.speaker;
    m_currentFullText = step.line.text;
    m_panel->show();

    if (m_portraitLayer != nullptr)
        m_portraitLayer->setActiveSpeaker(m_currentSpeaker);

    // 有说话人时逐字打出；旁白整行直接显示。
    if (!m_currentSpeaker.isEmpty() && !m_currentFullText.isEmpty()) {
        m_visibleChars = 0;
        m_panel->setLine(m_currentSpeaker, QString(), QString());
        m_typeTimer->start();
        stepTypewriter();
    } else {
        m_visibleChars = int(m_currentFullText.size());
        m_panel->setLine(
            m_currentSpeaker, m_currentFullText,
            nextLineExists() ? QStringLiteral("点击 / 空格 / F 继续")
                             : QStringLiteral("点击 / 空格 / F 结束"));
        if (m_fastForwarding)
            m_autoAdvanceTimer->start(120);
    }
}

void StoryView::stepTypewriter()
{
    if (m_visibleChars >= m_currentFullText.size()) {
        finishTypingCurrentLine();
        return;
    }

    // 正常速度每 35ms 打 1 字；8 倍速每 35ms 打 8 字。
    const int charsPerTick = m_fastForwarding ? 8 : 1;
    for (int i = 0; i < charsPerTick && m_visibleChars < m_currentFullText.size(); ++i) {
        if (m_currentFullText.at(m_visibleChars) == QLatin1Char('<')) {
            const int closeIdx = m_currentFullText.indexOf(QLatin1Char('>'), m_visibleChars);
            if (closeIdx > m_visibleChars) {
                m_visibleChars = closeIdx + 1;
                continue;
            }
        }
        ++m_visibleChars;
    }

    if (m_visibleChars >= m_currentFullText.size()) {
        finishTypingCurrentLine();
    } else {
        m_panel->setLine(m_currentSpeaker,
                         m_currentFullText.left(m_visibleChars),
                         QString());
    }
}

void StoryView::finishTypingCurrentLine()
{
    m_typeTimer->stop();
    m_visibleChars = int(m_currentFullText.size());
    m_panel->setLine(
        m_currentSpeaker, m_currentFullText,
        nextLineExists() ? QStringLiteral("点击 / 空格 / F 继续")
                         : QStringLiteral("点击 / 空格 / F 结束"));
    if (m_fastForwarding && !m_finished)
        m_autoAdvanceTimer->start(120);
}

void StoryView::setFastForwarding(bool enabled)
{
    m_fastForwarding = enabled;
    m_cgLayer->setSequenceSpeed(enabled ? 8 : 1);
    const qreal mult = enabled ? 8.0 : 1.0;
    // CG 淡入淡出不被快进加速，保持原节奏；立绘和打字机提速 8×。
    if (m_portraitLayer != nullptr)
        m_portraitLayer->setSpeedMultiplier(mult);
    if (m_fastForwardButton != nullptr) {
        const QString action = enabled ? QStringLiteral("退出快进") : QStringLiteral("8 倍速快进");
        m_fastForwardButton->setChecked(enabled);
        m_fastForwardButton->setAccessibleName(action);
        m_fastForwardButton->setToolTip(action + QStringLiteral("（Esc）"));
    }
    if (!enabled)
        m_autoAdvanceTimer->stop();
}

void StoryView::toggleFastForward()
{
    if (m_finished || m_waitingForChoice)
        return;
    setFastForwarding(!m_fastForwarding);
    if (m_fastForwarding && !m_typeTimer->isActive())
        m_autoAdvanceTimer->start(120);
}

void StoryView::advance()
{
    if (m_finished || m_index < 0 || m_waitingForCg || m_waitingForChoice)
        return;
    if (m_typeTimer->isActive()) {
        finishTypingCurrentLine();
        return;
    }
    m_autoAdvanceTimer->stop();
    if (!advanceToNextLine()) {
        if (!m_waitingForCg && !m_waitingForChoice)
            finishStory();
        return;
    }
    showCurrentLine();
}

void StoryView::fastForward()
{
    if (m_finished || m_waitingForChoice)
        return;

    setFastForwarding(false);
    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();

    // 同步快进也走同一条命令路径，只跳过文字和动画，保留玩家选择。
    m_skipping = true;
    while (advanceToNextLine()) {
    }
    m_skipping = false;
    if (!m_waitingForChoice)
        finishStory();
}

void StoryView::finishStory()
{
    if (m_finished)
        return;
    m_finished = true;
    m_sequenceHint->hide();
    setFastForwarding(false);
    m_typeTimer->stop();
    m_autoAdvanceTimer->stop();
    hideChoice();
    clearPortraits(true);
    clearCg(true);
    clearBackground();
    emit storyFinished();
}

bool StoryView::handleContentKey(QKeyEvent *evt)
{
    if (m_waitingForChoice) {
        evt->accept();
        return true;
    }
    switch (evt->key()) {
    case Qt::Key_Escape:
        if (!evt->isAutoRepeat())
            toggleFastForward();
        return true;
    case Qt::Key_Space:
    case Qt::Key_F:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!evt->isAutoRepeat()) {
            if (m_fastForwarding)
                setFastForwarding(false);
            else
                advance();
        }
        return true;
    default:
        break;
    }
    return OverlayContent::handleContentKey(evt);
}

void StoryView::mousePressEvent(QMouseEvent *evt)
{
    if (m_waitingForChoice) {
        evt->accept();
        return;
    }
    if (evt->button() == Qt::LeftButton) {
        setFocus(Qt::MouseFocusReason);
        if (m_fastForwarding)
            setFastForwarding(false);
        else
            advance();
    }
    evt->accept();
}
