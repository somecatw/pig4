#ifndef ITEMUI_H
#define ITEMUI_H

#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "overlayui.h"

class Item;
class ItemViewContext;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QKeyEvent;
class QLabel;
class QMimeData;
class QStackedLayout;

// 道具视图把图片按比例缩放到控件内，返回实际绘制区域。
QRectF itemImageDrawRect(const QImage &image, const QSize &widgetSize);

// 道具内容区：纯 icon 道具用通用图标视图，自带程序的道具返回自己的实现。
class ItemViewContent : public QWidget
{
    Q_OBJECT
public:
    explicit ItemViewContent(QWidget *parent = nullptr);
    ~ItemViewContent() override = default;

    // 每次打开/刷新时调用，让视图同步道具当前状态。
    virtual void setItemView(Item *item) = 0;
    // 为空时外壳用道具自带的说明文字。
    virtual QString caption() const { return {}; }

signals:
    void captionChanged(const QString &caption);
};

// 道具放大查看界面。R 打开；X/Esc/R 关闭。
// 组合仍通过把另一个道具拖到当前道具上完成。
class ItemDetailView : public OverlayContent
{
    Q_OBJECT
public:
    explicit ItemDetailView(QWidget *parent = nullptr);

    void setContext(ItemViewContext *context) { m_context = context; }
    void setItem(Item *item, const QStringList &combinableIds);
    void clearItem();
    ItemViewContent *content() const { return m_content; }

    // 拖放和无头测试共用；返回 true 表示触发了组合。
    bool handleItemDrop(const QString &otherId);

signals:
    void combineRequested(const QString &otherId);

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    int backdropOpacity() const override { return 175; }
    void dragEnterEvent(QDragEnterEvent *evt) override;
    void dragMoveEvent(QDragMoveEvent *evt) override;
    void dragLeaveEvent(QDragLeaveEvent *evt) override;
    void dropEvent(QDropEvent *evt) override;

private:
    Item *m_item = nullptr;
    ItemViewContext *m_context = nullptr;
    QSet<QString> m_combinableIds;
    bool m_dropHighlight = false;

    QWidget *m_contentHost = nullptr;
    QStackedLayout *m_contentLayout = nullptr;
    ItemViewContent *m_content = nullptr;
    ItemViewContent *m_defaultContent = nullptr;
    QLabel *m_caption = nullptr;

    void refresh();
    bool isCompatibleDrag(const QMimeData *mime) const;
    bool overImage(const QPoint &pos) const;
    void setDropHighlight(bool on);
};

#endif // ITEMUI_H
