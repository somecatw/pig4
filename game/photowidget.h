#pragma once

#include "mediapool.h"
#include <QJsonArray>
#include <QLabel>

class AlbumView;
class Stage3D;

// 拍照反馈直接覆盖游戏画面，照片列表同时供相册和存档使用。
class PhotoWidget final : public QLabel
{
    Q_OBJECT
public:
    explicit PhotoWidget(Stage3D *stage);
    void capture(const QString &room, const QString &label);
    AlbumView *createAlbum();
    void sweepOrphans() const;
    void clearPhotos() { m_photos.clear(); }
    QJsonArray saveState() const;
    void restoreState(const QJsonArray &photos);
    QString removeLast();

signals:
    void noticeRequested(const QString &text, int durationMs);

private:
    Stage3D *m_stage;
    QList<PhotoEntry> m_photos;
};
