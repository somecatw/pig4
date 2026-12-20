#ifndef CUBEPUZZLE_H
#define CUBEPUZZLE_H

#include "puzzle.h"

#include <QList>
#include <QVector>

class CubeView;
class DynamicCodeRegistry;

// 动力室的转动魔方机关。界面 1 是三楼平面九宫格：八个按键对应三楼外圈八间
// 房（中间那格是动力室，画的是手），按键的档位取自手印机关的动态密码，
// 按档位从低到高（本次开局也可能反过来）依次按下即解锁。界面 2 的“转动魔方”
// 把 3、4 楼整体旋转 180°，界面 3 的“魔方复位”转回去；旋转本身由 RoomManager
// 监听 turnedEvent/resetEvent 完成。
class CubePuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit CubePuzzle(const PuzzleDef &def, MeshActor *sprite,
                        QObject *parent = nullptr);

    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    void refreshWorldState() override;

    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;
    void bindDynamicCodes(const DynamicCodeRegistry *codes) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    bool locked() const;
    enum Stage { Grid = 0, Turn = 1, Reset = 2 };

    QString m_codeId;
    QString m_levelsCodeId;
    QString m_turnedEvent;
    QString m_resetEvent;
    QString m_prompt;
    QString m_wrongText;
    QVector<int> m_slots;   // 按键 -> 手印密码里的槽位
    QVector<int> m_levels;  // 按键 -> 手印档位
    QList<int> m_sequence;  // 已按下的档位序列
    bool m_reverse = false;
    int m_stage = Grid;
    CubeView *m_view = nullptr;

    void applyLevels(const QString &code);
    void resetSequence();
    bool isPressed(int button) const;
    QString sequenceText() const;
    void handleCell(int button);
    void handleOk();
    void sendState();
    void showFeedback(const QString &text, int durationMs = 1200);
};

QImage initialCubeImage();
Puzzle *createCubePuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // CUBEPUZZLE_H
