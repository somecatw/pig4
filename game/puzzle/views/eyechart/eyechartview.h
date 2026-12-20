#pragma once

#include "puzzleui.h"
#include <array>

class QLabel;

namespace EyeChartArt {
using Directions = std::array<int, 16>; // 以十二点为 0，顺时针每格 30°
QImage chart(const Directions &hours);
QImage panel(const QString &digits, bool solved);
}

class EyeChartView final : public PuzzleView
{
public:
    explicit EyeChartView(QWidget *parent);
    QWidget *appearanceWidget() const override;
    void showPanel(const QString &digits, bool solved, const QString &message = {});
    void activateKey(int key) override;
    bool handleContentKey(QKeyEvent *event) override;

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    QLabel *m_picture;
    QLabel *m_message;
    bool m_editable = false;
};
