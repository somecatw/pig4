#include "inventorywidget.h"
#include "itemdb.h"
#include "itemui.h"
#include "inputmode.h"
#include "itemdrag.h"

#include <QApplication>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

InventoryWidget::InventoryWidget(ItemDatabase &db, QWidget *parent)
    : QWidget(parent), m_db(db), m_detail(new ItemDetailView(this))
{
    m_detail->hide();
    m_context.selectedItemId = [this] { return selectedId(); };
    m_context.hasItem = [this](const QString &id) { return contains(id); };
    m_context.itemName = [this](const QString &id) {
        const Item *item = m_db.item(id);
        return item ? item->name() : id;
    };
    m_context.consumeItem = [this](const QString &id) { removeItem(id); };
    m_context.grantItem = [this](const QString &id) { addItem(id); };
    m_context.closeView = [this] { emit closeDetailRequested(); };
    m_detail->setContext(&m_context);
    connect(m_detail, &OverlayContent::closeRequested, this, &InventoryWidget::closeDetailRequested);
    connect(m_detail, &ItemDetailView::combineRequested, this, &InventoryWidget::combineItem);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);
    auto *pageRow = new QWidget(this);
    auto *pageLayout = new QHBoxLayout(pageRow);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(2);
    for (int i = 0; i < PageCount; ++i) {
        m_pageTabs[i] = new QLabel(QString::number(i + 1), pageRow);
        m_pageTabs[i]->setObjectName("pageTab");
        m_pageTabs[i]->setAlignment(Qt::AlignCenter);
        m_pageTabs[i]->setFixedHeight(22);
        m_pageTabs[i]->setCursor(Qt::PointingHandCursor);
        m_pageTabs[i]->setToolTip(QStringLiteral("背包第 %1 页").arg(i + 1));
        m_pageTabs[i]->installEventFilter(this);
        pageLayout->addWidget(m_pageTabs[i], 1);
    }
    root->addWidget(pageRow);

    m_itemName = new QLabel(this);
    m_itemName->setObjectName("itemName");
    m_itemName->setAlignment(Qt::AlignCenter);
    m_itemName->setFixedHeight(18);
    root->addWidget(m_itemName);

    auto *gridWidget = new QWidget(this);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);
    grid->setAlignment(Qt::AlignTop | Qt::AlignHCenter);

    for (int i = 0; i < SlotCount; ++i) {
        auto *slot = new QToolButton(gridWidget);
        slot->setProperty("invSlot", true);
        slot->setProperty("selected", false);
        slot->setFixedSize(80, 80);
        slot->setIconSize(QSize(72, 72));
        slot->setFocusPolicy(Qt::NoFocus);
        slot->setAutoRaise(false);
        slot->setToolButtonStyle(Qt::ToolButtonIconOnly);
        connect(slot, &QToolButton::clicked, this, [this, i] {
            if (itemIndexForSlot(i) >= m_items.size()) {
                m_lastTap.invalidate();
                return;
            }
            // 用松手后的完整点击判定双击，第二次按下仍然可以拖动道具。
            if (usesTouchControls()) {
                if (m_selection == i && m_lastTap.isValid()
                    && m_lastTap.elapsed() < QApplication::doubleClickInterval()) {
                    m_lastTap.invalidate();
                    emit inspectRequested();
                    return;
                }
                m_lastTap.start();
            }
            setSelection(i);
            emit selectionChanged();
        });
        slot->installEventFilter(this);
        m_slots[i] = slot;
        grid->addWidget(slot, i / Columns, i % Columns);
    }
    root->addWidget(gridWidget);

    if (!usesTouchControls()) {
        auto *hint = new QLabel(QStringLiteral("Q/E 切换 · R 查看"), this);
        hint->setObjectName("invHint");
        hint->setTextFormat(Qt::PlainText);
        hint->setWordWrap(true);
        hint->setAlignment(Qt::AlignCenter);
        hint->setFixedHeight(32);
        root->addWidget(hint);
    }

    root->addStretch(1);
    setPage(0);
}

bool InventoryWidget::eventFilter(QObject *watched, QEvent *event)
{
    for (int i = 0; i < PageCount; ++i) {
        if (m_pageTabs[i] == watched) {
            if (event->type() == QEvent::MouseButtonPress) {
                auto *mouse = static_cast<QMouseEvent *>(event);
                if (mouse->button() == Qt::LeftButton) {
                    selectPage(i);
                    return true;
                }
            }
            return QWidget::eventFilter(watched, event);
        }
    }

    int slot = -1;
    for (int i = 0; i < SlotCount; ++i) {
        if (m_slots[i] == watched) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::MouseButtonPress
        || (usesTouchControls() && event->type() == QEvent::MouseButtonDblClick)) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            const int itemIndex = itemIndexForSlot(slot);
            if (itemIndex >= 0 && itemIndex < m_items.size()) {
                m_dragSlot = slot;
                m_dragStartPos = mouse->position().toPoint();
            } else {
                m_dragSlot = -1;
            }
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (m_dragSlot == slot && (mouse->buttons() & Qt::LeftButton)) {
            const QPoint delta = mouse->position().toPoint() - m_dragStartPos;
            if (delta.manhattanLength() >= QApplication::startDragDistance()) {
                const int itemIndex = itemIndexForSlot(slot);
                if (itemIndex >= 0 && itemIndex < m_items.size()) {
                    const InventorySlot item = m_items[itemIndex];
                    m_dragSlot = -1;
                    m_lastTap.invalidate();
                    if (auto *button = qobject_cast<QToolButton *>(watched))
                        button->setDown(false);
                    // exec 会进入 Qt 的拖放事件循环；游戏渲染由定时器继续驱动。
                    ItemDrag::exec(qobject_cast<QWidget *>(watched), item.id, item.icon);
                    return true;
                }
            }
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        if (m_dragSlot == slot)
            m_dragSlot = -1;
    }

    return QWidget::eventFilter(watched, event);
}

void InventoryWidget::refreshSlot(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= SlotCount)
        return;
    QToolButton *slot = m_slots[slotIndex];
    const int itemIndex = itemIndexForSlot(slotIndex);
    if (itemIndex >= 0 && itemIndex < m_items.size()) {
        const InventorySlot &item = m_items[itemIndex];
        slot->setIcon(QIcon(QPixmap::fromImage(item.icon)));
        slot->setToolTip(item.name);
        slot->setAccessibleName(item.name);
    } else {
        slot->setIcon(QIcon());
        slot->setToolTip(QString());
        slot->setAccessibleName(QString());
    }
}

void InventoryWidget::refreshPage()
{
    for (int i = 0; i < SlotCount; ++i)
        refreshSlot(i);

    for (int i = 0; i < PageCount; ++i) {
        QLabel *tab = m_pageTabs[i];
        tab->setProperty("pageCurrent", i == m_page);
        tab->style()->unpolish(tab);
        tab->style()->polish(tab);
        tab->update();
    }
}

void InventoryWidget::refreshSelectionStyle()
{
    for (int i = 0; i < SlotCount; ++i) {
        m_slots[i]->setProperty("selected", i == m_selection);
        m_slots[i]->style()->unpolish(m_slots[i]);
        m_slots[i]->style()->polish(m_slots[i]);
        m_slots[i]->update();
    }
}

void InventoryWidget::refreshSelectionName()
{
    const int itemIndex = itemIndexForSlot(m_selection);
    if (m_selection >= 0 && itemIndex >= 0 && itemIndex < m_items.size())
        m_itemName->setText(m_items[itemIndex].name);
    else
        m_itemName->clear();
}

void InventoryWidget::setSelection(int localIndex)
{
    if (localIndex < 0 || localIndex >= SlotCount
        || itemIndexForSlot(localIndex) >= m_items.size())
        localIndex = -1;
    m_selection = localIndex;
    refreshSelectionStyle();
    refreshSelectionName();
}

void InventoryWidget::setPage(int page)
{
    page = std::clamp(page, 0, PageCount - 1);
    m_page = page;
    m_dragSlot = -1;
    m_lastTap.invalidate();
    if (m_selection >= 0 && itemIndexForSlot(m_selection) >= m_items.size())
        m_selection = -1;
    refreshPage();
    refreshSelectionStyle();
    refreshSelectionName();
}

QStringList InventoryWidget::ids() const
{
    QStringList result;
    for (const auto &item : m_items) result.append(item.id);
    return result;
}

int InventoryWidget::indexOf(const QString &id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].id == id) return i;
    return -1;
}

QString InventoryWidget::selectedId() const
{
    return index() < 0 ? QString() : m_items.at(index()).id;
}

InventoryWidget::InventorySlot InventoryWidget::slotFor(const QString &id) const
{
    const Item *item = m_db.item(id);
    return {id, item ? item->name() : id, item ? item->icon() : QImage()};
}

void InventoryWidget::select(int i)
{
    i = m_items.isEmpty() ? -1 : std::clamp(i, 0, count() - 1);
    setPage(i < 0 ? 0 : i / SlotsPerPage);
    setSelection(i < 0 ? -1 : i % SlotsPerPage);
    emit selectionChanged();
}

void InventoryWidget::cycle(int delta)
{
    if (m_items.isEmpty()) return;
    const int i = index() < 0 && delta < 0 ? 0 : index();
    select((i + delta + count()) % count());
}

void InventoryWidget::selectPage(int page)
{
    if (page == m_page && index() >= 0) return;
    setPage(page);
    setSelection(0);
    emit selectionChanged();
}

void InventoryWidget::restore(const QStringList &ids, int selected)
{
    m_activeId.clear();
    m_items.clear();
    for (const auto &id : ids) m_items.append(slotFor(id));
    select(selected);
    emit contentsChanged(false);
}

void InventoryWidget::addItem(const QString &id)
{
    if (!contains(id)) {
        if (!m_db.item(id)) qWarning() << "addItem: unknown item id" << id;
        m_items.append(slotFor(id));
    }
    emit itemGranted(id);
    select(indexOf(id));
    emit contentsChanged(true);
}

bool InventoryWidget::removeItem(const QString &id)
{
    const int pos = indexOf(id);
    if (pos < 0) return false;
    const int old = index();
    m_items.removeAt(pos);
    select(old > pos ? old - 1 : old);
    emit contentsChanged(true);
    return true;
}

bool InventoryWidget::prepareDetail()
{
    const QString id = selectedId();
    Item *item = m_db.item(id);
    if (!item) return false;
    m_activeId = id;
    QStringList candidates;
    for (const auto &recipe : item->combines())
        if (contains(recipe.with)) candidates.append(recipe.with);
    m_detail->setItem(item, candidates);
    return true;
}

void InventoryWidget::clearDetail()
{
    m_activeId.clear();
    m_detail->clearItem();
    m_detail->hide();
}

void InventoryWidget::combineItem(const QString &otherId)
{
    if (m_activeId.isEmpty() || m_activeId == otherId)
        return;

    const Item *base = m_db.item(m_activeId);
    if (base == nullptr)
        return;

    const ItemCombine *recipe = nullptr;
    for (const ItemCombine &candidate : base->combines()) {
        if (candidate.with == otherId) {
            recipe = &candidate;
            break;
        }
    }
    if (recipe == nullptr)
        return;
    if (!contains(m_activeId) || !contains(otherId))
        return;

    const QString notice = recipe->notice.isEmpty()
        ? QStringLiteral("组合成功。") : recipe->notice;

    removeItem(m_activeId);
    removeItem(otherId);
    addItem(recipe->result);
    emit closeDetailRequested();
    emit noticeRequested(notice);
}
