#include "story/storyplot.h"

#include "door.h"
#include "roommanager.h"
#include "worldstate.h"

namespace {
enum class Outcome { None, Escape, Explosion };

Outcome outcome(const QString &room, const WorldState &world, RoomManager *rooms)
{
    if (room != "room_lab" || !world.hasFact("got.energy_source")
        || world.hasFact("ending.escape") || world.hasFact("ending.explosion"))
        return Outcome::None;

    // d23 / d25 看的是 301 一侧当前的通行状态。自动关门不等于重新上锁。
    auto *doors = rooms ? rooms->doorSystem() : nullptr;
    const auto *front = doors ? doors->findDoor("room_301", "9") : nullptr;
    const auto *window = doors ? doors->findDoor("room_301", "window_1") : nullptr;
    if (!front || !window)
        return Outcome::None;
    return front->interactionState() == 1 || window->interactionState() == 1
        ? Outcome::Explosion : Outcome::Escape;
}

class EscapePlot final : public StoryPlot
{
public:
    EscapePlot(RoomManager *rooms, WorldState *world) : m_rooms(rooms), m_world(world) {}
    QString id() const override { return "_14_End3"; }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (outcome(room, world, m_rooms) == Outcome::Escape)
            return {"module_1", "ending.escape"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module == "module_1")
            module_1(s);
        else if (module != "module_2")
            return;

        // 原版 jump 直接进入 module_2 的结局影片。
        s.narrate("“逃脱结局”达成！");
        s.command("showCast");
    }

    void module_1(StorySequence &s) const
    {
        s.camera({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.portrait("胥洋", "胥洋_差分坚定");
        s.say("胥洋", "啊，如心！");
        s.say("如心", "胥洋，给！这就是能量源。");
        s.command("consumeItem", {"energy_source"});
        s.say("胥洋", "太好了，我这边已经一切就绪，安装上能量源后，空间隧道就可以启动了。");
        s.say("如心", "那我们抓紧时间吧。");
        s.command("clearPortraits");
        s.narrate("……");
        s.cg("空间隧道", "白屏");
        s.say("胥洋", "成功了！空间隧道顺利启动！");
        s.say("如心", "太好了！");
        s.say("胥洋", "如心，抓紧我的手，我们一口气冲进去！");
        s.say("如心", "嗯！");
        for (const auto *line : {"三！", "二！", "一！", "走！"})
            s.say("胥洋", line);
        s.cg("白屏");
        s.cg("黑屏", "迅速");
        s.narrate("……");
        s.narrate("【之后。】");
        s.cg("死界");
        s.portrait("胥洋", "胥洋_差分闭眼笑");
        s.say("胥洋", "干得好！如心，我们成功离开炼狱空间了！");
        s.say("如心", "可是，我们现在又是在哪？");
        s.say(m_world && m_world->hasFact("flag.known.buliluo") ? "布莉萝" : "???", "这里是死界。");
        s.say("如心", "！");
        s.command("showPortraits", {QJsonArray{"布莉萝", "小布"}, QJsonArray{"胥洋", "胥洋_差分坚定"}});
        s.action([world = m_world] {
            if (world)
                world->setFact("flag.known.buliluo");
        });
        s.say("胥洋", "啊？是小布！");
        s.say("如心", "小布……");
        s.say("布莉萝", "你们可以啊，竟敢擅自破坏炼狱，回到死界。");
        s.say("胥洋", "不……不是的，小布你听我说……");
        s.say("布莉萝", "无需多言，你们的一举一动都在我们的掌握之中。");
        s.say("布莉萝", "只要死神长一个命令，你们的计划就无法得逞。");
        s.say("如心", "……");
        s.say("布莉萝", "但是，死神长并没有这么做。");
        s.command("showPortraits", {QJsonArray{"布莉萝", "小布"}, QJsonArray{"胥洋", "胥洋"}});
        s.say("胥洋", "你的意思是？");
        s.command("showPortraits", {QJsonObject{{"speaker", "布莉萝"}, {"image", "小布"}, {"overlay", "515"}},
                                    QJsonArray{"胥洋", "胥洋"}});
        s.say("布莉萝", "相反，死神长似乎对你们的才华颇为欣赏。");
        s.say("布莉萝", "因此，这事就到止为止，不再追究了。");
        s.say("如心", "真的？太好了！");
        s.command("showPortraits", {QJsonArray{"布莉萝", "小布"}, QJsonArray{"胥洋", "胥洋"}});
        s.say("布莉萝", "不过前提是，如心，现在赶紧跟布莉萝走，不要再折腾了。");
        s.say("布莉萝", "假若继续执迷不悟，死神长真怪罪下来，你们的日子可就不好过了哦。");
        s.say("胥洋", "放心吧，如心，我陪你一起走，请相信我的承诺，我一定会让你重生的。");
        s.say("如心", "嗯，谢谢你，胥洋。");
        s.say("布莉萝", "那么，启程吧。");
        s.cg("黑屏");
        s.narrate("【最终，如心和胥洋顺利地逃离了炼狱，回到死界。】");
        s.narrate("【布莉萝也顺利地完成了任务，带着如心和胥洋离开了。】");
    }

    RoomManager *m_rooms;
    WorldState *m_world;
};

class ExplosionPlot final : public StoryPlot
{
public:
    explicit ExplosionPlot(RoomManager *rooms) : m_rooms(rooms) {}
    QString id() const override { return "_12_HYJJ_C"; }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (outcome(room, world, m_rooms) == Outcome::Explosion)
            return {"module_1", "ending.explosion"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module == "module_1")
            module_1(s);
        else if (module != "module_2")
            return;

        s.cg("黑屏");
        s.narrate("【炸弹引燃了整个房间，如心受伤后昏死过去。】");
        s.narrate("“爆炸结局”达成！");
        s.command("returnToTitle");
    }

    static void module_1(StorySequence &s)
    {
        s.camera({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.portrait("胥洋", "胥洋_差分震惊");
        s.say("胥洋", "啊，如心！");
        s.say("如心", "胥洋，给，这就是能量源。");
        s.say("如心", "咦？胥洋,你身旁的是……");
        s.command("showPortraits", {QJsonObject{
            {"speaker", "黑影"}, {"image", "倪丹"}, {"overlay", "478"},
            {"mirrorX", true}, {"tint", "#89664d"}}});
        s.say("如心", "啊！是黑影！");
        s.command("clearPortraits");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.narrate("【黑影看到如心后显得非常慌张，慌不择路地往另一边的门跑去。】");
        s.say("胥洋", "等等！那边的门是……");
        s.cg("炸弹", "迅速");
        s.say("如心", "不要！");
        s.cg("黑屏");
        s.narrate("【可是为时已晚，黑影触碰了铁门，牵动了炸弹的引线，炸弹开始了倒计时。】");
        s.say("胥洋", "！");
        for (const auto *line : {"【“五”】", "【“四”】", "【“三”】", "【“二”】", "【“一”】"})
            s.narrate(line);
        s.say("胥洋", "完……完蛋了……");
        s.narrate("【“零”】");
        s.say("如心", "啊————————！");
        s.cg("白屏");
        // d79/80 与 d87/88 各共用一扇门。
        s.command("lockDoor", {"room_6ncorridor", "6N_lab"});
        s.command("setDoorState", {"room_6ncorridor", "6N_lab", 14});
        s.command("lockDoor", {"room_lab", "lab_doc"});
        s.command("setDoorState", {"room_lab", "lab_doc", 14});
    }

    RoomManager *m_rooms;
};
}

std::unique_ptr<StoryPlot> createEscapePlot(RoomManager *rooms, WorldState *world)
{
    return std::make_unique<EscapePlot>(rooms, world);
}

std::unique_ptr<StoryPlot> createExplosionPlot(RoomManager *rooms)
{
    return std::make_unique<ExplosionPlot>(rooms);
}
