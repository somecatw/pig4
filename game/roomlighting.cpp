#include "roomlighting.h"
#include "room.h"

#include "assetmanager.h"

#include <QTimer>

RoomLighting::RoomLighting(Room *room, QObject *parent)
    : QObject(parent), m_room(room)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(60);
    connect(m_timer, &QTimer::timeout, this, &RoomLighting::tick);
    applyLit(false);
}

bool RoomLighting::hasPairs() const
{
    return m_room != nullptr && !m_room->lightPairs.isEmpty();
}

void RoomLighting::setPowered(bool powered)
{
    if (m_powered == powered)
        return;
    m_powered = powered;
    if (powered) {
        // 通电默认是暗的：只在放电瞬间短暂闪亮，不常亮。
        applyLit(false);
        m_timer->start();
    } else {
        m_timer->stop();
        applyLit(false);
    }
}

void RoomLighting::tick()
{
    // 大部分时间用正常贴图，小概率起亮；亮起后大概率只维持一个 tick。
    m_seed = m_seed * 1664525u + 1013904223u;
    const quint32 r = m_seed >> 8;
    const bool lit = m_lit ? (r % 100u) < 12u : (r % 100u) < 30u;
    applyLit(lit);
}

void RoomLighting::applyLit(bool lit)
{
    if (m_lit == lit)
        return;
    m_lit = lit;
    if (m_room == nullptr)
        return;

    auto &meshes = assetManager.getMeshes();
    for (const RoomLightPair &pair : m_room->lightPairs) {
        if (pair.actor == nullptr)
            continue;
        const int materialId = lit ? pair.litMaterial : pair.normalMaterial;
        if (materialId < 0)
            continue;
        // submitForRender 读 actor 自己的 mesh；assetManager 里的副本负责
        // 之后 updatePosition/updateRuntimeMesh 重新拷贝时保持一致。
        pair.actor->mesh.materialID = ushort(materialId);
        if (pair.actor->meshID < meshes.size())
            meshes[pair.actor->meshID].materialID = ushort(materialId);
    }
}
