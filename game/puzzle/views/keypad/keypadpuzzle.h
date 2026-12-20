#ifndef KEYPADPUZZLE_H
#define KEYPADPUZZLE_H

#include "puzzle.h"

// 九宫格数字键盘。派生类（如游泳池密码柜）可覆写面板视图、错误文案和整串判定。
class KeypadPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit KeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                          QObject *parent = nullptr);

    void interact(const QString &selectedItemId) override;
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;
    QString solution() const { return m_solution; }
    void setSolution(const QString &solution) { m_solution = solution; }
    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

protected:
    virtual PuzzleView *createKeypadView(QWidget *parent);
    virtual bool tryUnlock(PuzzleView *view, const QString &input);
    virtual bool unlocked() const { return m_solved; }
    virtual QString keypadErrorText() const { return m_errorText; }

    void markKeypadCompleted();
    // 在面板上显示短提示（密码错误等）；非虚，供派生类复用。
    void showKeypadFeedback(PuzzleView *view, const QString &text) const;

    QString m_solution;
    QString m_codeId;
    QString m_event;
    QString m_solvedText;
    QString m_errorText;
    QString m_prompt;
    bool m_solved = false;

private:
    void acceptDigit(PuzzleView *view, QChar digit);
    QString m_input;
    QString m_requiredFact;
};

Puzzle *createKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // KEYPADPUZZLE_H
