#ifndef FOURCOLORPUZZLE_H
#define FOURCOLORPUZZLE_H

#include "puzzle.h"

#include <QColor>
#include <QList>
#include <QVector>

class DynamicCodeRegistry;
class PuzzleView;

// 四楼西走廊 403 门旁的颜色幻方：
// 规则与六楼健身室幻方相同（5 个固定格 + 4 个可点击格，
// 1..9 各出现且仅出现一次，横/竖/斜每排和相等），但格子显示的是
// 6wcolor 生成的“数字 -> 颜色”映射，而不是数字。破解后打开 403 的门。
// 点击格子时按 m_cycle 这个**每局随机打乱**的 1..9 顺序换色，而不是逐位 +1。
class FourColorPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit FourColorPuzzle(const PuzzleDef &def, MeshActor *sprite,
                             QObject *parent = nullptr);

    bool targetable() const override { return !m_solved; }
    QString promptText(const QString &) const override { return m_prompt; }
    QString debugStateText() const override;

    // 只读取娱乐室/六楼西走廊共享的 6w_color_map，不生成自己的密码。
    void bindDynamicCodes(const DynamicCodeRegistry *codes) override;

    PuzzleView *createView(QWidget *parent) override;
    void applyWorldAppearance(MeshActor *sprite) override;

    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

private:
    void sendState(PuzzleView *view);
    bool applyColorMap(const QString &mapping);
    bool isMagicSquare() const;

    QVector<int> m_board;
    // 点击换色用的顺序：1..9 的随机排列，每次开局/读档各自一份。
    QVector<int> m_cycle;
    QList<QColor> m_colors;
    QString m_codeId;
    QString m_event;
    QString m_solvedText;
    QString m_prompt;
    bool m_solved = false;
    PuzzleView *m_view = nullptr;
};

QImage initialFourColorImage();
Puzzle *createFourColorPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // FOURCOLORPUZZLE_H
