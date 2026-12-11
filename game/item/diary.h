#ifndef DIARY_H
#define DIARY_H

#include <QImage>
#include <QTimer>
#include <QTransform>

#include "item.h"
#include "itemui.h"

class QTextDocument;

// 日记本：点封面翻开，双页阅读；点右页右下角往后翻、点左页左上角往前翻。
// 读到原版的两个里程碑跨页时通过事件总线发 diary.page.2 / diary.page.10，
// 隐藏道具等系统可以订阅。
class DiaryItem : public Item
{
public:
    DiaryItem(QString id, QString name, QString description, QImage icon,
              QStringList pages);
    ItemViewContent *createView(ItemViewContext &context,
                                QWidget *parent) override;
    const QStringList &pages() const { return m_pages; }

private:
    QStringList m_pages;
};

class DiaryItemContent : public ItemViewContent
{
public:
    DiaryItemContent(const QStringList &pages, ItemViewContext *context,
                     QWidget *parent = nullptr);

    void setItemView(Item *item) override;
    QString caption() const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *evt) override;
    void mousePressEvent(QMouseEvent *evt) override;

private:
    enum class Phase { Closed, Opening, Spread, Flipping };

    // 604x614 的设计画布按可用区域等比缩放；点击坐标用逆变换回到画布。
    QTransform contentTransform() const;
    void ensureImages();
    void tick();
    void startFlip(bool forward);
    void finishFlip();
    void closeBook();
    void updateTexts(const QString &left, const QString &right);
    void paintPageText(QPainter &painter) const;
    void publishPageEvent() const;

    Phase m_phase = Phase::Closed;
    int m_spread = 0;        // pages 下标（偶数），0 = 第一个跨页
    int m_pendingSpread = 0;
    int m_frame = 0;         // 翻页帧 0..6
    int m_tick = 0;
    bool m_forward = true;

    QStringList m_pages;
    ItemViewContext *m_ctx = nullptr;
    QImage m_cover;
    QImage m_openMid;
    QImage m_open;
    QImage m_pageFrames[7];

    QTimer m_anim;
    QTextDocument *m_leftDoc = nullptr;
    QTextDocument *m_rightDoc = nullptr;
};

#endif // DIARY_H
