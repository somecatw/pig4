#include "deathsong.h"

#include "itemicons.h"
#include "keypad/keypadart.h"
#include "keypad/keypadpuzzle.h"
#include "worldstate.h"

#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>

namespace {
// m37 的五个画框在平面图上对应的九宫格位置。m38 的答案按年龄递增记录位置。
const QString positions = QStringLiteral("12579");
// 从入口看向厕所，原作 p0 在左侧墙，p1 在正面墙靠门处，与 PH 尾号相反。
const QStringList frames{"age_painting2", "age_painting1", "age_painting3",
                         "age_painting4", "age_painting5"};
const QStringList ages{"儿童", "少年", "青年", "中年人", "老年人"};
const QStringList photos{"age_child.jpg", "age_teen.jpg", "age_young.jpg",
                         "age_middle.jpg", "age_old.jpg"};

QImage portrait(int slotIndex, int age)
{
    // 场景 56 的亮度及镜像作用在画框实例上，随位置而非人物变化。
    constexpr int brightness[] = {64, 110, 64, 69, 84};
    const QImage source = ItemIcons::imageIcon(photos.at(age));
    const bool floor = slotIndex == 2;
    QImage result(floor ? source.size().transposed() : source.size(), QImage::Format_RGB32);
    result.fill(Qt::black);
    QPainter p(&result);
    p.setOpacity(brightness[slotIndex] / 256.0);
    if (floor) {
        // 地面画朝向入口，PH 的竖轴沿 +Z。
        p.translate(result.width(), 0);
        p.rotate(90);
    }
    if (slotIndex != 3) {
        p.translate(source.width(), 0);
        p.scale(-1, 1);
    }
    p.drawImage(0, 0, source);
    return result;
}

class DeathSongPuzzle final : public KeypadPuzzle
{
public:
    DeathSongPuzzle(const PuzzleDef &def, MeshActor *sprite)
        : KeypadPuzzle(def, sprite)
    {
        randomize();
    }

    void onRoomEntered(const QString &room) override
    {
        if (room != "room_deathsong")
            m_history.clear();
    }

    QString promptAt(const QString &marker, const QString &item) const override
    {
        if (marker == markerId())
            return promptText(item);
        return bathroomUnlocked() ? QStringLiteral("查看画像") : QStringLiteral("按下画框按钮");
    }

    void interactAt(const QString &marker, const QString &item) override
    {
        if (marker == markerId()) {
            interact(item);
            return;
        }
        const int index = frames.indexOf(marker);
        if (index < 0)
            return;
        const QChar position = positions.at(index);
        if (!bathroomUnlocked()) {
            m_history = m_history.right(4) + position;
            if (m_history == m_solution) {
                m_history.clear();
                emit eventPublished("puzzle_deathsong.solved");
                emit noticeRequested(QStringLiteral("答案正确，门锁解除。"));
                return;
            }
        }
        emit noticeRequested(QStringLiteral("一幅%1的画像。").arg(ages.at(m_solution.indexOf(position))));
    }

    void refreshWorldState() override
    {
        applyWorldAppearance(sprite());
        for (int i = 0; i < frames.size(); ++i)
            setWorldTexture(frames.at(i), portrait(i, m_solution.indexOf(positions.at(i))));
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        m_history.clear();
        if (state.isEmpty()) {
            randomize();
            return true;
        }
        QString sorted = state.value("solution").toString();
        std::sort(sorted.begin(), sorted.end());
        if (sorted != positions) {
            if (error)
                *error = QStringLiteral("死亡之歌画像排列无效。");
            return false;
        }
        return KeypadPuzzle::restoreState(state, error);
    }

private:
    void randomize()
    {
        m_solved = false;
        m_solution = positions;
        std::shuffle(m_solution.begin(), m_solution.end(), *QRandomGenerator::global());
    }

    // 逃脱线的书房剧情同时解除两道锁。循环线可独立输入方位密码。
    bool unlocked() const override
    {
        return m_solved || (worldState() && worldState()->hasFact("event.study_cardscan.solved"));
    }

    bool bathroomUnlocked() const
    {
        return worldState() && (worldState()->hasFact("event.puzzle_deathsong.solved")
            || worldState()->hasFact("event.study_cardscan.solved"));
    }

    QString m_history;
};
}

QImage initialDeathSongImage(const QString &marker)
{
    return frames.contains(marker) ? ItemIcons::imageIcon(photos.first()) : keypadPuzzleImage();
}

Puzzle *createDeathSongPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new DeathSongPuzzle(def, sprite);
}
