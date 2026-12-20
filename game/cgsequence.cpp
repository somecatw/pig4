#include "cgsequence.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>

CgSequence::CgSequence()
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this] { tick(); });
}

bool CgSequence::load(const QString &directory, const QString &name)
{
    const QDir dir(directory);
    const QString path = dir.filePath(name + ".json");
    if (m_path == path)
        return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const auto doc = QJsonDocument::fromJson(file.readAll()).object();
    m_path.clear();
    m_keys.clear();
    m_images.clear();
    m_fps = doc["fps"].toInt();
    m_end = doc["end"].toInt();
    for (const auto &entry : doc["keys"].toArray()) {
        const auto key = entry.toObject();
        const int frame = key["frame"].toInt();
        if (frame <= 0 || frame > m_end)
            return false;
        m_keys.insert(frame, key);
        for (const auto field : {"image", "effect", "overlay"}) {
            const auto id = key[field].toString();
            if (id.isEmpty() || m_images.contains(id))
                continue;
            QPixmap image;
            if (!image.load(dir.filePath(id + ".jpg")) && !image.load(dir.filePath(id + ".png"))) {
                qWarning() << "Missing sequence image" << id;
                return false;
            }
            m_images.insert(id, image);
        }
    }
    if (m_fps < 1 || m_fps > 240 || !m_keys.contains(1))
        return false;
    m_path = path;
    return true;
}

bool CgSequence::play(const QString &directory, const QString &name, int first, int last, int speed)
{
    stop();
    if (!load(directory, name) || first < 1 || first >= last || last > m_end) {
        qWarning() << "Invalid CG sequence" << name << first << last;
        return false;
    }
    m_loop = false;
    m_first = first;
    m_last = last;
    m_elapsed = 0;
    m_speed = speed;
    m_clock.start();
    tick();
    return true;
}

bool CgSequence::loop(const QString &directory, const QString &name)
{
    stop();
    if (!load(directory, name) || m_end < 1)
        return false;
    m_loop = true;
    m_first = 1;
    m_last = m_end;
    m_elapsed = 0;
    m_speed = 1;
    m_clock.start();
    tick();
    return true;
}

void CgSequence::setSpeed(int speed)
{
    if (!playing() || speed == m_speed)
        return;
    m_elapsed += m_clock.restart() * m_speed;
    m_speed = speed;
    m_timer.start(0);
}

void CgSequence::tick()
{
    // Schedule from elapsed playback time, including the time spent painting.
    const qint64 elapsed = m_elapsed + m_clock.elapsed() * m_speed;
    const qint64 frames = elapsed * m_fps / 1000;
    const int frame = m_loop ? 1 + int(frames % m_end)
                             : m_first + int(qMin<qint64>(m_last - m_first, frames));
    auto next = m_keys.upperBound(frame);
    display(compose(std::prev(next).value()));
    if (!m_loop && frame == m_last) {
        finished();
        return;
    }
    const int end = m_loop ? m_end + 1 : m_last;
    const int target = next == m_keys.end() ? end : qMin(end, next.key());
    const qint64 deadline = ((frames + target - frame) * 1000 + m_fps - 1) / m_fps;
    const qint64 remaining = deadline - m_elapsed - m_clock.elapsed() * m_speed;
    m_timer.start(int(qMax<qint64>(1, (remaining + m_speed - 1) / m_speed)));
}

QPixmap CgSequence::compose(const QJsonObject &key) const
{
    // The Flash stage is 600 × 400. Empty keys reveal the underlying scene.
    if (!key.contains("image") && !key.contains("effect") && !key.contains("tint"))
        return {};
    const bool transparent = !key.contains("image");
    QImage result(600, 400, transparent ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    result.fill(transparent ? Qt::transparent : Qt::black);
    QPainter p(&result);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    auto draw = [&](const char *field, const char *rect, bool mirrorX = false) {
        const QPixmap image = m_images.value(key[field].toString());
        const auto a = key[rect].toArray();
        const QRectF dst = a.size() == 4
            ? QRectF(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble())
            : QRectF(result.rect());
        if (mirrorX) {
            p.save();
            p.translate(2 * dst.center().x(), 0);
            p.scale(-1, 1);
        }
        p.drawPixmap(dst, image, image.rect());
        if (mirrorX)
            p.restore();
    };
    if (!transparent)
        draw("image", "rect", key["mirrorX"].toBool());
    if (key.contains("effect"))
        draw("effect", "effectRect");
    if (key.contains("tint"))
        p.fillRect(result.rect(), QColor(key["tint"].toString()));
    if (key.contains("overlay")) {
        p.setOpacity(key["alpha"].toDouble(1));
        draw("overlay", "overlayRect");
        p.setOpacity(1);
    }
    // Flash ColorTransform applies the multiplier before the RGB offsets.
    if (key.contains("gain"))
        p.fillRect(result.rect(), QColor::fromRgbF(0, 0, 0, 1 - key["gain"].toDouble()));
    if (key.contains("add")) {
        p.setCompositionMode(QPainter::CompositionMode_Plus);
        p.fillRect(result.rect(), QColor(key["add"].toString()));
    }
    p.end();
    return QPixmap::fromImage(std::move(result));
}
