#ifndef SHARDPINKPUZZLE_H
#define SHARDPINKPUZZLE_H

#include "puzzle.h"

// 单槽碎片 puzzle：槽里初始嵌着粉色碎片，可以点击取走、拖回放回。
// 背包增减、底部提示和剧情事件全部走 Puzzle 基类的通用信号。
class ShardPinkPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit ShardPinkPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent = nullptr);

    QString promptText(const QString &) const override { return QStringLiteral("查看"); }
    bool holdsItem(const QString &itemId) const override
    {
        return m_filled && m_itemId == itemId;
    }

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

    bool filled() const { return m_filled; }
    const QString &itemId() const { return m_itemId; }

    bool takeItem();
    bool insertItem(const QString &id);

signals:
    void stateChanged();

private:
    QString m_itemId = QStringLiteral("shard_pink");
    bool m_filled = true;
};

QImage initialShardPinkImage(const PuzzleDef &def);
Puzzle *createShardPinkPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // SHARDPINKPUZZLE_H
