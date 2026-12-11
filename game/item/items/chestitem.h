#ifndef CHESTITEM_H
#define CHESTITEM_H

#include "item.h"

// 宝箱（原版 _33_Box）：选中金质小钥匙点击开箱，再点一下拿走日记本。
class ChestItem : public Item
{
public:
    ChestItem(QString id, QString name, QString description, QImage icon,
              QImage openIcon, QString unlockWith, QString gives);
    QImage icon() const override { return m_opened ? m_openIcon : m_icon; }
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;

    bool opened() const { return m_opened; }
    void setOpened(bool opened) { m_opened = opened; }
    const QString &unlockWith() const { return m_unlockWith; }
    const QString &gives() const { return m_gives; }
    const QImage &openIcon() const { return m_openIcon; }

private:
    QImage m_openIcon;
    QString m_unlockWith;
    QString m_gives;
    bool m_opened = false;
};

#endif // CHESTITEM_H
