#include "gamesettings.h"

#include "saveslot.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

QString GameSettings::filePath()
{
    return QDir::cleanPath(SaveSlotStore::savesRoot()
                           + QStringLiteral("/settings.json"));
}

GameSettings GameSettings::load()
{
    GameSettings settings;
    QFile file(filePath());
    if (!file.open(QIODevice::ReadOnly))
        return settings;

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    settings.mouseSensitivity = qBound(
        0.2, root.value(QStringLiteral("mouseSensitivity")).toDouble(1.0), 3.0);
    const int fps = root.value(QStringLiteral("fpsLimit")).toInt(60);
    settings.fpsLimit = (fps == 0 || fps == 60 || fps == 120) ? fps : 60;
#ifndef Q_OS_ANDROID
    settings.renderThreads = root.value(QStringLiteral("renderThreads")).toInt(0);
#endif
    settings.debugInfo = root.value(QStringLiteral("debugInfo")).toBool(false);
#ifdef Q_OS_ANDROID
    const int mode = root.value(QStringLiteral("cpuMode")).toInt();
    if (mode >= int(CpuMode::System) && mode <= int(CpuMode::BigMain))
        settings.cpuMode = CpuMode(mode);
#endif
    return settings;
}

bool GameSettings::save() const
{
    const QString path = filePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;

    QJsonObject root;
    root.insert(QStringLiteral("mouseSensitivity"), mouseSensitivity);
    root.insert(QStringLiteral("fpsLimit"), fpsLimit);
#ifndef Q_OS_ANDROID
    root.insert(QStringLiteral("renderThreads"), renderThreads);
#endif
    root.insert(QStringLiteral("debugInfo"), debugInfo);
#ifdef Q_OS_ANDROID
    root.insert(QStringLiteral("cpuMode"), int(cpuMode));
#endif

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        qWarning() << "settings: save failed" << path;
        return false;
    }
    return true;
}
