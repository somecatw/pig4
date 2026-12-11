#ifndef MOONBLOCKITEM_H
#define MOONBLOCKITEM_H

#include "item.h"

// 月亮积木：正面点一下翻到背面，背面印着动态生成的数字。
class MoonBlockItem : public Item
{
public:
    MoonBlockItem(QString id, QString name, QString description, QImage icon);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;
};

#endif // MOONBLOCKITEM_H
