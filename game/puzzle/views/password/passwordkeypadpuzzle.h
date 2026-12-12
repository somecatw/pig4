#ifndef PASSWORDKEYPADPUZZLE_H
#define PASSWORDKEYPADPUZZLE_H

#include "puzzle.h"
#include <QStringList>

// 可配置字母密码器：键位、列数、密码和动作键从 JSON config 读取。
// solution 的长度就是密码位数；未配置 submitKey 时输满自动校验。
class PasswordKeypadPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit PasswordKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                  QObject *parent = nullptr);

    bool targetable() const override { return !m_solved; }
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QStringList m_keys;
    int m_columns = 3;
    QString m_clearKey;
    QString m_backspaceKey;
    QString m_submitKey;
    QString m_solution;
    // 可选前置：对应 event.<requireEvent> 事实存在前，密码一律判错。
    QString m_requireEvent;
    QString m_event;
    QString m_solvedText;
    QString m_errorText;
    QString m_prompt;
    QString m_input;
    bool m_solved = false;
};

bool isPasswordKeypadKind(const QString &kind);
QImage initialPasswordKeypadImage(const PuzzleDef &def);
Puzzle *createPasswordKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // PASSWORDKEYPADPUZZLE_H
