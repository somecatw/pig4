#ifndef ITEMDB_H
#define ITEMDB_H

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class Item;

// id -> 道具对象的交换层。工厂只在 load() 时跑一次：解析 items.json、
// 画好所有图标、构造自带程序的道具。游戏逻辑只拿 id 来查。
class ItemDatabase
{
public:
    ItemDatabase() = default;
    ~ItemDatabase();
    ItemDatabase(const ItemDatabase &) = delete;
    ItemDatabase &operator=(const ItemDatabase &) = delete;

    bool load(const QString &itemsJsonPath, QString *errorMessage = nullptr);

    bool contains(const QString &id) const { return m_items.contains(id); }
    Item *item(const QString &id) const { return m_items.value(id, nullptr); }
    const QList<Item *> &items() const { return m_order; }
    QStringList ids() const;

private:
    QHash<QString, Item *> m_items;
    QList<Item *> m_order;
};

#endif // ITEMDB_H
