#ifndef ITEM_H
#define ITEM_H

#include <QImage>
#include <QList>
#include <QString>

#include <functional>

class DynamicCodeRegistry;
class ItemViewContent;
class QWidget;
class WorldState;

// 组合配方：和 with 组合（两边都消耗）得到 result。
struct ItemCombine
{
    QString with;
    QString result;
    QString notice;
};

// 道具视图访问外部世界的唯一通道：背包、事件总线、提示。
// 视图/道具不直接引用 MainWindow，也拿不到具体道具实现。
struct ItemViewContext
{
    const DynamicCodeRegistry *dynamicCodes = nullptr;
    std::function<QString()> selectedItemId;
    std::function<bool(const QString &id)> hasItem;
    std::function<QString(const QString &id)> itemName;
    std::function<void(const QString &id)> consumeItem;
    std::function<void(const QString &id)> grantItem;
    std::function<void(const QString &text, int durationMs)> showNotice;
    std::function<void(const QString &event)> publishEvent;
    // 道具自身状态变化（例如宝箱图标）后刷新侧栏。
    std::function<void()> inventoryChanged;
    // 道具用掉自己之后关闭查看界面。
    std::function<void()> closeView;
};

// 准星没有交互目标时使用。提示只取决于道具，动作完成时才检查房间和线索。
struct ItemRoomAction
{
    QString prompt;
    QString progress;
    int durationMs = 0;
    std::function<void(const QString &, const WorldState &, const ItemViewContext &)> finish;
};

// 道具对象：id 是游戏里唯一的交换凭证；名称/图标/说明由道具自己持有。
// 大多数道具直接用 startup 生成的图标；自带程序的道具覆写 createView()。
class Item
{
public:
    Item(QString id, QString name, QString description, QImage icon);
    virtual ~Item() = default;

    const QString &id() const { return m_id; }
    const QString &name() const { return m_name; }
    QString description() const { return m_descriptionProvider ? m_descriptionProvider() : m_description; }
    void setDescriptionProvider(std::function<QString()> provider) { m_descriptionProvider = std::move(provider); }
    virtual QImage icon() const { return m_icon; }
    virtual ItemRoomAction roomAction() const { return {}; }

    const QList<ItemCombine> &combines() const { return m_combines; }
    void setCombines(const QList<ItemCombine> &combines) { m_combines = combines; }

    // 返回空表示用通用的“放大图标 + 说明”视图。
    virtual ItemViewContent *createView(ItemViewContext &context, QWidget *parent);
    // 同一个道具的视图只创建一次。
    ItemViewContent *view(ItemViewContext &context, QWidget *parent);

protected:
    QString m_id;
    QString m_name;
    QString m_description;
    std::function<QString()> m_descriptionProvider;
    QImage m_icon;
    QList<ItemCombine> m_combines;
    ItemViewContent *m_view = nullptr;
};

#endif // ITEM_H
