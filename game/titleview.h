#ifndef TITLEVIEW_H
#define TITLEVIEW_H

#include <QPixmap>
#include <QString>
#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;

// 主页面（标题界面）：铺满整个游戏画面容器。
// 背景为 assets/cg/主界面.jpg，中间为 assets/cg/logo.png，
// 下方横排：新的游戏 / 读取进度 / 成就一览 / 后日谈。
class TitleView : public QWidget
{
    Q_OBJECT
public:
    using RoomNameResolver = std::function<QString(const QString &roomId)>;

    explicit TitleView(const QString &cgDirectory,
                       RoomNameResolver roomNameResolver,
                       QWidget *parent = nullptr);

signals:
    void newGameRequested();
    void loadSlotRequested(const QString &path);

protected:
    void paintEvent(QPaintEvent *evt) override;
    void showEvent(QShowEvent *evt) override;
    void hideEvent(QHideEvent *evt) override;

private:
    void openLoadDialog();
    void closeLoadDialog();
    QString formatSlotLabel(const QString &title, const QString &path,
                            bool *existsOut = nullptr) const;

    QPixmap m_background;
    QPixmap m_logo;
    RoomNameResolver m_roomNameResolver;
    QLabel *m_noticeLabel = nullptr;
    QWidget *m_loadPopup = nullptr;
    QTimer *m_spinTimer = nullptr;
    qreal m_spinAngle = 45.0;
};

#endif // TITLEVIEW_H
