#pragma once

#include "endings.h"

#include <QPixmap>
#include <QWidget>

class QPushButton;

// 标题页的成就一览，使用原作 750 × 450 的逻辑坐标。
class EndingView final : public QWidget
{
    Q_OBJECT
public:
    EndingView(const QString &cgDirectory, const QString &selected, QWidget *parent);

signals:
    void backRequested();
    void loadRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    struct Tile {
        EndingDefinition ending;
        EndingResult result;
        QPixmap icon;
        QPushButton *button;
        QRectF rect;
    };

    QTransform toScreen() const;
    QPixmap m_background;
    QList<Tile> m_tiles;
    QPushButton *m_load;
    QPushButton *m_back;
    int m_selected = -1;
    int m_total = 0;
    int m_percent = 0;
};
