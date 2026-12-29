#ifndef SAVECONTROLLER_H
#define SAVECONTROLLER_H

#include <QJsonObject>
#include <QString>

class MainWindow;

// 负责游戏快照的序列化、兼容旧存档和恢复。时间线及运行时状态由 GameSession 管理。
class SaveController
{
public:
    explicit SaveController(MainWindow &window);

    QJsonObject capture() const;
    // 时间线节点用的状态：capture() 去掉 format/version 等外层字段。
    QJsonObject captureState() const;
    bool apply(const QJsonObject &root, QString *errorMessage = nullptr);

    bool save(const QString &path, QString *errorMessage = nullptr);
    bool load(const QString &path, QString *errorMessage = nullptr);

private:
    MainWindow &m_window;
};

#endif // SAVECONTROLLER_H
