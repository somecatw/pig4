#ifndef CASTVIEW_H
#define CASTVIEW_H

#include <QPixmap>
#include <QString>
#include <QTextDocument>
#include <QWidget>

class QPushButton;
class QTimer;

// 结局 Cast（演职员表）界面：纯黑底，左侧为旋转底衬 + Logo，
// 左下角为 Skip 按钮，右侧自下而上缓慢滚动 assets/story/cast.txt 中的内容。
class CastView : public QWidget
{
    Q_OBJECT
public:
    explicit CastView(const QString &cgDirectory,
                      const QString &castFilePath,
                      QWidget *parent = nullptr);

    void start();
    void stop();

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent *evt) override;
    void resizeEvent(QResizeEvent *evt) override;
    void keyPressEvent(QKeyEvent *evt) override;

private:
    void reloadCastText();

    QString m_castFilePath;
    QPixmap m_logo;
    QTextDocument m_credits;
    QPushButton *m_skipButton = nullptr;
    QTimer *m_timer = nullptr;
    qreal m_spinAngle = 25.0;
    qreal m_scrollY = 0.0;
};

#endif // CASTVIEW_H
