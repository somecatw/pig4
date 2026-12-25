#include "androidframehints.h"
#include "parallel_render.h"

#include <QDebug>
#include <android/performance_hint.h>
#include <unistd.h>

void AndroidFrameHints::beginFrame(int fps)
{
    if (unavailable)
        return;

    const qint64 budget = 1'000'000'000LL / fps;
    if (budget != targetNs) {
        stop();
        if (__builtin_available(android 33, *)) {
            if (auto *manager = APerformanceHint_getManager()) {
                auto tids = taskDispatcher.disp.workerThreadIds();
                tids.insert(tids.begin(), gettid());
                session = APerformanceHint_createSession(manager, tids.data(), tids.size(), budget);
                threadCount = int(tids.size());
                if (!session) {
                    // Keep the critical thread if the device rejects the group.
                    session = APerformanceHint_createSession(manager, tids.data(), 1, budget);
                    threadCount = 1;
                }
            }
        }
        if (!session) {
            unavailable = true;
            qWarning() << "ADPF session unavailable";
            return;
        }
        targetNs = budget;
        qInfo() << "ADPF session:" << threadCount << "threads, target ns" << targetNs;
    }
    work.start();
}

void AndroidFrameHints::finishFrame()
{
    if (!work.isValid())
        return;
    const auto ns = work.nsecsElapsed();
    work.invalidate();
    if (ns <= 0)
        return;
    if (__builtin_available(android 33, *)) {
        if (const int error = APerformanceHint_reportActualWorkDuration(session, ns)) {
            qWarning() << "ADPF report failed:" << error;
            stop();
            unavailable = true;
            return;
        }
        lastNs = ns;
    }
}

void AndroidFrameHints::stop()
{
    if (session) {
        if (__builtin_available(android 33, *))
            APerformanceHint_closeSession(session);
    }
    session = nullptr;
    targetNs = lastNs = 0;
    work.invalidate();
}

QString AndroidFrameHints::status() const
{
    if (unavailable)
        return QStringLiteral("ADPF unavailable");
    if (!lastNs)
        return QStringLiteral("ADPF idle");
    return QStringLiteral("ADPF %1T  %2 / %3 ms")
        .arg(threadCount).arg(lastNs / 1e6, 0, 'f', 2).arg(targetNs / 1e6, 0, 'f', 2);
}
