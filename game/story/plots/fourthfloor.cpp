#include "storydirector.h"

#include "door.h"
#include "overlayui.h"
#include "puzzle/views/gas/gaspuzzle.h"
#include "roommanager.h"
#include "worldstate.h"

namespace {
bool hasLight(const WorldState &world)
{
    bool held = false;
    return world.evaluateLeaf("item.flashlight_with_battery", &held) && held;
}

QString protagonist(const WorldState *world)
{
    return world && world->hasFact("flag.known.ruxin") ? "如心" : "丹";
}

GasPuzzle *rack(RoomManager *rooms)
{
    auto *target = rooms ? rooms->findInteractableById("shotgun") : nullptr;
    return target ? dynamic_cast<GasPuzzle *>(target->puzzle) : nullptr;
}

bool leaking(RoomManager *rooms)
{
    auto *puzzle = rack(rooms);
    return puzzle && puzzle->leaking();
}

// Fall、Gas1 和 Gas2 在同一帧停下等旁白，之后才淡入 GAME OVER。
void badEnding(StorySequence &s, const QString &movie, const QString &text, const QString &title)
{
    s.command("cgSequence", {movie, 1, 123});
    s.command("clearBackground");
    s.narrate("……");
    s.narrate(text);
    s.command("cgSequence", {movie, 125, 192});
    s.narrate(QString("“%1结局”达成！").arg(title));
    s.command("returnToTitle");
}

class FallPlot final : public StoryPlot
{
public:
    explicit FallPlot(const WorldState *world) : m_world(world) {}
    QString id() const override { return "_1_Fall"; }

    Request onPassage(const QString &from, const QString &to, WorldState &world) const override
    {
        // 从五北下楼是安全的。只在跨入时判定，避免背包变化或读档时补触发。
        if (to == "room_4ncorridor" && from != "room_5ncorridor" && !hasLight(world))
            return {"module_1", "ending.fall"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module != "module_1")
            return;
        const QString who = protagonist(m_world);
        s.cg("黑屏", "立即");
        s.narrate("【砰！】");
        s.say(who, "啊！");
        badEnding(s, "hazards/fall",
                  QString("【黑暗的走廊似乎隐藏着机关。%1掉下去后，再也没有站起来……】").arg(who),
                  "坠落");
    }

    const WorldState *m_world;
};

class GasPlot final : public StoryPlot
{
public:
    GasPlot(RoomManager *rooms, const WorldState *world) : m_rooms(rooms), m_world(world) {}
    QString id() const override { return "_3_Gas"; }

    Request onPassage(const QString &from, const QString &to, WorldState &) const override
    {
        if (from == "room_404" && to == "room_402" && leaking(m_rooms))
            return {"module_window", "ending.gas"};
        return {};
    }

    Request checkRoom(const QString &room, const WorldState &) const override
    {
        if (room == "room_402" && leaking(m_rooms))
            return {"module_1", "ending.gas"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        const bool window = module == "module_window";
        if (!window && module != "module_1")
            return;
        const QString who = protagonist(m_world);
        s.action([rooms = m_rooms] {
            if (auto *puzzle = rack(rooms))
                puzzle->syncEntrances();
        });
        const auto entrance = [&] {
            s.command("setBackground", {window ? "hazards/mist.json" : "hazards/green.json"});
            if (window)
                s.camera({542, 18, -680}, {527, 14, -680}, "room_402");
            else
                s.camera({469, 18.86f, -694}, {490, 14, -730}, "room_402");
        };
        entrance();
        s.say(who, "……");
        s.say(who, "这……这是什么气味……");
        s.camera({520, 18.86f, -694}, {520, 18, -663}, "room_402");
        s.command("setBackground", {"hazards/mist.json"});
        s.say(who, "！");
        s.say(who, "这是……毒气！");
        entrance();
        s.say(who, "不行！我要赶紧离开这里……");
        s.say(who, "可……可是……好难受……谁来救救我……");
        badEnding(s, window ? "hazards/gas_window" : "hazards/gas_door",
                  QString("【随着毒气充斥整个房间，%1的意识也渐渐远去……】").arg(who),
                  "毒气");
    }

    RoomManager *m_rooms;
    const WorldState *m_world;
};
} // namespace

std::unique_ptr<StoryPlot> createFallPlot(const WorldState *world)
{
    return std::make_unique<FallPlot>(world);
}

std::unique_ptr<StoryPlot> createGasPlot(RoomManager *rooms, const WorldState *world)
{
    return std::make_unique<GasPlot>(rooms, world);
}

bool StoryDirector::confirmDangerousDoor(Door *door)
{
    if (!door || !m_ctx.roomManager || !m_ctx.currentRoom || !m_ctx.world
        || !m_ctx.storyView || !m_ctx.stageOverlay || m_ctx.stageOverlay->hasContent()
        || !m_activeKey.isEmpty() || triggersSuppressed())
        return false;

    const QString room = m_ctx.currentRoom();
    const bool north402 = door->roomId() == "room_4ncorridor" && door->markerId() == "4N_402";
    const bool dark = ((room == "room_401" && door->roomId() == "room_401" && door->markerId() == "4n")
                       || (room == "room_402" && north402)) && !hasLight(*m_ctx.world);
    const bool into402 = (room == "room_4ncorridor" && north402)
        || (room == "room_404" && door->roomId() == "room_402" && door->markerId() == "window_1");
    // 原作 _7_Ruby.module_4 给 3 号门加剧情，_5_MeetShadow.module_3 解除。
    // 只有从更衣室推门时犹豫，拿到霰弹枪也要先遇见黑影。
    const bool intoPool = room == "room_locker" && door->roomId() == "room_pool"
        && door->markerId() == "pool_shower" && m_ctx.world->hasFact("event.study_cardscan.solved")
        && !m_ctx.world->hasFact("trigger.pool_shadow");
    if (!dark && !intoPool && !(into402 && leaking(m_ctx.roomManager)))
        return false;

    StoryScript script;
    script.id = "_2_Door";
    script.key = script.id + ":module_1";
    StorySequence s(script);
    s.say(protagonist(m_ctx.world), dark ? "（我有不好的预感……确实要进去看看吗？）"
                                         : "（里面好像有动静，我到底要不要进去看看呢？）");
    s.command("select", {"进去看看", "还是别去了"});
    m_pendingDoor = door;
    startScript(script);
    return true;
}
