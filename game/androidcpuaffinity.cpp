#include "androidcpuaffinity.h"
#include "parallel_render.h"

#include <QDebug>
#include <QFile>
#include <QStringList>
#include <cerrno>
#include <unistd.h>

namespace {
std::map<int, int> readRatings()
{
    // Read hardware limits, never the temporary scaling_max_freq cap. Some
    // Android builds expose capacity but restrict access to cpufreq.
    const long count = sysconf(_SC_NPROCESSORS_CONF);
    if (count <= 1 || count > CPU_SETSIZE)
        return {};
    for (auto attribute : {"cpufreq/cpuinfo_max_freq", "cpu_capacity"}) {
        std::map<int, int> ratings;
        for (int cpu = 0; cpu < count; ++cpu) {
            QFile file(QStringLiteral("/sys/devices/system/cpu/cpu%1/%2")
                       .arg(cpu).arg(QString::fromLatin1(attribute)));
            if (!file.open(QIODevice::ReadOnly))
                break;
            const int rating = file.readAll().trimmed().toInt();
            if (rating <= 0)
                break;
            ratings[cpu] = rating;
        }
        if (int(ratings.size()) == count && !planAffinity(CpuMode::Split, ratings).gui.empty())
            return ratings;
    }
    return {};
}

QString coreList(const std::vector<int> &cores)
{
    if (cores.empty())
        return QStringLiteral("system");
    QStringList parts;
    for (int cpu : cores)
        parts << QString::number(cpu);
    return parts.join(QLatin1Char(','));
}

QString maskList(const cpu_set_t &mask)
{
    std::vector<int> cores;
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
        if (CPU_ISSET(cpu, &mask))
            cores.push_back(cpu);
    return cores.empty() ? QStringLiteral("none") : coreList(cores);
}
}

bool AndroidCpuAffinity::bind(pid_t tid, const std::vector<int> &cores)
{
    cpu_set_t before{}, target{}, actual{};
    const auto fail = [&](const QString &reason) {
        description = QStringLiteral("T%1 %2").arg(tid).arg(reason);
        return false;
    };
    if (tid <= 0)
        return fail(QStringLiteral("invalid tid"));
    if (sched_getaffinity(tid, sizeof(before), &before) != 0)
        return fail(QStringLiteral("get errno %1").arg(errno));
    for (int cpu : cores) {
        if (!CPU_ISSET(cpu, &before))
            return fail(QStringLiteral("allowed %1").arg(maskList(before)));
        CPU_SET(cpu, &target);
    }
    if (sched_setaffinity(tid, sizeof(target), &target) != 0)
        return fail(QStringLiteral("set errno %1").arg(errno));
    saved.push_back({tid, before});
    if (sched_getaffinity(tid, sizeof(actual), &actual) != 0)
        return fail(QStringLiteral("readback errno %1").arg(errno));
    if (!CPU_EQUAL(&actual, &target))
        return fail(QStringLiteral("set %1 got %2").arg(coreList(cores), maskList(actual)));
    return true;
}

bool AndroidCpuAffinity::restore()
{
    requestRenderThreads(0);
    // A transition to the background can temporarily restrict the cpuset.
    // Keep failed restores for the next foreground transition.
    std::erase_if(saved, [](const Binding &b) {
        cpu_set_t actual{};
        return sched_setaffinity(b.tid, sizeof(b.original), &b.original) == 0
            && sched_getaffinity(b.tid, sizeof(actual), &actual) == 0
            && CPU_EQUAL(&actual, &b.original);
    });
    return saved.empty();
}

void AndroidCpuAffinity::reset()
{
    mode = CpuMode::System;
    description = restore() ? QStringLiteral("system") : QStringLiteral("restore pending");
}

void AndroidCpuAffinity::apply(CpuMode request)
{
    reset();
    mode = request;
    if (request == CpuMode::System || !saved.empty())
        return;

    const auto plan = planAffinity(request, readRatings());
    if (plan.gui.empty()) {
        description = QStringLiteral("system (unknown topology)");
        return;
    }

    bool ok = bind(gettid(), plan.gui);
    if (ok && !plan.render.empty()) {
        requestRenderThreads(std::min(autoRenderThreads(), int(plan.render.size())));
        applyRenderThreads();
        for (auto tid : taskDispatcher.disp.workerThreadIds()) {
            if (!bind(tid, plan.render)) {
                ok = false;
                break;
            }
        }
    }
    if (!ok) {
        description.prepend(restore() ? QStringLiteral("system | ") : QStringLiteral("restore pending | "));
        qWarning() << "CPU affinity:" << description;
        return;
    }
    description = QStringLiteral("Qt %1  workers %2").arg(coreList(plan.gui), coreList(plan.render));
    qInfo() << "CPU affinity:" << description;
}

QString AndroidCpuAffinity::status() const
{
    return QStringLiteral("CPU %1  %2").arg(sched_getcpu()).arg(description);
}
