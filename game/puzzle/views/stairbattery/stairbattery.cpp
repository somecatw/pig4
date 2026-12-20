#include "stairbattery.h"

#include "itemdrag.h"
#include "itemicons.h"
#include "puzzleui.h"
#include "worldstate.h"

#include <QLabel>
#include <QJsonArray>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
const QStringList singleCell{"big_battery"};
const QStringList twinCells{"battery", "battery_2"};

// 三东 Symbol 1226 和四东 Symbol 1320 共用 150×200 面板和上方按钮。
constexpr int zoom = 2;
const QRectF buttonRect(50.5, 32.05, 50, 50);

QRectF slotRect(int count, int index)
{
    return count == 1 ? QRectF(52, 109.5, 45.85, 70)
                      : QRectF(40 + index * 49, 113, 20.25, 70);
}

int slotAt(int count, const QPoint &pos)
{
    for (int i = 0; i < count; ++i) {
        if (slotRect(count, i).contains(QPointF(pos) / zoom))
            return i;
    }
    return -1;
}

QImage panelImage(const QStringList &cells, bool active)
{
    static const QImage wood = ItemIcons::imageIcon("stair_panel.png");
    static const QImage big = ItemIcons::imageIcon("big_battery.png");
    static const QImage small = ItemIcons::imageIcon("battery1.png");
    QImage image(150 * zoom, 200 * zoom, QImage::Format_ARGB32);
    image.fill(QColor("#914f13"));
    QPainter p(&image);
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    p.scale(zoom, zoom);
    const QRectF face(0, 0, 150, 200);
    p.drawImage(face, wood);
    p.fillRect(face, QColor(0, 0, 0, 51));
    p.setPen(QPen(QColor("#999999"), 3));
    p.drawPolyline(QPolygonF{{1.5, 198.5}, {1.5, 1.5}, {148.5, 1.5}});
    p.setPen(QPen(Qt::black, 3));
    p.drawPolyline(QPolygonF{{148.5, 1.5}, {148.5, 198.5}, {1.5, 198.5}});
    p.setPen(Qt::NoPen);
    p.setBrush(active ? Qt::green : cells.contains(QString()) ? Qt::black : Qt::red);
    p.drawEllipse(buttonRect);
    for (int i = 0; i < cells.size(); ++i) {
        const auto rect = slotRect(cells.size(), i);
        p.fillRect(rect, Qt::black);
        if (!cells[i].isEmpty()) {
            p.setOpacity(0.422);
            p.drawImage(rect, cells.size() == 1 ? big : small);
            p.setOpacity(1);
        }
    }
    return image;
}

class StairPanel final : public ItemDropZone
{
public:
    StairPanel(QWidget *parent, const QStringList &ids) : ItemDropZone(parent)
    {
        setFixedSize(150 * zoom, 200 * zoom);
        setAcceptedIds(ids);
        setHitTest([count = ids.size()](const QPoint &pos) { return slotAt(count, pos) >= 0; });
    }

    QImage image;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter(this).drawImage(0, 0, image);
        ItemDropZone::paintEvent(event);
    }
};

class StairView final : public PuzzleView
{
public:
    StairView(QWidget *parent, const QStringList &ids) : PuzzleView(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->addStretch();
        m_panel = new StairPanel(this, ids);
        layout->addWidget(m_panel, 0, Qt::AlignCenter);
        m_message = new QLabel(this);
        m_message->setStyleSheet("color:#f3e6cc; background:rgba(0,0,0,165); padding:4px 10px;");
        layout->addWidget(m_message, 0, Qt::AlignCenter);
        auto *close = new QToolButton(this);
        close->setText("▼");
        close->setToolTip("关闭 (Esc)");
        close->setFocusPolicy(Qt::NoFocus);
        close->setStyleSheet("QToolButton{color:white;background:transparent;font-size:25px;}"
                             "QToolButton:hover{color:#ffd15c;}");
        connect(close, &QToolButton::clicked, this, &OverlayContent::closeRequested);
        layout->addWidget(close, 0, Qt::AlignCenter);
        layout->addStretch();

        const int count = ids.size();
        connect(m_panel, &ItemDropZone::clickedAt, this, [this, count](const QPoint &pos) {
            const QPointF point = QPointF(pos) / zoom;
            const int index = slotAt(count, pos);
            if (index >= 0)
                emit viewEvent({"slot", {{"index", index}}});
            else if (QLineF(point, buttonRect.center()).length() <= buttonRect.width() / 2)
                emit viewEvent({"activate", {}});
        });
        connect(m_panel, &ItemDropZone::itemDroppedAt, this, [this, count](const QString &id, const QPoint &pos) {
            emit viewEvent({"place", {{"item", id}, {"index", slotAt(count, pos)}}});
        });
        connect(m_panel, &ItemDropZone::dropMissed, this, [this] {
            m_message->setText("请把电池拖到下方的凹槽里。");
        });
    }

    QWidget *appearanceWidget() const override { return m_panel; }

    void showState(const QStringList &cells, bool active, const QString &message)
    {
        m_panel->image = panelImage(cells, active);
        m_panel->update();
        m_message->setText(message);
        syncAppearance();
    }

private:
    StairPanel *m_panel;
    QLabel *m_message;
};

class StairBatteryPuzzle final : public Puzzle
{
public:
    StairBatteryPuzzle(const PuzzleDef &def, MeshActor *sprite)
        : Puzzle(def, sprite)
        , m_ids(def.config.value("dual").toBool() ? twinCells : singleCell)
        , m_cells(m_ids.size(), QString())
        , m_event(def.marker + ".solved")
    {}
    QString promptText(const QString &) const override { return "查看楼梯机关"; }

    bool holdsItem(const QString &id) const override
    {
        return !id.isEmpty() && m_cells.contains(id);
    }

    void interact(const QString &) override
    {
        if (activated())
            emit noticeRequested("机关已激活。");
        else
            emit openViewRequested();
    }

    PuzzleView *createView(QWidget *parent) override
    {
        auto *view = new StairView(parent, m_ids);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (activated())
                return;
            QString message;
            if (event.type == "activate") {
                if (!m_cells.contains(QString())) {
                    emit eventPublished(m_event);
                    view->showState(m_cells, true, "激活了机关。");
                    emit closeViewRequested();
                    emit noticeRequested("激活了机关。");
                    return;
                }
                message = "电力不足。";
            } else if (event.type == "slot" || event.type == "place") {
                const int index = event.payload.value("index", 0).toInt();
                if (index < 0 || index >= m_cells.size())
                    return;
                QString id;
                if (event.type == "place") {
                    id = event.payload.value("item").toString();
                    if (!m_ids.contains(id))
                        return;
                } else {
                    for (const QString &candidate : m_ids) {
                        if (matches("selected." + candidate))
                            id = candidate;
                    }
                }
                if (!id.isEmpty() && (holdsItem(id) || !matches("item." + id)))
                    return;
                const QString old = m_cells[index];
                m_cells[index] = id;
                if (!id.isEmpty())
                    emit itemConsumed(id);
                if (!old.isEmpty())
                    emit itemGranted(old);
                message = id.isEmpty() ? "一个电池凹槽。" : "放入干电池。";
            } else {
                return;
            }
            view->showState(m_cells, false, message);
        });
        view->showState(m_cells, activated(), activated() ? "机关已激活。" :
                        !m_cells.contains(QString()) ? "已放入干电池。" :
                        m_cells.size() == 2 ? "两个电池凹槽。" : "一个电池凹槽。");
        return view;
    }

    void applyWorldAppearance(MeshActor *) override
    {
        setWorldTexture(panelImage(m_cells, activated()));
    }

    // 激活是永久事件，随 WorldState 存档。槽位还要保存放入后未按按钮的状态。
    QJsonObject saveState() const override
    {
        if (m_cells.size() == 1)
            return {{"inserted", !m_cells.first().isEmpty()}};
        return {{"cells", QJsonArray::fromStringList(m_cells)}};
    }
    bool restoreState(const QJsonObject &state, QString *error) override
    {
        if (m_cells.size() == 1) {
            m_cells[0] = activated() || state.value("inserted").toBool() ? m_ids.first() : QString();
            return true;
        }
        const auto array = state.value("cells").toArray();
        QStringList cells;
        for (int i = 0; i < m_ids.size(); ++i) {
            const QString id = i < array.size() ? array[i].toString() : QString();
            if ((!id.isEmpty() && (!m_ids.contains(id) || cells.contains(id)))
                || (activated() && id.isEmpty())) {
                if (error)
                    *error = "三楼东走廊的电池状态非法。";
                return false;
            }
            cells.append(id);
        }
        m_cells = cells;
        return true;
    }

private:
    bool matches(const QString &leaf) const
    {
        bool result = false;
        return worldState() && worldState()->evaluateLeaf(leaf, &result) && result;
    }
    bool activated() const { return worldState() && worldState()->hasFact("event." + m_event); }
    const QStringList m_ids;
    QStringList m_cells;
    const QString m_event;
};
} // namespace

QImage initialStairBatteryImage(const PuzzleDef &def)
{
    return panelImage(QStringList(def.config.value("dual").toBool() ? 2 : 1, QString()), false);
}

Puzzle *createStairBatteryPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new StairBatteryPuzzle(def, sprite);
}
