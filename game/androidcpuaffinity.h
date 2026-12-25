#pragma once

#include "cpuaffinityplan.h"
#include <QString>
#include <sched.h>

class AndroidCpuAffinity
{
public:
    AndroidCpuAffinity() = default;
    ~AndroidCpuAffinity() { reset(); }
    Q_DISABLE_COPY_MOVE(AndroidCpuAffinity)

    CpuMode requested() const { return mode; }
    void apply(CpuMode request);
    void reset();
    QString status() const;

private:
    struct Binding {
        pid_t tid;
        cpu_set_t original;
    };
    bool bind(pid_t tid, const std::vector<int> &cores);
    bool restore();

    std::vector<Binding> saved;
    CpuMode mode = CpuMode::System;
    QString description = QStringLiteral("system");
};
