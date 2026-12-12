#include "doudizhuview.h"
#include "doudizhuart.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>
#include <functional>

namespace {

void drawModeButton(QPainter &painter, const QRect &rect, const QString &text,
                    bool current)
{
    painter.setPen(QPen(QColor(245, 245, 245), 3));
    painter.setBrush(QColor(8, 10, 8, 235));
    painter.drawRect(rect);
    QFont font = painter.font();
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(28);
    painter.setFont(font);
    painter.setPen(current ? QColor(80, 230, 80) : QColor(240, 240, 240));
    painter.drawText(rect, Qt::AlignCenter, text);
}

} // namespace

class DoudizhuCanvas : public QWidget
{
public:
    explicit DoudizhuCanvas(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(Doudizhu::CanvasWidth, Doudizhu::CanvasHeight);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        for (int i = 0; i < Doudizhu::PlayerCardCount; ++i)
            m_state.playerAlive[i] = true;
        for (int i = 0; i < Doudizhu::ComputerCardCount; ++i)
            m_state.computerAlive[i] = true;
    }

    std::function<void(const QVariantList &)> playRequested;
    std::function<void()> passRequested;
    std::function<void(bool)> difficultyChosen;

    void setState(const Doudizhu::Snapshot &state)
    {
        m_state = state;
        m_selection.clear();
        m_difficultyOpen = false;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), Doudizhu::tableImage(m_state, m_selection));
        if (m_difficultyOpen) {
            painter.fillRect(rect(), QColor(0, 0, 0, 150));
            drawModeButton(painter, Doudizhu::difficultyEasyRect(),
                           QStringLiteral("简单模式"), !m_state.hard);
            drawModeButton(painter, Doudizhu::difficultyHardRect(),
                           QStringLiteral("困难模式"), m_state.hard);
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        const QPointF pos = event->position();

        if (m_difficultyOpen) {
            if (Doudizhu::difficultyEasyRect().contains(pos.toPoint()))
                chooseDifficulty(false);
            else if (Doudizhu::difficultyHardRect().contains(pos.toPoint()))
                chooseDifficulty(true);
            return;
        }

        if (m_state.result != 0)
            return;

        if (Doudizhu::gearRect().contains(pos.toPoint())) {
            if (m_state.gearUnlocked && handFull()) {
                m_difficultyOpen = true;
                update();
            }
            return;
        }

        if (Doudizhu::playButtonRect().contains(pos.toPoint())
            && Doudizhu::selectionBeats(m_state, m_selection)) {
            QVariantList indices;
            for (int index : m_selection)
                indices.append(index);
            if (playRequested)
                playRequested(indices);
            return;
        }

        if (Doudizhu::passButtonRect().contains(pos.toPoint()) && m_state.responding) {
            if (passRequested)
                passRequested();
            return;
        }

        for (int i = Doudizhu::PlayerCardCount - 1; i >= 0; --i) {
            if (!m_state.playerAlive[i])
                continue;
            const QPoint cardPos = Doudizhu::playerCardPos(i, m_selection.contains(i));
            const QRect cardRect(cardPos, QSize(86, 120));
            if (!cardRect.contains(pos.toPoint()))
                continue;
            toggleSelection(i);
            return;
        }
    }

private:
    bool handFull() const
    {
        for (int i = 0; i < Doudizhu::PlayerCardCount; ++i) {
            if (!m_state.playerAlive[i])
                return false;
        }
        return true;
    }

    void chooseDifficulty(bool hard)
    {
        m_difficultyOpen = false;
        update();
        if (difficultyChosen)
            difficultyChosen(hard);
    }

    void toggleSelection(int index)
    {
        if (m_selection.contains(index)) {
            m_selection.removeAll(index);
        } else if (m_selection.size() >= 2) {
            m_selection = {index};
        } else if (m_selection.isEmpty()
                   || Doudizhu::playerRank(m_selection.first())
                          == Doudizhu::playerRank(index)) {
            m_selection.append(index);
        } else {
            m_selection = {index};
        }
        update();
    }

    Doudizhu::Snapshot m_state;
    QVector<int> m_selection;
    bool m_difficultyOpen = false;
};

DoudizhuView::DoudizhuView(QWidget *parent)
    : PuzzleView(parent)
{
    setObjectName("doudizhuView");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addStretch(1);

    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->addStretch(1);
    m_canvas = new DoudizhuCanvas(this);
    m_canvas->playRequested = [this](const QVariantList &indices) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(DoudizhuViewEvents::Play),
            {{QString::fromLatin1(DoudizhuViewEvents::Indices), indices}}
        });
    };
    m_canvas->passRequested = [this] {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(DoudizhuViewEvents::Pass), {}});
    };
    m_canvas->difficultyChosen = [this](bool hard) {
        emit viewEvent(PuzzleViewEvent{
            QString::fromLatin1(DoudizhuViewEvents::Difficulty),
            {{QString::fromLatin1(DoudizhuViewEvents::Hard), hard}}
        });
    };
    row->addWidget(m_canvas, 0, Qt::AlignCenter);
    row->addStretch(1);
    root->addLayout(row);
    root->addStretch(1);
}

QWidget *DoudizhuView::appearanceWidget() const
{
    return m_canvas;
}

void DoudizhuView::applyEvent(const PuzzleViewEvent &event)
{
    if (event.type != QLatin1String(DoudizhuViewEvents::State)) {
        PuzzleView::applyEvent(event);
        return;
    }

    Doudizhu::Snapshot state;
    const int playerMask = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::PlayerAlive), 0).toInt();
    const int computerMask = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::ComputerAlive), 0).toInt();
    for (int i = 0; i < Doudizhu::PlayerCardCount; ++i)
        state.playerAlive[i] = (playerMask & (1 << i)) != 0;
    for (int i = 0; i < Doudizhu::ComputerCardCount; ++i)
        state.computerAlive[i] = (computerMask & (1 << i)) != 0;

    state.hasLastPlay = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::HasLastPlay)).toBool();
    state.lastPlayByPlayer = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::LastPlayByPlayer)).toBool();
    state.lastPlayCount = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::LastPlayCount)).toInt();
    state.lastPlayIndices[0] = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::LastPlay0), -1).toInt();
    state.lastPlayIndices[1] = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::LastPlay1), -1).toInt();
    state.responding = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::Responding)).toBool();
    state.activeSize = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::ActiveSize)).toInt();
    state.activeRank = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::ActiveRank)).toInt();
    state.aiPassed = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::AiPassed)).toBool();
    state.gearUnlocked = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::GearUnlocked)).toBool();
    state.hard = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::Hard), true).toBool();
    state.result = event.payload.value(
        QString::fromLatin1(DoudizhuViewEvents::Result)).toInt();

    if (m_canvas != nullptr)
        m_canvas->setState(state);
}
