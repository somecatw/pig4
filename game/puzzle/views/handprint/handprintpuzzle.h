#ifndef HANDPRINTPUZZLE_H
#define HANDPRINTPUZZLE_H

#include "gameobject.h"
#include "puzzle.h"

// 三楼外圈七个房间墙上的手印线索。每局把 0..7 八个高度档随机分给外圈八间房，
// 七个能进的房间各占一档，剩下那一档属于进不去的北走廊。
// 纯展示物：贴图由 initialHandprintImage() 在建网格时提供，这里只负责把
// sprite 摆到该档对应的离地高度上。
class HandprintPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit HandprintPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent = nullptr);

    QString codeId() const override { return m_codeId; }
    // 只有 seed 那一条生成排列；其余返回空串，避免覆盖注册表里已有的值。
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    void applyWorldAppearance(MeshActor *sprite) override;

private:
    void placeAtLevel();

    QString m_codeId;
    int m_slot = 0;
    bool m_seed = false;
    int m_pinSlot = -1;
    int m_pinLevel = 0;
    int m_level = 0;
    // marker 的基准位置（含贴墙偏移）；之后只改 Y。
    Transform m_base;
    float m_floorY = 0.0f;
    float m_scale = 1.0f;
    bool m_placeable = false;
};

QImage initialHandprintImage(const PuzzleDef &def);
Puzzle *createHandprintPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // HANDPRINTPUZZLE_H
