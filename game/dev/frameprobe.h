#pragma once

// Opt-in test executable. Sample between consecutive game ticks so coalesced
// updates, missed paints and time spent outside the game loop stay visible.
#include "structures.h"
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QWidget>
#include <chrono>
#include <ctime>
#include <vector>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace FrameProbe {
using Clock = std::chrono::steady_clock;
inline qint64 now()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now().time_since_epoch()).count();
}

inline qint64 cpuNow(clockid_t id)
{
#ifdef __ANDROID__
    timespec ts{};
    clock_gettime(id, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
#else
    Q_UNUSED(id);
    return 0;
#endif
}
inline qint64 threadCpuNow() { return cpuNow(CLOCK_THREAD_CPUTIME_ID); }
inline qint64 processCpuNow() { return cpuNow(CLOCK_PROCESS_CPUTIME_ID); }

struct Scope {
    qint64 &total;
    qint64 start = now();
    explicit Scope(qint64 &t) : total(t) {}
    ~Scope() { total += now() - start; }
};

struct CpuScope {
    qint64 &total;
    qint64 start = threadCpuNow();
    explicit CpuScope(qint64 &t) : total(t) {}
    ~CpuScope() { total += threadCpuNow() - start; }
};

struct Row {
    qint64 start = 0, interval = 0, tick = 0, stage = 0, render = 0;
    qint64 update = 0, paints = 0, viewport = 0, blit = 0, tail = 0;
    qint64 tickCpu = 0, stageCpu = 0, updateCpu = 0, paintsCpu = 0, tailCpu = 0, procCpu = 0;
    int requests = 0, views = 0, triangles = 0, phase = 0;
};
inline Row row;
inline QWidget *window = nullptr, *view = nullptr;
inline std::vector<Row> rows;

// The black-image control still fills the viewport and paints the HUD.
struct Phase {
    const char *name;
    bool full, black, disabled;
    int interval;
    bool windowOnly = false;
};
inline constexpr Phase phases[] = {
    {"partial", false, false, false, 0}, {"full", true, false, false, 0},
    {"no_image", true, true, false, 0}, {"no_updates", false, false, true, 0},
    {"full_repeat", true, false, false, 0}, {"partial_repeat", false, false, false, 0},
    {"full_60", true, false, false, 16}, {"partial_60", false, false, false, 16},
    {"window_only", true, false, false, 0, true}
};
inline bool fullWindow() { return phases[row.phase].full; }
inline bool skipImage() { return phases[row.phase].black; }
inline bool windowOnly() { return phases[row.phase].windowOnly; }

class Application final : public QApplication {
public:
    using QApplication::QApplication;
    bool notify(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::UpdateRequest && obj == window && !inUpdate) {
            inUpdate = true;
            lastPaint = 0;
            lastPaintCpu = 0;
            ++row.requests;
            const auto start = now();
            const qint64 cpuStart = threadCpuNow();
            const bool result = QApplication::notify(obj, event);
            const auto end = now();
            const qint64 cpuEnd = threadCpuNow();
            row.update += end - start;
            row.updateCpu += cpuEnd - cpuStart;
            // This includes Qt bookkeeping and the backing-store flush, not
            // necessarily the time until the display presents a new buffer.
            if (lastPaint) {
                row.tail += end - lastPaint;
                row.tailCpu += cpuEnd - lastPaintCpu;
            }
            inUpdate = false;
            return result;
        }
        if (event->type() == QEvent::Paint && inUpdate && !inPaint && obj->isWidgetType()) {
            inPaint = true;
            const auto start = now();
            const qint64 cpuStart = threadCpuNow();
            const bool result = QApplication::notify(obj, event);
            const qint64 cpuEnd = threadCpuNow();
            lastPaint = now();
            lastPaintCpu = cpuEnd;
            row.paints += lastPaint - start;
            row.paintsCpu += cpuEnd - cpuStart;
            if (obj == view) {
                ++row.views;
                row.viewport += lastPaint - start;
            }
            inPaint = false;
            return result;
        }
        return QApplication::notify(obj, event);
    }
private:
    bool inUpdate = false, inPaint = false;
    qint64 lastPaint = 0, lastPaintCpu = 0;
};

inline bool writeResults()
{
#ifdef __ANDROID__
    const QString dir = qEnvironmentVariable("PIG4_PROBE_DIR",
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
#else
    const QString dir = qEnvironmentVariable("PIG4_PROBE_DIR",
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
#endif
    QDir().mkpath(dir);
    QFile file(QDir(dir).filePath("frames.csv"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QTextStream out(&file);
    out << "mode,start_ns,interval_ns,tick_ns,stage_ns,render_ns,update_ns,paints_ns,"
           "viewport_ns,blit_ns,tail_ns,requests,views,triangles,width,height,dpr,"
           "tick_cpu_ns,stage_cpu_ns,update_cpu_ns,paints_cpu_ns,tail_cpu_ns,proc_cpu_ns\n";
    for (const auto &s : rows)
        out << phases[s.phase].name << ',' << s.start << ',' << s.interval << ','
            << s.tick << ',' << s.stage << ',' << s.render << ',' << s.update << ','
            << s.paints << ',' << s.viewport << ',' << s.blit << ',' << s.tail << ','
            << s.requests << ',' << s.views << ',' << s.triangles << ','
            << window->width() << ',' << window->height() << ',' << window->devicePixelRatioF() << ','
            << s.tickCpu << ',' << s.stageCpu << ',' << s.updateCpu << ','
            << s.paintsCpu << ',' << s.tailCpu << ',' << s.procCpu << '\n';
    out.flush();
    file.close();
    QFile done(QDir(dir).filePath("done.txt"));
    if (done.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done.write(QByteArray::number(rows.size()));
        done.close();
        return true;
    }
    return false;
}

inline void begin(QWidget *w, QWidget *stage, QTimer *timer)
{
    static qint64 phaseStart = 0, lastProcCpu = 0;
    const auto t = now();
    const qint64 pc = processCpuNow();
    if (!lastProcCpu)
        lastProcCpu = pc;
    int phase = row.phase;
    if (!phaseStart) {
        window = w;
        view = stage;
        rows.reserve(16000);
    } else {
        // Drop the first two seconds after launch and 0.8 s after each mode switch.
        const qint64 warmup = phase ? 800000000 : 2000000000;
        if (row.start - phaseStart >= warmup) {
            row.interval = t - row.start;
            row.triangles = frameStat.tcnt;
            row.render = frameStat.frontClipNs + frameStat.vertexProjectNs
                       + frameStat.getFragmentsNs + frameStat.parallelRenderNs;
            row.procCpu = pc - lastProcCpu;
            rows.push_back(row);
        }
        lastProcCpu = pc;
        if (t - phaseStart >= warmup + 3000000000LL) {
            if (++phase == int(std::size(phases))) {
#ifdef __ANDROID__
                __android_log_print(ANDROID_LOG_ERROR, "Pig4CpuProbe",
                                    "phase_done exit mono_ns=%lld", (long long)t);
#endif
                timer->stop();
                QCoreApplication::exit(writeResults() ? 0 : 2);
                return;
            }
            phaseStart = 0;
        }
    }
    if (!phaseStart) {
        phaseStart = t;
        w->setUpdatesEnabled(!phases[phase].disabled);
        timer->setInterval(phases[phase].interval);
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_ERROR, "Pig4CpuProbe",
                            "phase_begin idx=%d name=%s mono_ns=%lld",
                            phase, phases[phase].name, (long long)t);
#endif
    }
    row = {};
    row.phase = phase;
    row.start = t;
}
} // namespace FrameProbe
