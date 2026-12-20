#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QPixmap>
#include <QTimer>
#include <functional>

// One-based, inclusive frame ranges. A key holds until the next key.
class CgSequence
{
public:
    CgSequence();
    bool play(const QString &directory, const QString &name, int first, int last, int speed);
    bool loop(const QString &directory, const QString &name);
    bool playing() const { return m_timer.isActive(); }
    void stop() { m_timer.stop(); }
    void setSpeed(int speed);

    std::function<void(const QPixmap &)> display;
    std::function<void()> finished;

private:
    bool load(const QString &directory, const QString &name);
    void tick();
    QPixmap compose(const QJsonObject &key) const;

    QString m_path;
    QMap<int, QJsonObject> m_keys;
    QHash<QString, QPixmap> m_images;
    int m_fps = 0, m_end = 0;
    int m_first = 0, m_last = 0, m_speed = 1;
    bool m_loop = false;
    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_elapsed = 0;
};
