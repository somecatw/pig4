#include "portraits.h"

#include "itemicons.h"
#include "puzzleui.h"
#include "worldstate.h"

#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {
// _13_Picture 的坐标是原作地图上标注的三元组，与引擎的 cell 下标不同。
const QStringList paintings{"1W_painting", "2w_painting", "5E_painting", "6E_painting"};
const QStringList coordinates{"131", "231", "533", "633"};
const QStringList images{"portrait_davinci.jpg", "portrait_newton.jpg",
                         "portrait_beethoven.jpg", "portrait_darwin.jpg"};
const QStringList captions{"达·芬奇（1452-1519）的画像。", "牛顿（1643-1727）的画像。",
                           "贝多芬（1770-1827）的画像。", "达尔文（1809-1882）的画像。"};

void bevel(QPainter &p, const QRectF &r, int width)
{
    p.setPen(QPen(QColor(153, 153, 153), width));
    p.drawLine(r.bottomLeft(), r.topLeft());
    p.drawLine(r.topLeft(), r.topRight());
    p.setPen(QPen(Qt::black, width));
    p.drawLine(r.topRight(), r.bottomRight());
    p.drawLine(r.bottomRight(), r.bottomLeft());
}

QImage painting(int person)
{
    QImage image(200, 132, QImage::Format_RGB32);
    image.fill(QColor(69, 60, 43));
    QPainter p(&image);
    bevel(p, {1, 1, 198, 130}, 2);
    p.fillRect(6, 6, 188, 120, Qt::black);
    // 原作 877 的 RGB 系数均为 113/256，背景画框在房间图里。
    p.setOpacity(113.0 / 256);
    p.drawImage(QRect(8, 8, 184, 116), ItemIcons::imageIcon(images.at(person)));
    return image;
}

// 元件 1561，坐标从左上顺时针排列。绘制和鼠标命中共用同一套位置。
const QPointF origins[] = {{28, 24}, {139, 24}, {139, 85}, {28, 85}};
const QRectF confirm(55.6, 146.2, 134, 31.5);
QRectF digitRect(int group, int digit)
{
    constexpr double edges[] = {0, 23, 51.5, 80};
    return QRectF(origins[group] + QPointF(edges[digit], 0),
                  QSizeF(edges[digit + 1] - edges[digit], 35));
}

QImage panel(const QString &digits)
{
    QImage image(500, 400, QImage::Format_RGB32);
    image.fill(QColor(145, 101, 51));
    QPainter p(&image);
    p.scale(2, 2);
    p.setRenderHint(QPainter::Antialiasing);
    bevel(p, {2, 2, 246, 196}, 4);
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(25);
    p.setFont(font);
    for (int group = 0; group < 4; ++group) {
        p.fillRect(QRectF(origins[group], QSizeF(80, 35)), Qt::black);
        p.setPen(group ? Qt::white : Qt::green);
        for (int digit = 0; digit < 3; ++digit) {
            QString label = digits.at(group * 3 + digit);
            if (digit)
                label.prepend(',');
            p.drawText(digitRect(group, digit), Qt::AlignCenter, label);
        }
    }
    // 元件 1546 的三个不等号。
    p.setPen(QPen(Qt::black, 2, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p.drawPolyline(QPolygonF{{128, 36}, {117, 42}, {128, 48}});
    p.drawPolyline(QPolygonF{{172, 77}, {178, 66.5}, {184, 77}});
    p.drawPolyline(QPolygonF{{117, 96.5}, {128, 102.5}, {117, 109}});
    bevel(p, confirm, 2);
    font.setPixelSize(17);
    p.setFont(font);
    p.drawText(confirm, Qt::AlignCenter, QStringLiteral("确定"));
    return image;
}

class PortraitView final : public PuzzleView
{
public:
    explicit PortraitView(QWidget *parent) : PuzzleView(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->addStretch();
        m_panel = new QLabel(this);
        m_panel->setFixedSize(500, 400);
        m_panel->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(m_panel, 0, Qt::AlignCenter);
        m_message = new QLabel(this);
        m_message->setStyleSheet("color: #f3e6cc; background: rgba(0,0,0,165); padding: 4px 10px;");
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

    QWidget *appearanceWidget() const override { return m_panel; }

    void showState(const QString &digits, const QString &message = {})
    {
        m_panel->setPixmap(QPixmap::fromImage(panel(digits)));
        m_message->setText(message.isEmpty()
            ? QStringLiteral("点击白色数字调整，或按 1–9　回车确定") : message);
        syncAppearance();
    }

    void activateKey(int key) override
    {
        if (key >= 1 && key <= 9)
            emit viewEvent({"increment", {{"index", key - 1}}});
    }

    bool handleContentKey(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            emit viewEvent({"submit", {}});
            return true;
        }
        return PuzzleView::handleContentKey(event);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        const QPointF pos = m_panel->mapFrom(this, event->position()) / 2;
        if (event->button() == Qt::LeftButton) {
            for (int i = 0; i < 9; ++i) {
                if (digitRect(1 + i / 3, i % 3).contains(pos)) {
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

private:
    QLabel *m_panel;
    QLabel *m_message;
};

class PortraitPuzzle final : public Puzzle
{
public:
    PortraitPuzzle(const PuzzleDef &def, MeshActor *sprite) : Puzzle(def, sprite) { randomize(); }

    QString promptAt(const QString &marker, const QString &) const override
    {
        return marker == markerId() ? QStringLiteral("交互") : QStringLiteral("查看画像");
    }

    void interactAt(const QString &marker, const QString &) override
    {
        const int i = paintings.indexOf(marker);
        if (i >= 0)
            emit noticeRequested(captions.at(m_order.at(i).digitValue()), 3300);
        else if (marker == markerId()) {
            if (m_solved)
                emit noticeRequested(QStringLiteral("门锁已解除。"));
            else
                emit openViewRequested(marker);
        }
    }

    void interact(const QString &item) override { interactAt(markerId(), item); }
    void debugActivate() override { interact({}); }

    PuzzleView *createView(QWidget *parent) override
    {
        auto *view = new PortraitView(parent);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (m_solved)
                return;
            QString message;
            if (event.type == "increment") {
                const int i = event.payload.value("index", -1).toInt();
                if (i < 0 || i >= 9)
                    return;
                m_digits[i] = QChar('0' + (m_digits.at(i).digitValue() + 1) % 10);
            } else if (event.type == "submit") {
                // 原作只检查二西、五东、六东的到访记录，不要求点过画像。
                m_solved = m_digits == answer().mid(3) && worldState()
                    && worldState()->hasFact("visited.room_2wcorridor")
                    && worldState()->hasFact("visited.room_5ecorridor")
                    && worldState()->hasFact("visited.room_6ecorridor");
                message = m_solved ? QStringLiteral("门锁解除。") : QStringLiteral("密码错误。");
                if (m_solved)
                    emit eventPublished("puzzle_6N.solved");
            } else {
                return;
            }
            view->showState(displayDigits(), message);
        });
        view->showState(displayDigits());
        return view;
    }

    void refreshWorldState() override
    {
        setWorldTexture(panel(displayDigits()));
        for (int i = 0; i < paintings.size(); ++i)
            setWorldTexture(paintings.at(i), painting(m_order.at(i).digitValue()));
    }

    QJsonObject saveState() const override
    {
        return {{"order", m_order}, {"lifespan", m_lifespan}, {"digits", m_digits}, {"solved", m_solved}};
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        if (state.isEmpty()) {
            randomize();
            return true;
        }
        const QString order = state.value("order").toString();
        const QString digits = state.value("digits").toString();
        QString sorted = order;
        std::sort(sorted.begin(), sorted.end());
        if (sorted != "0123" || digits.size() != 9 || !state.value("lifespan").isBool()
            || !state.value("solved").isBool()
            || !std::all_of(digits.begin(), digits.end(), [](QChar ch) { return ch >= '0' && ch <= '9'; })) {
            if (error)
                *error = QStringLiteral("肖像机关存档状态非法。");
            return false;
        }
        m_order = order;
        m_lifespan = state.value("lifespan").toBool();
        m_digits = digits;
        m_solved = state.value("solved").toBool();
        return true;
    }

private:
    void randomize()
    {
        m_order = QStringLiteral("0123");
        auto &rng = *QRandomGenerator::global();
        std::shuffle(m_order.begin(), m_order.end(), rng);
        m_lifespan = rng.bounded(2) == 1;
        m_digits = QStringLiteral("000000000");
        m_solved = false;
    }

    QString answer() const
    {
        // 人物编号按出生年排序。寿命升序为贝多芬、达·芬奇、达尔文、牛顿。
        const QString people = m_lifespan ? QStringLiteral("2031") : QStringLiteral("0123");
        QString result;
        for (QChar person : people)
            result += coordinates.at(m_order.indexOf(person));
        return result;
    }

    QString displayDigits() const { return answer().left(3) + m_digits; }

    QString m_order;
    QString m_digits;
    bool m_lifespan = false;
    bool m_solved = false;
};
}

QImage initialPortraitImage(const QString &marker)
{
    QImage placeholder(paintings.contains(marker) ? QSize(200, 132) : QSize(250, 200), QImage::Format_ARGB32);
    placeholder.fill(Qt::transparent);
    return placeholder;
}

Puzzle *createPortraitPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new PortraitPuzzle(def, sprite);
}
