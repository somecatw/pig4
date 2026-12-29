#include "photowidget.h"
#include "albumview.h"
#include "stage3d.h"
#include <QDateTime>
#include <QJsonObject>
#include <QTimer>

PhotoWidget::PhotoWidget(Stage3D *stage)
    : QLabel(stage), m_stage(stage)
{
    setObjectName(QStringLiteral("photoFlash"));
    setAlignment(Qt::AlignCenter);
    setText(QStringLiteral("拍照中..."));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(0, 0, 0, 190); color: #ffffff; font-size: 22px; }"));
    hide();
}

void PhotoWidget::capture(const QString &room, const QString &label)
{
    if (!isHidden()) return;
    if (m_photos.size() >= 24) {
        emit noticeRequested(QStringLiteral("相册已满（24 张）。"), 2000);
        return;
    }
    const QImage &photoFrame = m_stage->presentedFrame();
    if (photoFrame.isNull()) {
        emit noticeRequested(QStringLiteral("现在不能拍照。"), 1600);
        return;
    }

    QString error;
    const QString media = MediaPool::storeImage(photoFrame, &error);
    if (media.isEmpty()) {
        emit noticeRequested(error.isEmpty() ? QStringLiteral("拍照失败。") : error,
                       2200);
        return;
    }

    PhotoEntry entry;
    entry.media = media;
    entry.at = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    entry.room = room;
    entry.label = label;
    m_photos.append(entry);

    setGeometry(m_stage->rect());
    show();
    raise();
    QTimer::singleShot(260, this, [this] {
        hide();
        emit noticeRequested(QStringLiteral("已存入相册（%1/24）").arg(m_photos.size()), 1400);
    });
}

AlbumView *PhotoWidget::createAlbum()
{
    auto *view = new AlbumView(&m_photos);
    connect(view, &AlbumView::photoRemoved, this, &PhotoWidget::sweepOrphans);
    return view;
}

QString PhotoWidget::removeLast()
{
    if (m_photos.isEmpty()) return {};
    const QString media = m_photos.takeLast().media;
    sweepOrphans();
    return media;
}

void PhotoWidget::sweepOrphans() const
{
    QStringList refs;
    for (const auto &photo : m_photos)
        if (!photo.media.isEmpty()) refs.append(photo.media);
    MediaPool::sweepOrphans(refs);
}

QJsonArray PhotoWidget::saveState() const
{
    QJsonArray photos;
    for (const PhotoEntry &photo : m_photos) {
        QJsonObject entry;
        entry.insert(QStringLiteral("media"), photo.media);
        entry.insert(QStringLiteral("at"), photo.at);
        entry.insert(QStringLiteral("room"), photo.room);
        entry.insert(QStringLiteral("label"), photo.label);
        photos.append(entry);
    }
    return photos;
}

void PhotoWidget::restoreState(const QJsonArray &photos)
{
    m_photos.clear();
    for (const QJsonValue &value : photos) {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        PhotoEntry photo;
        photo.media = entry.value(QStringLiteral("media")).toString();
        photo.at = entry.value(QStringLiteral("at")).toString();
        photo.room = entry.value(QStringLiteral("room")).toString();
        photo.label = entry.value(QStringLiteral("label")).toString();
        if (!photo.media.isEmpty())
            m_photos.append(photo);
    }
}
