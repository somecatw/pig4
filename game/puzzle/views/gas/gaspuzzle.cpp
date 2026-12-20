#include "gaspuzzle.h"

#include "door.h"
#include "itemicons.h"
#include <QPainter>

namespace {
QString rackItemName(const QString &id)
{
    if (id == QLatin1String("shotgun"))
        return QStringLiteral("霰弹枪");
    if (id == QLatin1String("clothes_fork"))
        return QStringLiteral("晾衣叉");
    return {};
}
}

QImage GasPuzzle::rackImage(const QString &item)
{
    QImage image(512, 128, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    for (int x : {110, 390}) {
        p.fillRect(x, 43, 15, 56, QColor(23, 21, 19));
        p.fillRect(x + 2, 45, 11, 3, QColor(108, 104, 92));
    }
    if (!item.isEmpty()) {
        const QImage icon = ItemIcons::imageIcon(item + QStringLiteral(".png"));
        const QSize size = icon.size().scaled(502, 105, Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((512 - size.width()) / 2, 63 - size.height() / 2),
                          size), icon);
    }
    for (int x : {110, 390})
        p.fillRect(x, 82, 15, 14, QColor(55, 51, 48));
    return image;
}

void GasPuzzle::bindEntrances(Door *door, Door *window)
{
    m_door = door;
    m_window = window;
    syncEntrances();
}

void GasPuzzle::syncEntrances() const
{
    // 放气时合上门窗但不回锁。犹豫后推开却没进去，也不能一直敞开。
    for (Door *door : {m_door, m_window}) {
        if (!door)
            continue;
        door->setOpenDuration(leaking() ? 5.0f : 0.0f);
        if (leaking() && door->isOpen())
            door->close();
    }
}

void GasPuzzle::applyWorldAppearance(MeshActor *)
{
    setWorldTexture(rackImage(m_item));
}

QString GasPuzzle::promptText(const QString &selected) const
{
    const QString name = rackItemName(selected);
    if (!name.isEmpty())
        return QStringLiteral("放上") + name;
    return leaking() ? QString() : QStringLiteral("取下") + rackItemName(m_item);
}

void GasPuzzle::interact(const QString &selected)
{
    const QString previous = m_item;
    const QString name = rackItemName(selected);
    m_item = name.isEmpty() ? QString() : selected;
    if (m_item == previous)
        return;
    syncEntrances();
    refreshWorldState();
    if (!m_item.isEmpty())
        emit itemConsumed(m_item);
    if (!previous.isEmpty())
        emit itemGranted(previous);
    if (!name.isEmpty())
        emit noticeRequested(QStringLiteral("放上了%1。").arg(name));
}

QJsonObject GasPuzzle::saveState() const
{
    return {{QStringLiteral("item"), m_item}};
}

bool GasPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    const QString item = state.value(QStringLiteral("item")).toString(QStringLiteral("shotgun"));
    if (!item.isEmpty() && rackItemName(item).isEmpty()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("404 挂架上的物品无效。");
        return false;
    }
    m_item = item;
    syncEntrances();
    return true;
}
