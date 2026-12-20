#ifndef MOONPUZZLE_H
#define MOONPUZZLE_H

#include "puzzle.h"

#include <QVector>

// 四楼西走廊的月形凹槽机关。
//   1. 把月亮积木拖进凹槽，盖板下滑，露出六位数字板；
//   2. 六位密码是「0 + 二楼西走廊 RLUD 的四位密码 + 0」；
//   3. 密码正确后数字板也下滑，暗格里显示五位密码和 5 号钥匙。
//   4. 在电脑上用五位密码触发安全程式，再回来输入错误代码取第二节电池。
class MoonPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit MoonPuzzle(const PuzzleDef &def, MeshActor *sprite,
                        QObject *parent = nullptr);

    // 解开后仍要能取走暗格里的钥匙、回看五位密码。
    bool targetable() const override { return true; }
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    QString codeId() const override { return m_code5Id; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;
    void bindDynamicCodes(const DynamicCodeRegistry *codes) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void sendState(PuzzleView *view);
    QString digitsString() const;
    void applyRludCode(const QString &rludCode);

    QString m_moonItem;
    QString m_reward;
    QString m_code5Id;
    QString m_rludCodeId;
    QString m_event;
    QString m_prompt;
    QString m_solution = QStringLiteral("000000");
    QString m_code5;
    QVector<int> m_digits{0, 0, 0, 0, 0, 0};
    bool m_moonInserted = false;
    bool m_solved = false;
    bool m_keyTaken = false;
    bool m_secondOpen = false;
    bool m_batteryTaken = false;
};

QImage initialMoonImage();
Puzzle *createMoonPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // MOONPUZZLE_H
