#include "computer.h"

#include "dynamiccodes.h"
#include "itemdrag.h"
#include "puzzleui.h"
#include "worldstate.h"

#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QRectF keyRect(int i)
{
    return {85.5 + 73.36 * i, 198.6, 61.25, 61.25};
}

// Symbol 1156 的 0 是棋盘格，1 到 9 分别将对应位置的颜色反转。
constexpr int checker = 0b101010101;
void grid(QPainter &p, const QRectF &box, int bits)
{
    const qreal size = box.width() / 3;
    p.setPen(QPen(Qt::black, size * 2 / 15));
    for (int i = 0; i < 9; ++i) {
        p.setBrush(bits & (256 >> i) ? Qt::red : Qt::white);
        p.drawRect(QRectF(box.x() + (i % 3) * size, box.y() + (i / 3) * size, size, size));
    }
}

QImage monitorImage(const QString &digits, bool locked, int progress = -1)
{
    QImage image(600, 400, QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QFont font("Microsoft YaHei");
    font.setPixelSize(34);
    p.setFont(font);
    p.setPen(Qt::white);
    if (progress >= 0) {
        p.drawText(QRect(46, 130, 380, 48), Qt::AlignCenter, "识别中，请稍候……");
        p.setBrush(QColor("#ff7700"));
        p.drawRect(132, 215, 300, 20);
        p.fillRect(132, 215, progress * 10, 20, QColor("#ffbd00"));
    } else if (locked) {
        p.drawText(image.rect(), Qt::AlignCenter,
                   "警告：输入了不合法的密码\n系统已启动安全程式\n错误代码：000048");
    } else {
        // Symbol 1165 上排是静态加法提示，下排五块可以逐个点击。
        p.drawText(235, 99, 26, 46, Qt::AlignCenter, "+");
        p.drawText(308, 99, 26, 46, Qt::AlignCenter, "=");
        p.drawText(426, 196, 110, 66, Qt::AlignCenter, "= $");
        p.setBrush(QColor("#666666"));
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF{{205.7, 90.5}, {237.5, 122.4}, {205.7, 154.1}, {174, 122.4}});
        grid(p, {183.25, 100, 45, 45}, checker);
        grid(p, {263, 100, 45, 45}, 0b111100111);
        grid(p, {334, 100, 45, 45}, 0b010110010);
        for (int i = 0; i < digits.size(); ++i) {
            const int d = digits[i].digitValue();
            grid(p, keyRect(i), checker ^ (d ? (512 >> d) : 0));
        }
    }
    return image;
}

class Monitor final : public ItemDropZone
{
public:
    using ItemDropZone::ItemDropZone;
    QImage image;
    void paintEvent(QPaintEvent *) override { QPainter(this).drawImage(0, 0, image); }
};

class ComputerView final : public PuzzleView
{
public:
    explicit ComputerView(QWidget *parent) : PuzzleView(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->addStretch();
        m_panel = new Monitor(this);
        m_panel->setFixedSize(600, 400);
        layout->addWidget(m_panel, 0, Qt::AlignCenter);
        auto *close = new QToolButton(this);
        close->setText("▼");
        close->setToolTip("关闭 (Esc)");
        close->setFocusPolicy(Qt::NoFocus);
        close->setStyleSheet("QToolButton{color:white;background:transparent;font-size:25px;}"
                             "QToolButton:hover{color:#ffd15c;}");
        connect(close, &QToolButton::clicked, this, &OverlayContent::closeRequested);
        layout->addWidget(close, 0, Qt::AlignCenter);
        layout->addStretch();
        connect(m_panel, &ItemDropZone::clickedAt, this, [this](const QPoint &pos) {
            for (int i = 0; i < 5; ++i) {
                if (keyRect(i).contains(pos)) {
                    activateKey(i + 1);
                    return;
                }
            }
            emit viewEvent({"check", {}});
        });
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (++m_frame < 30)
                setScreen(monitorImage({}, false, m_frame));
            else {
                m_timer.stop();
                setScreen(monitorImage({}, true));
                syncAppearance();
            }
        });
    }

    QWidget *appearanceWidget() const override { return m_panel; }
    void activateKey(int n) override
    {
        if (n >= 1 && n <= 5)
            emit viewEvent({"decrement", {{"index", n - 1}}});
    }

    void display(const QString &digits, bool locked, bool animate = false)
    {
        setScreen(monitorImage(digits, locked));
        syncAppearance();
        // 最终状态先同步到世界，识别动画期间按 Esc 也不会把进度条留在场景里。
        if (animate) {
            setScreen(monitorImage({}, false, 0));
            m_timer.start(1000 / 30);
        }
    }

private:
    void setScreen(const QImage &image)
    {
        m_panel->image = image;
        m_panel->update();
    }
    Monitor *m_panel;
    QTimer m_timer;
    int m_frame = 0;
};

QString randomDigits()
{
    return QString::number(QRandomGenerator::global()->bounded(100000)).rightJustified(5, '0');
}

class ComputerPuzzle final : public Puzzle
{
public:
    using Puzzle::Puzzle;
    QString promptText(const QString &) const override { return "查看电脑"; }
    void bindDynamicCodes(const DynamicCodeRegistry *codes) override
    {
        m_codes = codes;
    }
    PuzzleView *createView(QWidget *parent) override
    {
        auto *view = new ComputerView(parent);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (locked())
                return;
            // 原作点击屏幕也会校验，允许在拿到线索后确认此前就已排对的图案。
            if (event.type == "decrement") {
                const int i = event.payload.value("index", -1).toInt();
                if (i < 0 || i >= 5)
                    return;
                m_digits[i] = QChar('0' + (m_digits.at(i).digitValue() + 9) % 10);
            } else if (event.type != "check") {
                return;
            }
            const bool accepted = worldState() && worldState()->hasFact("event.puzzle_4wmoon.solved")
                && m_codes && m_digits == m_codes->code("pc_code");
            if (accepted)
                emit eventPublished("puzzle_computer.solved");
            view->display(m_digits, accepted, accepted);
        });
        view->display(m_digits, locked());
        return view;
    }
    void applyWorldAppearance(MeshActor *) override { setWorldTexture(monitorImage(m_digits, locked())); }
    QJsonObject saveState() const override { return {{"digits", m_digits}}; }
    bool restoreState(const QJsonObject &state, QString *error) override
    {
        const auto digits = state.value("digits").toString();
        if (!state.contains("digits")) {
            m_digits = randomDigits();
            return true;
        }
        if (digits.size() != 5 || !std::all_of(digits.begin(), digits.end(), [](QChar c) {
                return c >= '0' && c <= '9';
            })) {
            if (error)
                *error = "电脑密码应为五位数字。";
            return false;
        }
        m_digits = digits;
        return true;
    }
private:
    bool locked() const { return worldState() && worldState()->hasFact("event.puzzle_computer.solved"); }
    const DynamicCodeRegistry *m_codes = nullptr;
    QString m_digits = randomDigits();
};
} // namespace

QImage initialComputerImage() { return monitorImage("00000", false); }

QImage securityWarningImage() { return monitorImage({}, true); }

PuzzleView *createSecurityWarningView(QWidget *parent)
{
    auto *view = new ComputerView(parent);
    view->display({}, true);
    return view;
}

Puzzle *createComputerPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new ComputerPuzzle(def, sprite);
}
