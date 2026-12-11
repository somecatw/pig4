#include "item.h"

#include <utility>

Item::Item(QString id, QString name, QString description, QImage icon)
    : m_id(std::move(id))
    , m_name(std::move(name))
    , m_description(std::move(description))
    , m_icon(std::move(icon))
{
}

ItemViewContent *Item::createView(ItemViewContext &, QWidget *)
{
    return nullptr;
}

ItemViewContent *Item::view(ItemViewContext &context, QWidget *parent)
{
    if (m_view == nullptr)
        m_view = createView(context, parent);
    return m_view;
}
