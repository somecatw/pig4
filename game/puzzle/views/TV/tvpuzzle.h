#ifndef TVPUZZLE_H
#define TVPUZZLE_H

#include "puzzle.h"

class QTimer;

// 301 电视雪花屏：没有全屏界面，选中遥控器按 F 直接在 3D sprite 上开机循环。
class TVPuzzle : public Puzzle
{
    Q_OBJECT
public:
    explicit TVPuzzle(const PuzzleDef &def, MeshActor *sprite,
                      QObject *parent = nullptr);

    bool targetable() const override { return !m_on; }
    QString promptText(const QString &) const override
    {
        return QStringLiteral("打开电视");
    }

    void interact(const QString &selectedItemId) override;
    void debugActivate() override { turnOn(); }
    void applyWorldAppearance(MeshActor *sprite) override;
    void refreshWorldState() override;
    QString codeId() const override;
    QString generateRandomPassword() const override;
    void applyDynamicPassword(const QString &password) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr) override;

    void turnOn();

private:
    QTimer *m_snowTimer = nullptr;
    QTimer *m_charTimer = nullptr;
    quint32 m_seed = 0x51a7c3u;
    int m_charIndex = 0;
    int m_round = 1;
    QString m_hiddenCode;
    bool m_on = false;

    void ensureTimers();
    void startPlayback();
    void refreshWorldFrame();
};

QImage initialTVImage();
Puzzle *createTVPuzzle(const PuzzleDef &def, MeshActor *sprite);

#endif // TVPUZZLE_H
