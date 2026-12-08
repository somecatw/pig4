#ifndef SAVEGAME_H
#define SAVEGAME_H

#include <QJsonObject>
#include <QString>

// 存档文件的格式读写。游戏状态采集/恢复在 SaveController 里，
// 这里只负责版本、目录和原子写入。
namespace SaveGame
{
constexpr int FormatVersion = 1;

QString defaultDirectory();
QString slotPath(int slot);
QString autoSavePath(int index);

bool writeFile(const QString &path, const QJsonObject &root,
               QString *errorMessage = nullptr);
bool readFile(const QString &path, QJsonObject *root,
              QString *errorMessage = nullptr);
}

#endif // SAVEGAME_H
