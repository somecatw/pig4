#include "story/storyplot.h"

#include "door.h"
#include "roommanager.h"
#include "worldstate.h"

namespace {
const QString passageCount = QStringLiteral("shadow.passages");
const QString returned = QStringLiteral("trigger.shadow_return");
const QString escaped = QStringLiteral("trigger.shadow_escape");
const QString shotFinished = QStringLiteral("event.story._5_MeetShadow:module_4.finished");
const QString viaWindow = QStringLiteral("flag.shadow_return_window");

class MeetShadowPlot final : public StoryPlot
{
public:
    MeetShadowPlot(RoomManager *rooms, const WorldState *world) : m_rooms(rooms), m_world(world) {}
    QString id() const override { return "_5_MeetShadow"; }
    QStringList events() const override { return {"pickup.key_3"}; }

    Request onEvent(const QString &event) const override
    {
        if (event == "pickup.key_3" && m_world && !m_world->hasFact("trigger.loop.ruyi"))
            return {"module_1", "trigger.pickup.key_3@_5_MeetShadow:module_1"};
        return {};
    }

    Request onPassage(const QString &from, const QString &to, WorldState &world) const override
    {
        if (world.hasFact(shotFinished) && !world.hasFact(returned)) {
            // Room.crossTheDoor 先加一再判定，包括进入 301 的最后一次过门。
            world.setCounter(passageCount, qMin(8, world.counter(passageCount) + 1));
            if (to == "room_301")
                world.setFact(viaWindow, from == "room_303");
        }
        return {};
    }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        bool placed = false;
        if (room == "room_5wcorridor" && !world.hasFact("trigger.loop.ruyi")
            && !world.hasFact("trigger.meet_shadow_ready")
            && world.hasFact("got.shard_pink")
            && world.hasFact("got.shard_orange")) {
            bool hasCard = false;
            if (world.evaluateLeaf("item.idcard", &hasCard) && hasCard
                && world.evaluateLeaf("placed.shard_pink.room_3wcorridor.puzzle_3W", &placed)
                && !placed)
                return {"module_2", "trigger.meet_shadow_ready"};
        }
        // 原作判 m15.zt != 1。空架、以叉换枪都能吓退黑影，挂回枪则不能。
        if (room == "room_pool"
            && world.evaluateLeaf("placed.shotgun.room_404.shotgun", &placed) && !placed)
            return {"module_3", "trigger.pool_shadow"};
        if (room == "room_5wcorridor" && world.hasFact("got.revolver")
            && !world.hasFact("trigger.shadow_shot"))
            return {"module_4", "trigger.shadow_shot"};
        if (room == "room_301" && world.hasFact(shotFinished) && !world.hasFact(returned))
            return {world.counter(passageCount) <= 7 ? "module_5" : "module_9", returned};
        // select 由 StoryDirector 写入选项。原作 jump 在同一位置转入 6 或 7。
        if (room == "room_301" && world.hasFact("event.story._5_MeetShadow:module_5.finished")
            && !world.hasFact(escaped)) {
            if (world.hasFact("story.choice._5_MeetShadow:module_5.0"))
                return {"module_6", escaped};
            if (world.hasFact("story.choice._5_MeetShadow:module_5.1"))
                return {"module_7", escaped};
        }
        if (world.hasFact(escaped) && !world.hasFact("trigger.shadow_fled")
            && (room == "room_3ncorridor" || room == "room_303")) {
            const auto *door = exitDoor(room == "room_303");
            if (door && !door->isLocked())
                return {"module_8", "trigger.shadow_fled"};
        }
        return {};
    }

private:
    Door *exitDoor(bool window) const
    {
        return m_rooms ? m_rooms->doorSystem()->findDoor("room_301", window ? "window_1" : "9")
                       : nullptr;
    }

    void compose(const QString &module, StorySequence &s) const override
    {
        if (module == "module_1")
            module_1(s);
        else if (module == "module_2")
            module_2(s);
        else if (module == "module_3")
            module_3(s);
        else if (module == "module_4")
            module_4(s);
        else if (module == "module_5")
            module_5(s);
        else if (module == "module_6" || module == "module_7")
            escape(s, module == "module_7");
        else if (module == "module_8")
            module_8(s);
        else if (module == "module_9")
            module_9(s);
    }

    static void module_1(StorySequence &s)
    {
        s.narrate("【有人解开了门锁。】");
        s.narrate("【门被打开了。】");
        s.say("丹", "！");
        s.camera({5296, -2874, 1900}, {5296, -2874, 2900});
        s.say("丹", "你是谁？");
        s.portrait("黑影", "黑影1");
        s.say("黑影", "……");
        s.cg("黑屏", "迅速");
        s.say("丹", "啊！");
        s.command("clearCg", {"迅速"});
        s.narrate("【黑影猛地向丹扑来，丹吓得夺路而逃。】");
        s.camera({5296, -2874, 2141}, {5296, -2874, 1141});
        s.teleport({5234.1323f, -2832.148f, 616.8851f}, {5236.9121f, -2832.148f, 1266.8792f});
        s.command("lockDoor", {"room_5wcorridor", "5W_billard"});
        s.command("setDoorState", {"room_5wcorridor", "5W_billard", 2});
        s.narrate("【丹赶紧把门重新锁上。】");
        s.say("丹", "……");
        s.say("丹", "呼，好险……");
        s.narrate("【黑影的出现，让丹产生了莫名的恐惧。】");
        s.say("丹", "这个黑影……");
        s.say("丹", "难……难道，是……");
        s.cg("绑匪");
        s.say("丹", "不……不会吧……他不是已经死了吗？");
        s.say("丹", "或者是……他还有其它同伙……");
        s.narrate("【在丹的内心深处，似乎隐藏着一段不堪回首的过去。】");
        s.command("clearCg");
    }

    void module_2(StorySequence &s) const
    {
        s.say("丹", "谁？");
        s.portrait("黑影", "黑影1");
        s.say("黑影", "……");
        s.say("丹", "！");
        s.command("clearPortraits");
        s.command("setBackground", {"黑屏"});
        s.say("丹", "啊！");
        s.cg("掐脖子1", "迅速");
        s.say("丹", "不要！");
        s.narrate("【黑影掐住了丹的脖子。】");
        s.say("丹", "救命！咳咳……");
        s.cg("掐脖子2");
        s.say("黑影", "……");
        s.say("黑影", "……！");
        s.cg("掐脖子3", "迅速");
        s.narrate("……");
        s.say("丹", "啊！");
        s.command("clearCg", {"迅速"});
        s.command("clearBackground");
        s.narrate("【丹趁其不备，踹开黑影夺路而逃。】");
        s.teleport({2965, -2881, 650}, {3770, -2821, 638});
        // 原作 setValue(1) 将危险门从娱乐室换到生命之歌。
        s.action([rooms = m_rooms] {
            if (!rooms)
                return;
            auto *doors = rooms->doorSystem();
            auto *billard = doors->findDoor("room_5wcorridor", "5W_billard");
            if (billard && billard->interactionState() == 2)
                doors->setInteractionState(billard, 1);
        });
        s.command("lockDoor", {"room_5wcorridor", "5W_lifesong"});
        s.command("setDoorState", {"room_5wcorridor", "5W_lifesong", 2});
        s.narrate("【丹赶紧把门重新锁上。】");
        s.say("丹", "……");
        s.say("丹", "好……好可怕……差点就没命了……");
    }

    static void module_3(StorySequence &s)
    {
        const auto pool = QStringLiteral("room_pool");
        s.say("丹", "！");
        s.camera({-17, 20, 476}, {-32, 16, 359}, pool);
        s.say("丹", "谁……谁在那边？");
        s.portrait("黑影", "黑影1");
        s.say("丹", "赫！黑影？！");
        s.cg("霰弹枪");
        s.say("丹", "别……别过来，否则我……我开枪啦！");
        s.narrate("【丹下意识地举起了霰弹枪。】");
        s.narrate("【但枪里并没有子弹，这让丹心里发慌。】");
        s.cg("黑屏", "迅速");
        s.say("丹", "（上天保佑，别过来，千万别过来……）");
        s.narrate("【幸运的是，黑影似乎被丹的架势镇住了。】");
        s.narrate("【只见黑影转身就跑，溜进了泳池旁边的厨房。】");
        s.camera({-26, 18, 386}, {12, 15, 366}, pool);
        s.command("clearCg", {"迅速"});
        s.command("lockDoor", {"room_kitchen", "kitchen_pool"});
        s.narrate("【厨房的门被重新锁上了。】");
        s.camera({-17, 20, 476}, {-32, 16, 359}, pool);
        s.say("丹", "……");
        s.say("丹", "走……走掉了吗？");
        s.camera({-16, 17, 378}, {9, 3, 365}, pool);
        s.say("丹", "咦？这是……");
        s.narrate("【黑影似乎有点惊慌失措，逃走时不慎把东西掉在地上。】");
        s.giveItem("big_battery");
    }

    void module_4(StorySequence &s) const
    {
        // 原作 d65 恢复为内侧可开，走廊一侧仍要 1 号钥匙。
        s.action([rooms = m_rooms] {
            if (!rooms)
                return;
            auto *doors = rooms->doorSystem();
            auto *door = doors->findDoor("room_5wcorridor", "5W_lifesong");
            if (door && door->interactionState() == 2)
                doors->setInteractionState(door, 0);
        });
        // 原作音效「击打」。
        s.command("shake", {20.0 / 400, 50});
        // 原作配乐 m_危险3 起。
        s.say("如心", "啊！");
        s.cg("黑屏", "覆盖");
        s.narrate("【黑影突然从背后偷袭，将如心打倒在地。】");
        shadowAttack(s, "如心");
        // 原作停配乐，空一拍再开枪。
        s.narrate("");
        // 原作音效「手枪连发」。
        s.cg("白屏", "覆盖");
        s.cg("手枪1", "黑底");
        s.narrate("【千钧一发之际，如心迅速掏出手枪，将所有子弹射向黑影。】");
        s.say("如心", "……");
        s.cg("手枪2", "迅速");
        s.say("如心", "赫！");
        s.command("showCg", {"尸体", "黑底", QJsonObject{{"brightness", 51.0 / 256}}});
        // 原作配乐 m_心跳声 起。
        s.narrate("【只见黑影倒在血泊中，不再动弹。】");
        s.say("如心", "我……我杀了人……");
        s.cg("尸体", "白屏");
        s.narrate("【忽然间，眼前涌现出一道白光，让如心看清了黑影的真相。】");
        s.say("如心", "！");
        s.say("如心", "怎……怎么会……");
        s.say("如心", "黑影的真面目，原来是……");
        s.narrate("【眼前的一幕让如心惊慌失措。】");
        s.cg("黑屏", "覆盖");
        s.say("如心", "咦？");
        s.say("如心", "怎么……尸体……消失了？");
        s.command("clearCg");
        s.say("如心", "……");
        s.say("如心", "咦？这是……");
        s.giveItem("key_8");
        s.giveItem("magnifier");
        s.narrate("【如心在地上发现了一把钥匙和一个放大镜。】");
        s.say("如心", "这……这些是黑影的东西吗？");
    }

    void module_5(StorySequence &s) const
    {
        s.say("如心", "！");
        if (m_world && m_world->hasFact(viaWindow))
            s.narrate("【房间里好像有动静。】");
        s.camera({-28, 18, -17}, {-41, 10, 14}, "room_301");
        s.cg("黑屏", "迅速");
        s.narrate("【如心放眼望去，发现床上有什么东西。】");
        s.cg("黑影生成1", "黑底");
        s.say("如心", "什么？黑……黑影？");
        s.cg("黑影生成2", "白屏");
        s.narrate("【眼前的白光再次涌现，让如心再次看清了黑影的真相。】");
        s.cg("黑屏", "迅速");
        s.say("如心", "啊——！");
        s.narrate("【新的黑影生成了，和胥洋所说的情况完全一致。】");
        // 回忆复用开场底图，按原作惊醒帧乘色，不叠加数字。
        s.command("showCg", {"倪丹", "白屏", QJsonObject{{"mirrorX", true}, {"tint", "#80bfbf"}}});
        s.say("如心", "（当……当初我就是在这张床上，被噩梦惊醒的啊……）");
        s.cg("黑屏", "迅速");
        s.narrate("【一模一样的姿势，让如心确认了黑影的真相。】");
        s.command("showCg", {"黑影攻击", "白屏", QJsonObject{
            {"scale", 0.65}, {"x", -25.05}, {"y", -34}}});
        s.say("如心", "赫！");
        s.narrate("【如心回想起了被黑影袭击的一幕。】");
        s.cg("黑屏", "迅速");
        s.say("如心", "（不……不行，有危险，我得赶紧离开这里……）");
        s.command("clearCg");
        s.say("如心", "（可是，要往哪边跑呢？）");
        s.command("select", {"往正门方向", "往厕所方向"});
    }

    void escape(StorySequence &s, bool window) const
    {
        const QString marker = window ? "window_1" : "9";
        const auto *door = exitDoor(window);
        if (door && door->isLocked()) {
            s.command("unlockDoor", {"room_301", marker});
            s.narrate(window ? "【如心使用“银质小钥匙”打开了窗户。】"
                             : "【如心使用“8号钥匙”解除了门锁。】");
        }
        if (window)
            s.teleport({55, 17.7f, -27.2f}, {85, 14, -27.2f}, "room_303");
        else
            s.teleport({-42, 18.86f, -95}, {-42, 15, -74}, "room_3ncorridor");
        s.command("lockDoor", {"room_301", marker});
        s.command("setDoorState", {"room_301", marker, 2});
        s.narrate(window ? "【如心赶紧把窗门重新锁上。】" : "【如心赶紧把房门重新锁上。】");
        s.say("如心", "（呼……现在应该暂时安全了。）");
        s.say("如心", "（不……不行……这里太可怕了，我得赶紧找到能量源，和胥洋离开这里。）");
    }

    void module_8(StorySequence &s) const
    {
        // 从另一侧发现黑影逃走后，之前封住的出口恢复为可解除的反锁。
        for (bool window : {false, true}) {
            const auto *door = exitDoor(window);
            if (door && door->interactionState() == 2)
                s.command("setDoorState", {"room_301", window ? "window_1" : "9", 3});
        }
        bool north = false;
        if (m_world && m_world->evaluateLeaf("here.room_3ncorridor", &north) && north)
            s.narrate("【门被打开了。】");
        s.say("如心", "！");
        s.command("showPortraits", {QJsonObject{
            {"speaker", "黑影"}, {"image", "黑影2"}, {"mirrorX", true}}});
        s.say("如心", "黑……黑影！");
        // Symbol 509 的“可见”帧是倪丹底图叠 478 表情差分。
        s.command("showPortraits", {QJsonObject{
            {"speaker", "黑影"}, {"image", "倪丹"}, {"overlay", "478"},
            {"mirrorX", true}, {"tint", "#89664d"}}});
        s.say("黑影", "！");
        s.say("如心", "咦？");
        s.command("clearPortraits");
        s.narrate("【黑影似乎更怕如心，还没等如心完全反应过来，就一溜烟跑掉了。】");
    }

    static void module_9(StorySequence &s)
    {
        s.camera({-28, 18, -17}, {-41, 10, 14}, "room_301");
        s.say("如心", "……");
        s.say("如心", "（这里就是当初我惊醒的地方。）");
        s.camera({-12, 18, 16}, {-45, 10, 32}, "room_301");
        s.say("如心", "（但是，现在并没有看到新的黑影……）");
        s.camera({-25, 16, 27}, {-41, 6, 13}, "room_301");
        s.say("如心", "（还是说，在我来到这里之前，黑影已经先行一步离开了？）");
        s.say("如心", "……");
        s.say("如心", "这是……");
        s.say("如心", "啊，果然……");
        s.narrate("【如心摸了摸床单，感受到了床上的余温。】");
    }

    RoomManager *m_rooms;
    const WorldState *m_world;
};
}

std::unique_ptr<StoryPlot> createMeetShadowPlot(RoomManager *rooms, const WorldState *world)
{
    return std::make_unique<MeetShadowPlot>(rooms, world);
}
