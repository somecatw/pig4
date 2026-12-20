#ifndef TITLEVIEW_H
#define TITLEVIEW_H

#include <QPixmap>
#include <QString>
#include <QWidget>

class QLabel;
class QKeyEvent;
class QResizeEvent;
class QTimer;
class SaveTimelineView;
class EndingView;

// 主页面（标题界面）：铺满整个游戏画面容器。
// 背景为 assets/cg/主界面.jpg，中间为 assets/cg/logo.png，
// 下方横排：新的游戏 / 读取进度 / 成就一览 / 后日谈 / 关于改编。
class TitleView : public QWidget
{
    Q_OBJECT
public:
    explicit TitleView(const QString &cgDirectory, QWidget *parent = nullptr);

    void showNotice(const QString &text, int durationMs = 2600);
    void openEndings(const QString &selected = {});

signals:
    void newGameRequested();
    void timelineLoadRequested(const QString &slotId, int nodeId);
    // 标题页时间线里删掉节点/槽位后发出（媒体池回收用）。
    void timelineStorageChanged();

protected:
    void paintEvent(QPaintEvent *evt) override;
    void keyPressEvent(QKeyEvent *evt) override;
    void resizeEvent(QResizeEvent *evt) override;
    void showEvent(QShowEvent *evt) override;
    void hideEvent(QHideEvent *evt) override;

private:
    void openTimeline();
    void closeTimeline();
    void closeEndings();
    void openAbout();
    void closeAbout();

    QString m_cgDirectory;
    QWidget *m_about = nullptr;
    EndingView *m_endings = nullptr;
    QPixmap m_background;
    QPixmap m_logo;
    QLabel *m_noticeLabel = nullptr;
    QTimer *m_noticeTimer = nullptr;
    QTimer *m_spinTimer = nullptr;
    SaveTimelineView *m_timeline = nullptr;
    qreal m_spinAngle = 45.0;
};

#endif // TITLEVIEW_H
