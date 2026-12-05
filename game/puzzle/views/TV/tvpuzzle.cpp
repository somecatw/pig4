#include "tvpuzzle.h"
#include "tvart.h"

#include <QTimer>

TVPuzzle::TVPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
{
}

void TVPuzzle::interact(const QString &selectedItemId)
{
    if (m_on)
        return;
    if (selectedItemId != QStringLiteral("remote")
        && selectedItemId != QStringLiteral("remote_with_battery")) {
        emit noticeRequested(QStringLiteral("电视没有反应。也许需要遥控器。"));
        return;
    }
    turnOn();
}

void TVPuzzle::turnOn()
{
    if (m_snowTimer == nullptr) {
        m_snowTimer = new QTimer(this);
        m_snowTimer->setInterval(100);
        connect(m_snowTimer, &QTimer::timeout, this, [this] {
            m_seed = m_seed * 1664525u + 1013904223u;
            refreshWorldFrame();
        });
    }
    if (m_charTimer == nullptr) {
        m_charTimer = new QTimer(this);
        m_charTimer->setInterval(500);
        connect(m_charTimer, &QTimer::timeout, this, [this] {
            const QStringList chars = TVArt::tvSequenceCharacters();
            if (!chars.isEmpty())
                m_charIndex = (m_charIndex + 1) % chars.size();
            refreshWorldFrame();
        });
    }

    m_on = true;
    m_seed = 0x51a7c3u;
    m_charIndex = 0;
    refreshWorldFrame();
    m_snowTimer->start();
    m_charTimer->start();
}

void TVPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(TVArt::tvOffImage());
}

void TVPuzzle::refreshWorldFrame()
{
    const QStringList chars = TVArt::tvSequenceCharacters();
    const QVector<int> positions = TVArt::tvSequencePositions();
    QString character;
    int position = 0;
    if (m_charIndex >= 0 && m_charIndex < chars.size()
        && m_charIndex < positions.size()) {
        character = chars.at(m_charIndex);
        position = positions.at(m_charIndex);
    }
    setWorldTexture(TVArt::tvCanvasImage(m_seed, character, position));
}

QImage initialTVImage()
{
    return TVArt::tvOffImage();
}

Puzzle *createTVPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new TVPuzzle(def, sprite);
}
