#ifndef ALBUMVIEW_H
#define ALBUMVIEW_H

#include <QList>
#include <QString>

#include "mediapool.h"
#include "overlayui.h"

class QFrame;
class QGridLayout;
class QLabel;
class QPushButton;
class QWidget;

// 相册：居中的固定面板，2×3 缩略图，不标元信息。
// 点缩略图在面板内放大查看；右上角 × 立即删除。
class AlbumView : public OverlayContent
{
    Q_OBJECT
public:
    explicit AlbumView(QList<PhotoEntry> *photos, QWidget *parent = nullptr);

    bool blocksSidebar() const override { return true; }
    int backdropOpacity() const override { return 150; }

signals:
    // 条目已经删除；媒体文件是否需要回收由 MainWindow 判断。
    void photoRemoved(const QString &mediaName);

protected:
    bool handleContentKey(QKeyEvent *evt) override;

public:
    // 供调试/外部入口打开某张照片的大图。
    void showBig(int index);

private:
    void rebuildPage();
    void updatePager();
    void closeBig();
    void removeAt(int index);
    QWidget *createTile(int index);
    int pageCount() const;

    QList<PhotoEntry> *m_photos = nullptr;
    QFrame *m_card = nullptr;
    QWidget *m_stackArea = nullptr;
    QGridLayout *m_grid = nullptr;
    QWidget *m_gridHost = nullptr;
    QWidget *m_footer = nullptr;
    QLabel *m_count = nullptr;
    QLabel *m_pageLabel = nullptr;
    QLabel *m_emptyHint = nullptr;
    QPushButton *m_prev = nullptr;
    QPushButton *m_next = nullptr;
    QWidget *m_bigView = nullptr;
    int m_page = 0;
};

#endif // ALBUMVIEW_H
