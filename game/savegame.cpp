#include "savegame.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

namespace
{
void setError(QString *errorMessage, const QString &text)
{
    if (errorMessage != nullptr)
        *errorMessage = text;
}
}

namespace SaveGame
{

QString defaultDirectory()
{
    QString base = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::currentPath() + QStringLiteral("/saves");
    return base + QStringLiteral("/saves");
}

QString slotPath(int slot)
{
    const int clamped = qBound(1, slot, 3);
    return QDir(defaultDirectory())
        .filePath(QStringLiteral("save_%1.json").arg(clamped));
}

QString autoSavePath(int index)
{
    const int clamped = qBound(0, index, 2);
    return QDir(defaultDirectory())
        .filePath(QStringLiteral("autosave_%1.json").arg(clamped));
}

bool writeFile(const QString &path, const QJsonObject &root,
               QString *errorMessage)
{
    if (path.isEmpty()) {
        setError(errorMessage, QStringLiteral("存档路径为空。"));
        return false;
    }

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(errorMessage, QStringLiteral("无法创建存档目录：")
                                   + info.absolutePath());
        return false;
    }

    QJsonObject payload = root;
    payload.insert(QStringLiteral("savedAt"),
                   QDateTime::currentDateTime().toString(Qt::ISODate));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(errorMessage, QStringLiteral("无法写入存档：") + path
                                   + QStringLiteral("（") + file.errorString()
                                   + QStringLiteral("）"));
        return false;
    }

    const QByteArray bytes =
        QJsonDocument(payload).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        setError(errorMessage, QStringLiteral("写入存档失败：") + path);
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(errorMessage, QStringLiteral("提交存档失败：") + path
                                   + QStringLiteral("（") + file.errorString()
                                   + QStringLiteral("）"));
        return false;
    }
    return true;
}

bool readFile(const QString &path, QJsonObject *root, QString *errorMessage)
{
    if (root == nullptr) {
        setError(errorMessage, QStringLiteral("读档输出为空。"));
        return false;
    }
    *root = {};

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setError(errorMessage, QStringLiteral("无法读取存档：") + path
                                   + QStringLiteral("（") + file.errorString()
                                   + QStringLiteral("）"));
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(),
                                                            &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(errorMessage, QStringLiteral("存档格式错误：")
                                   + parseError.errorString());
        return false;
    }

    *root = document.object();
    if (root->value(QStringLiteral("format")).toString()
        != QStringLiteral("pig4-save")) {
        setError(errorMessage, QStringLiteral("这不是 pig4 存档。"));
        return false;
    }
    if (root->value(QStringLiteral("version")).toInt()
        > FormatVersion) {
        setError(errorMessage, QStringLiteral("存档版本比当前游戏新。"));
        return false;
    }
    return true;
}

} // namespace SaveGame
