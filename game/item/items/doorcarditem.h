#ifndef DOORCARDITEM_H
#define DOORCARDITEM_H

#include "item.h"

// 泳池卡显示镜像编号，循环线研究室的卡显示放大镜和搜索坐标。
class DoorCardItem : public Item
{
public:
    DoorCardItem(QString id, QString name, QString description, QImage icon);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;
};

#endif // DOORCARDITEM_H
