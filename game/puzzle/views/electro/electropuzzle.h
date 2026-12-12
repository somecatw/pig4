#ifndef ELECTROPUZZLE_H
#define ELECTROPUZZLE_H

#include "puzzle.h"

class ElectroPanelView;

// 405 房间的 2x4 放电面板：八个灯拨到随机正确组合后关闭更衣室放电。
class ElectroPuzzle : public Puzzle
{
    Q_OBJECT
public:
    ElectroPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent = nullptr);

    QString promptText(const QString &selectedItemId) const override;
    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    QString debugStateText() const override;

    QString codeId() const override;
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void pushViewState(ElectroPanelView *view) const;
    int solutionBits() const;

    int m_bits = 0;
    QString m_solution;
    bool m_initialized = false;
    bool m_solved = false;
    QString m_codeId;
    QString m_event;
    QString m_prompt;
};

// 更衣室墙上的纯展示线索：把同一个随机组合画成透明的 2x4 六边形。
class ElectroCluePuzzle : public Puzzle
{
    Q_OBJECT
public:
    ElectroCluePuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent = nullptr);

    void applyWorldAppearance(MeshActor *sprite) override;

    QString codeId() const override { return m_codeId; }
    void applyDynamicPassword(const QString &password) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QString m_pattern;
    QString m_codeId;
};

#endif // ELECTROPUZZLE_H
