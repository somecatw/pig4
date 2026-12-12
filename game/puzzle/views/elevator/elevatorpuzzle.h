#ifndef ELEVATORPUZZLE_H
#define ELEVATORPUZZLE_H

#include "puzzle.h"
#include <QStringList>

// 电梯选层面板：选择和 3D 传送锚点都使用这个 panel。
class ElevatorPanelPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit ElevatorPanelPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                 QObject *parent = nullptr);

    QString promptText(const QString &) const override
    {
        return QStringLiteral("选择楼层");
    }
    const QString &currentFloor() const { return m_currentFloor; }
    const QStringList &floors() const { return m_floors; }
    // 只保留和本层奇偶相同、且楼里确实有电梯的楼层。
    void setReachableFloors(const QStringList &floors);

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

signals:
    void floorSelected(const QString &floorId);
    void openDoorRequested();

private:
    QStringList m_floors;
    QString m_currentFloor;
};

// 电梯外呼按钮：无全屏界面，按 F 直接通知打开本层电梯门。
class ElevatorCallPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit ElevatorCallPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                QObject *parent = nullptr);

    QString promptText(const QString &) const override
    {
        return QStringLiteral("按电梯");
    }
    const QString &floorId() const { return m_floorId; }

    void interact(const QString &) override { emit callRequested(); }
    void debugActivate() override { emit callRequested(); }
    void applyWorldAppearance(MeshActor *sprite) override;

signals:
    void callRequested();

private:
    QString m_floorId;
};

QImage initialElevatorPanelImage(const PuzzleDef &def);
QImage initialElevatorCallImage();
Puzzle *createElevatorPanelPuzzle(const PuzzleDef &def, MeshActor *sprite);
Puzzle *createElevatorCallPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // ELEVATORPUZZLE_H
