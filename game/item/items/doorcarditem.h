#ifndef DOORCARDITEM_H
#define DOORCARDITEM_H

#include "item.h"

// 门禁卡：编号用浅灰色镜像印在卡面上（原作就是反着印的）。
class DoorCardItem : public Item
{
public:
    DoorCardItem(QString id, QString name, QString description, QImage icon);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;
};

#endif // DOORCARDITEM_H
