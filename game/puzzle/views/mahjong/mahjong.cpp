#include "mahjong.h"

#include "itemicons.h"
#include "puzzleui.h"
#include "worldstate.h"

#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
enum Stage { Locked, Unlocked, Released, Open };

// 元件 1104：前两位 20 固定，后六位按两位一组，各自循环。
constexpr int centers[] = {126, 157, 214, 245, 288, 318};

void drawDigit(QPainter &p, int x, int value, QColor color)
{
    constexpr int masks[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    const QLineF segments[] = {
        {-9,-17,9,-17}, {11,-15,11,-2}, {11,2,11,15}, {-9,17,9,17},
        {-11,2,-11,15}, {-11,-15,-11,-2}, {-9,0,9,0}
    };
    p.setPen(QPen(color, 3, Qt::SolidLine, Qt::FlatCap));
    for (int i = 0; i < 7; ++i) {
        if (masks[value] & (1 << i))
            p.drawLine(segments[i].translated(x, 192));
    }
}

QImage panel(const QString &digits, int stage)
{
    static const QImage tiles = ItemIcons::imageIcon(QStringLiteral("mahjong.jpg"));
    QImage image(700, stage == Open ? 670 : 478, QImage::Format_ARGB32);
    image.fill(Qt::black);
    QPainter p(&image);
    p.scale(2, 2);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.drawImage(QRect(0, 0, 350, 239), tiles);
    p.setPen(QPen(QColor(51, 51, 51), 4));
    p.drawRect(QRectF(2, 2, 346, 235));
    p.drawLine(19, 221, 336, 221);
    p.drawLine(336, 161, 336, 221);
    drawDigit(p, 41, 2, Qt::green);
    drawDigit(p, 69, 0, Qt::green);
    for (int i = 0; i < 6; ++i)
        drawDigit(p, centers[i], digits[i].digitValue(), Qt::magenta);
    if (stage == Open) {
        // 盖板上移 96，露出会议室放大镜线索。
        p.fillRect(QRect(78, 239, 200, 96), Qt::green);
        p.setPen(QPen(QColor(51, 51, 51), 5));
        p.drawEllipse(QPointF(171, 268), 41, 41);
        p.setPen(QPen(QColor(51, 51, 51), 10));
        p.drawLine(205, 302, 218, 315);
        QFont font;
        font.setPixelSize(26);
        p.setFont(font);
        p.drawText(QRect(130, 250, 82, 36), Qt::AlignCenter, QStringLiteral("6,1,3"));
    }
    return image;
}

class MahjongView final : public PuzzleView
{
public:
    explicit MahjongView(QWidget *parent) : PuzzleView(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addStretch();
        m_panel = new QLabel(this);
        m_panel->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(m_panel, 0, Qt::AlignCenter);
        m_message = new QLabel(this);
        m_message->setStyleSheet("color: #f3e6cc; background: rgba(0,0,0,165); padding: 4px 10px;");
        layout->addWidget(m_message, 0, Qt::AlignCenter);
        auto *close = new QToolButton(this);
        close->setText(QStringLiteral("▼"));
        close->setToolTip(QStringLiteral("关闭 (Esc)"));
        close->setFocusPolicy(Qt::NoFocus);
        close->setStyleSheet("QToolButton { color: white; background: transparent; font-size: 25px; }"
                             "QToolButton:hover { color: #ffd15c; }");
        connect(close, &QToolButton::clicked, this, &OverlayContent::closeRequested);
        layout->addWidget(close, 0, Qt::AlignCenter);
        layout->addStretch();
    }

    QWidget *appearanceWidget() const override { return m_panel; }

    void showState(const QString &digits, int stage, const QString &message)
    {
        m_stage = stage;
        const QImage image = panel(digits, stage);
        m_panel->setFixedSize(490, image.height() * 7 / 10);
        m_panel->setPixmap(QPixmap::fromImage(image.scaled(m_panel->size(), Qt::IgnoreAspectRatio,
                                                           Qt::SmoothTransformation)));
        m_message->setText(message.isEmpty() ? QStringLiteral("点击数字调整，或按 1–6") : message);
        syncAppearance();
    }

    void activateKey(int key) override
    {
        if (m_stage < Released && key >= 1 && key <= 6)
            emit viewEvent({"increment", {{"index", key - 1}}});
    }

    bool handleContentKey(QKeyEvent *event) override
    {
        if (m_stage == Released && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            emit viewEvent({"open", {}});
            return true;
        }
        return PuzzleView::handleContentKey(event);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        const QPointF pos = m_panel->mapFrom(this, event->position());
        if (event->button() != Qt::LeftButton || !m_panel->rect().contains(pos.toPoint())) {
            PuzzleView::mousePressEvent(event);
            return;
        }
        if (m_stage == Released) {
            emit viewEvent({"open", {}});
        } else if (m_stage < Released) {
            for (int i = 0; i < 6; ++i) {
                if (QRectF(centers[i] - 15, 169, 30, 49).contains(pos / 1.4)) {
                    activateKey(i + 1);
                    break;
                }
            }
        }
    }

private:
    QLabel *m_panel;
    QLabel *m_message;
    int m_stage = Locked;
};

class MahjongPuzzle final : public Puzzle
{
public:
    using Puzzle::Puzzle;
    QString promptText(const QString &) const override { return QStringLiteral("查看麻将牌"); }

    PuzzleView *createView(QWidget *parent) override
    {
        auto *view = new MahjongView(parent);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (m_stage == Released && event.type == QLatin1String("open")) {
                m_stage = Open;
                emit eventPublished(QStringLiteral("majiang.opened"));
            } else if (m_stage < Released && event.type == QLatin1String("increment")) {
                const int index = event.payload.value("index", -1).toInt();
                if (index < 0 || index >= 6)
                    return;
                m_digits[index] = QChar('0' + (m_digits.at(index).digitValue() + 1) % 10);
                // _43_Bed 每次拨动后立即判定，解锁门后保留原来的数字。
                if (m_stage == Locked && m_digits == QLatin1String("240402")) {
                    m_stage = Unlocked;
                    emit eventPublished(QStringLiteral("majiang.unlocked"));
                } else if (m_stage == Unlocked && m_digits == QLatin1String("304256")
                           && visitedBedrooms()) {
                    m_stage = Released;
                    emit eventPublished(QStringLiteral("majiang.released"));
                }
            } else {
                return;
            }
            view->showState(m_digits, m_stage, feedback());
        });
        view->showState(m_digits, m_stage, feedback());
        return view;
    }

    void applyWorldAppearance(MeshActor *) override { setWorldTexture(panel(m_digits, m_stage)); }
    QJsonObject saveState() const override { return {{"stage", m_stage}, {"digits", m_digits}}; }
    bool restoreState(const QJsonObject &state, QString *error) override
    {
        const int stage = state.value("stage").toInt(Locked);
        const QString digits = state.value("digits").toString(QStringLiteral("000000"));
        if (stage < Locked || stage > Open || digits.size() != 6 || digits.contains(QRegularExpression("[^0-9]"))) {
            if (error)
                *error = QStringLiteral("麻将机关存档状态非法。");
            return false;
        }
        m_stage = stage;
        m_digits = digits;
        return true;
    }

private:
    bool visitedBedrooms() const
    {
        if (!worldState())
            return false;
        for (int room : {301, 302, 303, 304, 401, 402, 403, 404}) {
            if (!worldState()->hasFact(QStringLiteral("visited.room_%1").arg(room)))
                return false;
        }
        return true;
    }
    QString feedback() const
    {
        if (m_stage == Open)
            return QStringLiteral("打开了暗格。");
        if (m_stage == Released)
            return QStringLiteral("密码正确。点击面板或按回车打开暗格。");
        if (m_stage == Unlocked && m_digits == QLatin1String("240402"))
            return QStringLiteral("密码正确，门锁解除。");
        return {};
    }
    int m_stage = Locked;
    QString m_digits = QStringLiteral("000000");
};
} // namespace

QImage initialMahjongImage()
{
    return panel(QStringLiteral("000000"), Locked);
}

Puzzle *createMahjongPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new MahjongPuzzle(def, sprite);
}
