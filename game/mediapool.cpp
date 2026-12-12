#include "mediapool.h"

#include "saveslot.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QSaveFile>
#include <QSet>

namespace {

bool encodeImage(const QImage &image, QByteArray *bytes, QString *extension)
{
    if (bytes == nullptr || extension == nullptr || image.isNull())
        return false;
    bytes->clear();

    {
        QBuffer buffer(bytes);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, "jpg");
        writer.setQuality(85);
        if (writer.write(image)) {
            *extension = QStringLiteral("jpg");
            return true;
        }
    }

    bytes->clear();
    {
        QBuffer buffer(bytes);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, "png");
        if (writer.write(image)) {
            *extension = QStringLiteral("png");
            return true;
        }
    }
    bytes->clear();
    return false;
}

} // namespace

QString MediaPool::directoryPath()
{
    return QDir::cleanPath(SaveSlotStore::savesRoot() + QStringLiteral("/media"));
}

QString MediaPool::filePath(const QString &name)
{
    return QDir(directoryPath()).filePath(name);
}

QString MediaPool::storeImage(const QImage &image, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    if (image.isNull()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("没有可保存的画面。");
        return QString();
    }

    QByteArray bytes;
    QString extension;
    if (!encodeImage(image, &bytes, &extension)) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("照片编码失败。");
        return QString();
    }

    const QString name = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex())
        + QLatin1Char('.') + extension;
    const QString dir = directoryPath();
    if (!QDir().mkpath(dir)) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("无法创建照片目录：") + dir;
        return QString();
    }

    const QString path = QDir(dir).filePath(name);
    if (QFileInfo::exists(path))
        return name;

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("无法写入照片：") + path;
        return QString();
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("写入照片失败：") + path;
        return QString();
    }
    return name;
}

int MediaPool::sweepOrphans(const QStringList &extraRefs)
{
    QSet<QString> refs;
    for (const QString &name : extraRefs) {
        if (!name.isEmpty())
            refs.insert(name);
    }
    for (const QString &name : SaveSlotStore().photoMediaRefs()) {
        if (!name.isEmpty())
            refs.insert(name);
    }

    QDir dir(directoryPath());
    if (!dir.exists())
        return 0;

    int removed = 0;
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &file : files) {
        if (refs.contains(file.fileName()))
            continue;
        if (QFile::remove(file.absoluteFilePath()))
            ++removed;
    }
    return removed;
}
