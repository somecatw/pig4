#ifndef GAMESETTINGS_H
#define GAMESETTINGS_H

#include <QString>
#ifdef Q_OS_ANDROID
#include "cpuaffinityplan.h"
#endif

// 3D 相关的用户设置，绿色存放：saves/settings.json（随 PIG4_SAVE_DIR 走）。
struct GameSettings
{
    double mouseSensitivity = 1.0;   // 0.2 – 3.0
    int fpsLimit = 60;               // 60 / 120 / 0 = 不限
    int renderThreads = 0;          // 0 = 自动
    bool debugInfo = false;
#ifdef Q_OS_ANDROID
    CpuMode cpuMode = CpuMode::System;
#endif

    static GameSettings load();
    bool save() const;
    static QString filePath();
};

#endif // GAMESETTINGS_H
