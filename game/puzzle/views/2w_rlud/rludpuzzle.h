#ifndef RLUDPUZZLE_H
#define RLUDPUZZLE_H

#include "puzzle.h"
#include "rludart.h"

#include <QVector>

// 二楼西走廊的 RLUD 板：
// 四组 3×5 指令网格，每组对应随机密码的一位；玩家从紫色格出发按格内
// 方向/步数行走，经过的格子并集按七段数码管读成一位数字。
// 解开后板下滑，露出暗格线索并发放“干电池”；板下滑后仍可查看。
class RludPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit RludPuzzle(const PuzzleDef &def, MeshActor *sprite,
                        QObject *parent = nullptr);

    // 解开后仍保留交互，方便回来看线索/取电池。
    bool targetable() const override { return true; }
    QString promptText(const QString &) const override
    {
        return QStringLiteral("查看");
    }
    QString debugStateText() const override;

    // 四位随机密码；四组网格由密码确定性生成，读档时通过动态密码恢复。
    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void sendState(PuzzleView *view);
    QString digitsString() const;

    QVector<int> m_digits{0, 0, 0, 0};
    RludArt::Groups m_groups;
    QString m_password;
    QString m_codeId;
    QString m_event;
    bool m_solved = false;
    bool m_batteryTaken = false;
};

QImage initialRludImage();
Puzzle *createRludPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // RLUDPUZZLE_H
