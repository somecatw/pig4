#include "story/storyplot.h"

#include "roommanager.h"
#include "worldstate.h"

// 五西反击和两条黑影 B 使用同一组攻击镜头，矩阵取自元件 1760、1761。
void shadowAttack(StorySequence &s, const QString &speaker)
{
    s.command("showCg", {"黑影攻击", "黑底", QJsonObject{
        {"scale", 0.65}, {"x", -25.05}, {"y", -34}}});
    s.say("黑影", "……");
    s.say(speaker, "不……不要！");
    s.command("showCg", {"黑影攻击", "黑底", QJsonObject{
        {"x", -214.05}, {"y", -149}}});
    s.narrate("【黑影一步步向" + speaker + "逼近，抡起了手中的武器。】");
    s.say(speaker, "啊——！");
}

namespace {
void shadowMovie(StorySequence &s, bool endingA, bool known = false)
{
    s.command("cgSequence", {"hazards/shadow", 1, 123});
    s.command("clearBackground");
    if (endingA)
        s.say("丹", "（小七……）");
    else
        s.narrate(known ? "【如心倒在血泊之中，不再动弹。】" : "【丹倒在血泊之中，不再动弹。】");
    s.command("cgSequence", {"hazards/shadow", 125, 192});
    s.narrate(endingA ? "“黑影结局A”达成！" : "“黑影结局B”达成！");
    // Line.ending 将两条黑影结局归为支线，片尾照常播放演职员表。
    s.command("showCast");
}

class ShadowAPlot final : public StoryPlot
{
public:
    explicit ShadowAPlot(RoomManager *rooms) : m_rooms(rooms) {}
    QString id() const override { return "_10_HYJJ_A"; }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (room == "room_2ecorridor" && m_rooms && m_rooms->eastPassageOpen()
            && !world.hasFact("got.key_6"))
            return {"module_1", "ending.shadowA"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module != "module_1")
            return;
        s.narrate("【脚步声。】");
        s.say("丹", "谁？");
        s.camera({735, 12, 376}, {694, 14, 351}, "room_2ecorridor");
        s.narrate("");
        s.command("shake", {20.0 / 400, 50});
        s.cg("黑屏", "迅速");
        s.say("丹", "啊！");
        s.cg("黑影结局A");
        s.narrate("【黑影突然出现，勒住了丹的脖子。】");
        s.say("丹", "咳咳……救……");
        s.say("丹", "……");
        s.command("clearPortraits");
        s.narrate("【随着绳子越勒越紧，丹的意识渐渐模糊……】");
        shadowMovie(s, true);
    }
    RoomManager *m_rooms;
};

class ShadowBPlot final : public StoryPlot
{
public:
    explicit ShadowBPlot(const WorldState *world) : m_world(world) {}
    QString id() const override { return "_11_HYJJ_B"; }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (!world.hasFact("got.key_6"))
            return {};
        // 泳池看枪架当前状态，五西则看两把枪的取得记录。
        bool placed = false;
        if (room == "room_pool"
            && world.evaluateLeaf("placed.shotgun.room_404.shotgun", &placed) && placed)
            return {"module_1", "ending.shadowB"};
        if (room == "room_5wcorridor" && world.hasFact("got.shotgun")
            && !world.hasFact("got.revolver"))
            return {"module_2", "ending.shadowB"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        const bool pool = module == "module_1";
        if (!pool && module != "module_2")
            return;
        if (pool) {
            s.say("丹", "啊！黑影！");
            s.portrait("黑影", "黑影1");
        }
        s.command("shake", {20.0 / 400, 50});
        s.say("丹", "啊！");
        s.cg("黑屏", "覆盖");
        s.narrate(pool ? "【黑影发现了丹，并将丹打倒在地。】"
                       : "【黑影突然从背后偷袭，将丹打倒在地。】");
        shadowAttack(s, "丹");
        s.cg("白屏");
        shadowMovie(s, false, m_world && m_world->hasFact("flag.known.ruxin"));
    }
    const WorldState *m_world;
};
} // namespace

std::unique_ptr<StoryPlot> createShadowEndingAPlot(RoomManager *rooms)
{
    return std::make_unique<ShadowAPlot>(rooms);
}

std::unique_ptr<StoryPlot> createShadowEndingBPlot(const WorldState *world)
{
    return std::make_unique<ShadowBPlot>(world);
}
