#ifndef CHESTITEM_H
#define CHESTITEM_H

#include "item.h"

// 选中对应的开箱道具点击宝箱，直接领取奖励。
class ChestItem : public Item
{
public:
    ChestItem(QString id, QString name, QString description, QImage icon,
              QString unlockWith, QString gives);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;

    const QString &unlockWith() const { return m_unlockWith; }
    const QString &gives() const { return m_gives; }

private:
    QString m_unlockWith;
    QString m_gives;
};

#endif // CHESTITEM_H
