#ifndef BILLARDPUZZLE_H
#define BILLARDPUZZLE_H

#include "puzzle.h"

#include <QStringList>

// m9 与书房共享四列单词的顺序。暗格的进度独立于这组随机线索。
class BillardPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit BillardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                           QObject *parent = nullptr);

    QString promptText(const QString &) const override { return m_prompt; }
    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;
    void onRoomEntered(const QString &room) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    enum Phase { Locked, Unlocked, Open, Empty };
    Phase phase() const;
    void sendState(PuzzleView *view) const;
    Phase m_phase = Locked;
    QString m_input;
    QStringList m_words;
    QString m_codeId;
    QString m_prompt;
};

QImage initialBillardImage();
Puzzle *createBillardPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // BILLARDPUZZLE_H
