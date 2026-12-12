#include "puzzleui.h"

#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>

PuzzleView::PuzzleView(QWidget *parent)
    : OverlayContent(parent)
{
}

bool PuzzleView::handleContentKey(QKeyEvent *evt)
{
    if (evt->key() >= Qt::Key_0 && evt->key() <= Qt::Key_9) {
        activateKey(evt->key() - Qt::Key_0);
        return true;
    }
    return OverlayContent::handleContentKey(evt);
}

void PuzzleView::mousePressEvent(QMouseEvent *evt)
{
    if (evt->button() == Qt::LeftButton) {
        QWidget *picture = appearanceWidget();
        if (picture != nullptr && picture != this) {
            const QRect pictureRect(picture->mapTo(this, QPoint(0, 0)),
                                    picture->size());
            if (!pictureRect.contains(evt->position().toPoint())) {
                emit closeRequested();
                evt->accept();
                return;
            }
        }
    }
    QWidget::mousePressEvent(evt);
}

QWidget *PuzzleView::appearanceWidget() const
{
    return const_cast<PuzzleView *>(this);
}

QImage PuzzleView::renderAppearance() const
{
    QWidget *widget = appearanceWidget();
    if (widget == nullptr || widget->size().isEmpty())
        return {};

    if (widget->layout() != nullptr)
        widget->layout()->activate();

    QImage image(widget->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    // 不要 DrawWindowBackground：电梯面板画布本身是透明的，默认 render()
    // 会把 palette 的 window 底色（白色）也画进去，同步到 3D 后变成白底。
    widget->render(&painter, QPoint(), QRegion(), QWidget::DrawChildren);
    return image;
}

void PuzzleView::syncAppearance()
{
    emit appearanceChanged(renderAppearance());
}
