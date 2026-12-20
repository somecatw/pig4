#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct EndingDefinition
{
    QString id;
    QString title;
    int row;
    int column;
    int minutes;
    QStringList stories;
    QString requiredFact;

    int weight() const { return row == 0 ? 15 : row == 1 ? 10 : 1; }
};

// 顺序与原作 Line.ending 一致。尚未接入的路线只预留图鉴位置。
inline const QList<EndingDefinition> &endingDefinitions()
{
    static const QList<EndingDefinition> list = {
        {"lost", "迷失结局", 0, 0, 10, {"_6_End1:module_1"}, "ending.lost"},
        {"awakening", "觉醒结局（真结局）", 0, 1, 30, {"_8_End2:module_1"}, "trigger.end2_secret_door"},
        {"escape", "逃脱结局", 0, 2, 30, {"_14_End3:module_1"}, "ending.escape"},
        {"shadowA", "黑影结局A", 1, 0, 15, {"_10_HYJJ_A:module_1"}, "ending.shadowA"},
        {"shadowB", "黑影结局B", 1, 1, 15, {"_11_HYJJ_B:module_1", "_11_HYJJ_B:module_2"}, "ending.shadowB"},
        {"explosion", "爆炸结局", 1, 2, 30, {"_12_HYJJ_C:module_1"}, "ending.explosion"},
        {"fall", "坠落结局", 2, 0, 0, {"_1_Fall:module_1"}, "ending.fall"},
        {"electrocution", "触电结局", 2, 1, 0, {"_0_Dian:module_2"}, "ending.electrocution"},
        {"gas", "毒气结局", 2, 2, 0, {"_3_Gas:module_1", "_3_Gas:module_window"}, "ending.gas"},
        {"loop", "循环结局", 0, 3, 15, {"_17_AnXian:module_7"}, "ending.loop"},
    };
    return list;
}

struct EndingResult
{
    bool unlocked = false;
    int seconds = -1;
    int score = 0;
    QString grade;

    static EndingResult calculate(int minutes, int seconds, bool loaded);
};
