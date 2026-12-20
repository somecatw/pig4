#include "studyview.h"

#include "itemdrag.h"
#include "studyart.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

class StudyPanel : public ItemDropZone
{
public:
    explicit StudyPanel(QWidget *parent = nullptr)
        : ItemDropZone(parent)
        , slots4(StudyArt::SlotCount)
        , digits(StudyArt::DigitCount, 0)
    {
        setFixedSize(StudyArt::PanelSize, StudyArt::PanelSize);
    }

    QStringList slots4;
    QVector<int> digits;
    bool confirmPressed = false;
    QImage image;

    void setState(const QStringList &newSlots, const QVector<int> &newDigits)
    {
        slots4 = newSlots;
        digits = newDigits;
        rebuildImage();
    }

    void setConfirmPressed(bool pressed)
    {
        if (confirmPressed == pressed)
            return;
        confirmPressed = pressed;
        rebuildImage();
    }

protected:
    void paintEvent(QPaintEvent *evt) override
    {
        QPainter painter(this);
        if (!image.isNull())
            painter.drawImage(rect(), image);
        painter.end();
        ItemDropZone::paintEvent(evt);
    }

private:
    void rebuildImage()
    {
        image = StudyArt::panelImage(slots4, digits, confirmPressed);
        update();
    }
};

namespace
{
int hitSlot(const QPoint &pos)
{
    for (int i = 0; i < StudyArt::SlotCount; ++i) {
        if (StudyArt::slotPath(i).contains(pos))
            return i;
    }
    return -1;
}
} // namespace

StudyPuzzleView::StudyPuzzleView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName(QStringLiteral("studyView"));
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(QStringLiteral(
        "QLabel#studyFeedback {"
        "  color: #f0d0cc;"
        "  font-size: 13px;"
        "  background: transparent;"
        "}"
        "QToolButton#studyClose {"
        "  background: transparent;"
        "  border: none;"
        "  color: #f0ece8;"
        "  font-size: 26px;"
        "}"
        "QToolButton#studyClose:hover { color: #ffd15c; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *panelRow = new QHBoxLayout();
    panelRow->setContentsMargins(0, 0, 0, 0);
    panelRow->addStretch(1);

    m_panel = new StudyPanel(this);
    m_panel->setAcceptedIds({
        QStringLiteral("shard_orange"),
        QStringLiteral("shard_blue"),
        QStringLiteral("shard_pink"),
        QStringLiteral("shard_cyan"),
    });
    m_panel->setHitTest([](const QPoint &pos) {
        return hitSlot(pos) >= 0;
    });

    m_confirmTimer = new QTimer(this);
    m_confirmTimer->setSingleShot(true);
    connect(m_confirmTimer, &QTimer::timeout, this, [this] {
        m_panel->setConfirmPressed(false);
    });

    connect(m_panel, &ItemDropZone::itemDroppedAt, this,
            [this](const QString &id, const QPoint &pos) {
        const int slot = hitSlot(pos);
        if (slot < 0)
            return;
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(StudyViewEvents::Place),
            {{QString::fromLatin1(StudyViewEvents::Slot), slot},
             {QString::fromLatin1(StudyViewEvents::ItemId), id}}
        });
    });

    connect(m_panel, &ItemDropZone::dropMissed, this, [this](const QString &) {
        setFeedback(QStringLiteral("要放到上方的正方形凹槽里。"));
    });

    connect(m_panel, &ItemDropZone::clickedAt, this, [this](const QPoint &pos) {
        const int slot = hitSlot(pos);
        if (slot >= 0) {
            if (slot < m_panel->slots4.size() && !m_panel->slots4.at(slot).isEmpty()) {
                emit viewEvent(PuzzleViewEvent{
                    QString::fromLatin1(StudyViewEvents::Take),
                    {{QString::fromLatin1(StudyViewEvents::Slot), slot}}
                });
            } else if (!m_solved) {
                setFeedback(QStringLiteral("把四块彩色碎片拖进上方的三角槽里。"));
            }
            return;
        }

        for (int i = 0; i < StudyArt::DigitCount; ++i) {
            if (StudyArt::digitRect(i).contains(pos)) {
                emit viewEvent(PuzzleViewEvent{
                    QString::fromLatin1(StudyViewEvents::Increment),
                    {{QString::fromLatin1(StudyViewEvents::Index), i}}
                });
                return;
            }
        }

        if (StudyArt::confirmButtonRect().contains(pos)) {
            m_panel->setConfirmPressed(true);
            m_confirmTimer->start(140);
            emit viewEvent(PuzzleViewEvent{
                QString::fromLatin1(StudyViewEvents::Submit), {}
            });
        }
    });

    panelRow->addWidget(m_panel, 0, Qt::AlignCenter);

    auto *closeBtn = new QToolButton(this);
    closeBtn->setObjectName(QStringLiteral("studyClose"));
    closeBtn->setText(QStringLiteral("×"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QToolButton::clicked, this, &PuzzleView::closeRequested);

    auto *closeCol = new QVBoxLayout();
    closeCol->setContentsMargins(10, 0, 0, 0);
    closeCol->addWidget(closeBtn, 0, Qt::AlignTop);
    closeCol->addStretch(1);
    panelRow->addLayout(closeCol);
    panelRow->addStretch(1);
    root->addLayout(panelRow);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName(QStringLiteral("studyFeedback"));
    m_feedback->setAlignment(Qt::AlignCenter);
    m_feedback->setFixedHeight(26);
    root->addWidget(m_feedback);
    root->addStretch(1);

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, m_feedback, &QLabel::clear);
}

QWidget *StudyPuzzleView::appearanceWidget() const
{
    return m_panel;
}

void StudyPuzzleView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type == QLatin1String(StudyViewEvents::SetState)) {
        QStringList slots4 = event.payload.value(
            QString::fromLatin1(StudyViewEvents::Slots)).toStringList();
        while (slots4.size() < StudyArt::SlotCount)
            slots4.append(QString());

        QVector<int> digits(StudyArt::DigitCount, 0);
        const QVariantList raw = event.payload.value(
            QString::fromLatin1(StudyViewEvents::Digits)).toList();
        for (int i = 0; i < qMin(raw.size(), StudyArt::DigitCount); ++i)
            digits[i] = raw.at(i).toInt();

        m_solved = event.payload.value(QString::fromLatin1(StudyViewEvents::Solved)).toBool();
        m_panel->setAcceptDrops(!m_solved);
        m_panel->setState(slots4, digits);
        emit appearanceChanged(m_panel->image);
        return;
    }

    if (event.type == QLatin1String(StudyViewEvents::Feedback)) {
        const QString text = event.payload.value(
            QString::fromLatin1(StudyViewEvents::Text)).toString();
        const int durationMs = event.payload.value(
            QString::fromLatin1(StudyViewEvents::DurationMs), 1200).toInt();
        setFeedback(text, durationMs);
    }
}

void StudyPuzzleView::keyPressEvent(QKeyEvent *evt)
{
    if (evt->key() == Qt::Key_Escape) {
        emit closeRequested();
        evt->accept();
        return;
    }
    PuzzleView::keyPressEvent(evt);
}

void StudyPuzzleView::setFeedback(const QString &text, int durationMs)
{
    m_feedback->setText(text);
    m_feedbackTimer->start(qMax(300, durationMs));
}
