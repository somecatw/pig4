#pragma once

#include <QElapsedTimer>
#include <QString>

struct APerformanceHintSession;

// All calls run on the Qt GUI thread. One sample covers one window update.
class AndroidFrameHints
{
public:
    AndroidFrameHints() = default;
    ~AndroidFrameHints() { stop(); }
    Q_DISABLE_COPY_MOVE(AndroidFrameHints)

    void beginFrame(int fps);
    void finishFrame();
    void stop();
    QString status() const;

private:
    APerformanceHintSession *session = nullptr;
    QElapsedTimer work;
    qint64 targetNs = 0;
    qint64 lastNs = 0;
    int threadCount = 0;
    bool unavailable = false;
};
