#ifndef SAVECONTROLLER_H
#define SAVECONTROLLER_H

#include <QJsonObject>
#include <QString>

class MainWindow;

// 采集/恢复一局游戏的全部持久状态。放在独立类里，避免 MainWindow
// 再长回两千行；MainWindow 只暴露 saveGame/loadGame 两个入口。
class SaveController
{
public:
    explicit SaveController(MainWindow &window);

    QJsonObject capture() const;
    bool apply(const QJsonObject &root, QString *errorMessage = nullptr);

    bool save(const QString &path, QString *errorMessage = nullptr);
    bool load(const QString &path, QString *errorMessage = nullptr);

private:
    MainWindow &m_window;
};

#endif // SAVECONTROLLER_H
