#ifndef PAPERITEM_H
#define PAPERITEM_H

#include "item.h"

// 纸团：点一下展开；沾水后的纸团正面印着红色机关线索。
class PaperItem : public Item
{
public:
    PaperItem(QString id, QString name, QString description, QImage icon,
              bool wet);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;

private:
    bool m_wet = false;
};

class BloodPaperItem final : public Item
{
public:
    using Item::Item;
    ItemViewContent *createView(ItemViewContext &, QWidget *parent) override;
};

#endif // PAPERITEM_H
