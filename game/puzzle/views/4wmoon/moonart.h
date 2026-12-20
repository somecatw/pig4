#ifndef MOONART_H
#define MOONART_H

#include <QImage>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;

// 四楼西走廊的月形凹槽机关。场景里是三块叠起来的板：
//   盖板（夜空 + 月形凹槽）→ 六位数字板 → 暗格（五位密码、5 号钥匙、电池）。
// 放入月亮积木后盖板整块下滑露出数字板；六位密码正确后数字板再下滑，
// 露出后面的暗格。2D 操作界面和 3D sprite 共用同一张图。
namespace MoonArt
{
inline constexpr int CanvasWidth = 606;
inline constexpr int CanvasHeight = 414;
inline constexpr int DigitCount = 6;
inline constexpr int Code5Count = 5;

// 数字板分两次滑开，每次露出一层暗格。
inline constexpr qreal BoardSlideDistance = 168.0;
inline constexpr qreal CoverSlideDistance = 398.0;
inline constexpr int SlideDurationMs = 420;

struct State
{
    bool moonInserted = false;
    bool solved = false;
    bool keyTaken = false;
    bool secondOpen = false;
    bool batteryTaken = false;
    qreal boardTarget() const { return secondOpen ? 2.0 : solved ? 1.0 : 0.0; }
    QVector<int> digits{0, 0, 0, 0, 0, 0};
    // 暗格里展示的五位密码（原版是控制室电脑的密码）。
    QString code5;
    // 盖板 0→1，数字板 0→1→2。
    qreal coverSlide = 0.0;
    qreal boardSlide = 0.0;
    int hoverDigit = -1;
    bool hoverKey = false;
    bool hoverBattery = false;
};

// 木板边框内的可视区域。
QRectF innerRect();
// 盖板滑开后露出的暗格。
QRectF nicheRect();
// 盖板上的月形凹槽；凹槽里画的是月亮积木本体的图标。
QRectF slotRect();
QRectF slotHitRect();
// 第 index 个数字格在数字板上的位置（已经算进 boardSlide）。
QRectF digitRect(int index, qreal boardSlide = 0.0);
// 暗格里的 5 号钥匙。
QRectF keyRect();
QRectF batteryRect();

void paint(QPainter &painter, const QRectF &canvas, const State &state);
QImage panelImage(const State &state);
QImage initialImage();
} // namespace MoonArt

#endif // MOONART_H
