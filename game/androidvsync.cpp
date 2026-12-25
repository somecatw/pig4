#include "androidvsync.h"
#include "mainwindow.h"

#include <QMetaObject>
#include <android/choreographer.h>
#include <android/looper.h>

AndroidVsync::AndroidVsync(MainWindow *w)
    : window(w)
{
    thread = std::thread(&AndroidVsync::run, this);
}

AndroidVsync::~AndroidVsync()
{
    running.store(false, std::memory_order_release);
    if (ALooper *l = looper.load(std::memory_order_acquire))
        ALooper_wake(l);
    if (thread.joinable())
        thread.join();
}

void AndroidVsync::setFpsLimit(int fps)
{
    fpsLimit.store(fps, std::memory_order_relaxed);
    lastTickNs.store(0, std::memory_order_relaxed);
}

void AndroidVsync::postNext()
{
    // API 24 entry point. On arm64 (LP64) long is 64-bit, matching frameTimeNanos.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    AChoreographer_postFrameCallback(choreo, &AndroidVsync::frameThunk, this);
#pragma clang diagnostic pop
}

void AndroidVsync::run()
{
    ALooper *l = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    looper.store(l, std::memory_order_release);
    choreo = AChoreographer_getInstance();
    if (!choreo)
        return;

    postNext();
    while (running.load(std::memory_order_acquire))
        ALooper_pollOnce(100, nullptr, nullptr, nullptr);
}

void AndroidVsync::frameThunk(long frameTimeNanos, void *data)
{
    static_cast<AndroidVsync *>(data)->handleFrame(int64_t(frameTimeNanos));
}

void AndroidVsync::handleFrame(int64_t frameTimeNanos)
{
    if (!running.load(std::memory_order_acquire))
        return;
    // Re-arm before dispatching so the vsync chain stays alive.
    postNext();

    const int fps = fpsLimit.load(std::memory_order_relaxed);
    const int64_t lastNs = lastTickNs.load(std::memory_order_relaxed);
    if (fps > 0) {
        const int64_t period = 1000000000LL / fps;
        // ~0.7 ms tolerance avoids dropping a vsync due to nanosecond jitter.
        if (lastNs != 0 && frameTimeNanos - lastNs < period - 700000)
            return;
    }
    lastTickNs.store(frameTimeNanos, std::memory_order_relaxed);

    MainWindow *w = window;
    QMetaObject::invokeMethod(w, [w] { w->updateFrame(); }, Qt::QueuedConnection);
}
