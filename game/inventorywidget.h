#pragma once

#include "item.h"
#include <QElapsedTimer>
#include <QWidget>

class ItemDatabase;
class ItemDetailView;
class QLabel;
class QToolButton;

class InventoryWidget final : public QWidget
{
    Q_OBJECT
public:
    static constexpr int SlotsPerPage = 12;
    static constexpr int PageCount = 5;

    InventoryWidget(ItemDatabase &db, QWidget *parent);
    QStringList ids() const;
    int indexOf(const QString &id) const;
    bool contains(const QString &id) const { return indexOf(id) >= 0; }
    int count() const { return int(m_items.size()); }
    int index() const { return m_selection < 0 ? -1 : itemIndexForSlot(m_selection); }
    int page() const { return m_page; }
    QString selectedId() const;
    void select(int index);
    void cycle(int delta);
    void restore(const QStringList &ids, int selected);
    void addItem(const QString &id);
    bool removeItem(const QString &id);
    ItemViewContext &context() { return m_context; }
    ItemDetailView *detail() const { return m_detail; }
    bool prepareDetail();
    void clearDetail();
    void combineItem(const QString &otherId);

signals:
    void selectionChanged();
    void contentsChanged(bool gameplay);
    void itemGranted(const QString &id);
    void inspectRequested();
    void closeDetailRequested();
    void noticeRequested(const QString &text);

private:
    struct InventorySlot {
        QString id;
        QString name;
        QImage icon;
    };
    InventorySlot slotFor(const QString &id) const;
    void setSelection(int localIndex);
    void setPage(int page);
    void selectPage(int page);
    ItemDatabase &m_db;
    ItemViewContext m_context;
    ItemDetailView *m_detail;
    QString m_activeId;
    static constexpr int SlotCount = SlotsPerPage;
    static constexpr int Columns = 2;

    QToolButton *m_slots[SlotCount] = {};
    QLabel *m_itemName = nullptr;
    QLabel *m_pageTabs[PageCount] = {};
    QList<InventorySlot> m_items;
    int m_page = 0;
    int m_selection = -1;
    QPoint m_dragStartPos;
    int m_dragSlot = -1;
    QElapsedTimer m_lastTap;

    bool eventFilter(QObject *watched, QEvent *event) override;
    int itemIndexForSlot(int slot) const { return m_page * SlotCount + slot; }
    void refreshPage();
    void refreshSlot(int slot);
    void refreshSelectionStyle();
    void refreshSelectionName();
};
