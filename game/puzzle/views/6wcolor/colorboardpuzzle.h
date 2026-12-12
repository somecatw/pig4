#ifndef COLORBOARDPUZZLE_H
#define COLORBOARDPUZZLE_H

#include "puzzle.h"

#include <QColor>
#include <QList>

// 六楼西走廊颜色提示板：10 个固定图案对应数字 0-9，每局随机分配 10 种颜色。
// 展示物，只画在世界贴图上。
class ColorBoardPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit ColorBoardPuzzle(const PuzzleDef &def, MeshActor *sprite,
                              QObject *parent = nullptr);

    QString codeId() const override { return m_codeId; }
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;

    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    QList<QColor> m_colors;
    QList<int> m_slotDigits;
    QString m_codeId;
};

QImage initialColorBoardImage();
Puzzle *createColorBoardPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // COLORBOARDPUZZLE_H
