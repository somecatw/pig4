#pragma once

#include <atomic>
#include <thread>

struct AChoreographer;
struct ALooper;
class MainWindow;

// Runs an AChoreographer on a private ALooper thread and posts vsync-aligned
// updateFrame() calls onto MainWindow's Qt thread.
class AndroidVsync
{
public:
    explicit AndroidVsync(MainWindow *window);
    ~AndroidVsync();
    AndroidVsync(const AndroidVsync &) = delete;
    AndroidVsync &operator=(const AndroidVsync &) = delete;

    void setFpsLimit(int fps);

private:
    void run();
    void postNext();
    static void frameThunk(long frameTimeNanos, void *data);
    void handleFrame(int64_t frameTimeNanos);

    MainWindow *window;
    std::thread thread;
    std::atomic<ALooper *> looper{nullptr};
    std::atomic<bool> running{true};
    std::atomic<int> fpsLimit{60};
    std::atomic<int64_t> lastTickNs{0};
    AChoreographer *choreo = nullptr;
};
