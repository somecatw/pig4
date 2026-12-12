#ifndef MEDIAPOOL_H
#define MEDIAPOOL_H

#include <QImage>
#include <QString>
#include <QStringList>

// 一张照片在存档里的引用。文件本体在 saves/media/（跨槽位共享，按内容去重）。
struct PhotoEntry
{
    QString media;   // 媒体池文件名，例如 <sha1>.jpg
    QString at;      // ISO 8601 本地时间
    QString room;    // 拍摄时所在房间 id
    QString label;   // 拍摄时的房间显示名（拍照页面上的房间名）
};

class MediaPool
{
public:
    static QString directoryPath();
    static QString filePath(const QString &name);

    // 编码为 JPEG q85（插件缺失时退回 PNG），按内容哈希去重后写入媒体池。
    // 成功返回文件名（含扩展名），失败返回空。
    static QString storeImage(const QImage &image, QString *errorMessage = nullptr);

    // 删除没有任何引用的媒体文件；extraRefs 是尚未落盘的内存引用
    // （当前相册里的照片）。返回删除的文件数。
    static int sweepOrphans(const QStringList &extraRefs);
};

#endif // MEDIAPOOL_H
