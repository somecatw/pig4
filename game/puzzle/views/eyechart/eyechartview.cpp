#include "eyechartview.h"

#include "itemicons.h"
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
// 元件 1233 的缺口在正上方，控制点使用 Flash 的 twip 坐标。
void ring(QPainter &p, QPointF center, qreal scale, int hour, QColor ink)
{
    p.save();
    p.translate(center);
    p.rotate(hour * 30);
    p.scale(scale / 20, scale / 20);
    QPainterPath path({147, -386});
    path.quadTo(222, -357, 282, -297);
    path.quadTo(374, -205, 394, -85);
    path.lineTo(400, -13);
    path.lineTo(394, 59);
    path.quadTo(374, 179, 282, 269);
    path.quadTo(211, 342, 119, 371);
    path.lineTo(95, 378);
    path.lineTo(6, 387);
    path.lineTo(0, 387);
    path.lineTo(-81, 380);
    path.quadTo(-125, 372, -164, 354);
    path.quadTo(-228, 325, -284, 269);
    path.quadTo(-400, 153, -400, -13);
    path.quadTo(-400, -179, -284, -297);
    path.quadTo(-228, -351, -164, -379);
    path.lineTo(-147, -386);
    p.strokePath(path, QPen(ink, 120, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.restore();
}

const QRectF confirm(76, 26.4, 150, 150);
QRectF digitBox(int i) { return {37.35 + 60.67 * i, 202.05, 42, 66}; }

void recess(QPainter &p, QRectF r)
{
    p.fillRect(r, Qt::black);
    p.setPen(QPen(Qt::black, 2));
    p.drawPolyline(QPolygonF{r.bottomLeft(), r.topLeft(), r.topRight()});
    p.setPen(QPen(QColor(153, 153, 153), 2));
    p.drawPolyline(QPolygonF{r.topRight(), r.bottomRight(), r.bottomLeft()});
}
}

QImage EyeChartArt::chart(const Directions &hours)
{
    // 元件 1234，头三行是固定示例，下四行的 c0..c15 才参与编码。
    QImage image(320, 700, QImage::Format_RGB32);
    // 元件 1237 第六帧对整张表乘 0.5，固定环为品红，密码环为红色。
    image.fill(QColor(128, 128, 128));
    const QColor example(128, 0, 128);
    const QColor code(128, 0, 0);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    ring(p, {77.6, 38.4}, 1.292, 3, example);
    ring(p, {46.85, 96.5}, .896, 0, example);
    ring(p, {111, 96.5}, .896, 6, example);
    ring(p, {30, 148.9}, .759, 3, example);
    ring(p, {77.85, 148.9}, .759, 9, example);
    ring(p, {125.7, 148.9}, .759, 3, example);
    constexpr qreal x[] = {25.3, 61.5, 97.7, 134};
    for (int i = 0; i < int(hours.size()); ++i)
        ring(p, {x[i % 4], 195.45 + 40.9 * (i / 4)}, .632, hours[i], code);
    return image;
}

QImage EyeChartArt::panel(const QString &digits, bool solved)
{
    // 元件 1668，木纹 945，确认环从红色朝上切到绿色朝下。
    static const QImage wood = ItemIcons::imageIcon("eyechart_wood.png");
    QImage image(450, 450, QImage::Format_RGB32);
    image.fill(QColor(165, 91, 47));
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.scale(1.5, 1.5);
    p.drawImage(QRect(0, 0, 300, 300), wood);
    recess(p, confirm);
    recess(p, {20.9, 200.5, 258, 73.6});
    ring(p, {149.05, 99.6}, 2, solved ? 6 : 0, solved ? Qt::green : Qt::red);
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(57);
    p.setFont(font);
    p.setPen(QColor(255, 102, 0));
    for (int i = 0; i < 4; ++i)
        p.drawText(digitBox(i), Qt::AlignCenter, digits.mid(i, 1));
    return image;
}

EyeChartView::EyeChartView(QWidget *parent) : PuzzleView(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(5);
    layout->addStretch();
    m_picture = new QLabel(this);
    m_picture->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_picture->setFixedSize(450, 450);
    layout->addWidget(m_picture, 0, Qt::AlignCenter);
    m_message = new QLabel(this);
    m_message->setStyleSheet("color: #f3e6cc; background: rgba(0,0,0,170); padding: 4px 10px;");
    layout->addWidget(m_message, 0, Qt::AlignCenter);
    auto *close = new QToolButton(this);
    close->setText(QStringLiteral("×"));
    close->setFocusPolicy(Qt::NoFocus);
    close->setStyleSheet("QToolButton { color: white; background: transparent; font-size: 25px; }"
                          "QToolButton:hover { color: #ffd15c; }");
    connect(close, &QToolButton::clicked, this, &OverlayContent::closeRequested);
    layout->addWidget(close, 0, Qt::AlignCenter);
    layout->addStretch();
}

QWidget *EyeChartView::appearanceWidget() const { return m_picture; }

void EyeChartView::showPanel(const QString &digits, bool solved, const QString &message)
{
    m_editable = !solved;
    m_picture->setPixmap(QPixmap::fromImage(EyeChartArt::panel(digits, solved)));
    m_message->setText(message.isEmpty()
        ? QStringLiteral("点击数字或按 1–4 调整，点击红圈或按回车确认") : message);
    syncAppearance();
}

void EyeChartView::activateKey(int key)
{
    if (m_editable && key >= 1 && key <= 4)
        emit viewEvent({"increment", {{"index", key - 1}}});
}

bool EyeChartView::handleContentKey(QKeyEvent *event)
{
    if (m_editable && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        emit viewEvent({"submit", {}});
        return true;
    }
    return PuzzleView::handleContentKey(event);
}

void EyeChartView::mousePressEvent(QMouseEvent *event)
{
    if (m_editable && event->button() == Qt::LeftButton) {
        const QPointF pos = m_picture->mapFrom(this, event->position()) / 1.5;
        for (int i = 0; i < 4; ++i) {
            if (digitBox(i).contains(pos)) {
                activateKey(i + 1);
                return;
            }
        }
        if (confirm.contains(pos)) {
            emit viewEvent({"submit", {}});
            return;
        }
    }
    PuzzleView::mousePressEvent(event);
}
