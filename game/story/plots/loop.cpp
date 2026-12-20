#include "story/storyplot.h"

#include "saveslot.h"
#include "roommanager.h"
#include "worldstate.h"

namespace {
const QString active = QStringLiteral("flag.loop.active");

void labFire(StorySequence &s)
{
    s.cg("白屏", "迅速");
    for (const auto &door : {QJsonArray{"room_6ncorridor", "6N_lab"}, QJsonArray{"room_lab", "lab_doc"}}) {
        s.command("setDoorState", {door.at(0), door.at(1), 0});
        s.command("setDoorState", {door.at(0), door.at(1), 14});
    }
    s.cg("着火", "迅速");
}

class LostPlot final : public StoryPlot
{
public:
    LostPlot(WorldState *world, std::function<void()> resetMap)
        : m_world(world), m_resetMap(std::move(resetMap)) {}
    QString id() const override { return "_6_End1"; }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module == "module_1") {
            module_1(s);
            // 用进入这段剧情前的跨档成绩判断。首次达成迷失时还没有本次记录。
            if (SaveSlotStore::hasEnding("lost") && SaveSlotStore::hasEnding("awakening")
                && SaveSlotStore::hasEnding("escape")) {
                s.narrate("【暗线已被激活，是否继续游戏？】");
                s.select({
                    {"提交成绩", [this](StorySequence &branch) { module_2(branch); }},
                    {"继续游戏", [this](StorySequence &branch) { module_3(branch); }}
                });
            } else {
                module_2(s);
            }
        } else if (module == "module_2") {
            module_2(s);
        }
    }

    static void module_1(StorySequence &s)
    {
        s.say("丹", "！");
        s.camera({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.portrait("黑影", "黑影1");
        s.say("黑影", "……");
        s.say("丹", "别……别过来……");
        s.cg("黑屏", "迅速");
        s.say("丹", "怎……怎么回事？");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.command("clearCg", {"迅速"});
        s.say("丹", "赫！");
        s.cg("炸弹", "白屏");
        s.narrate("【丹开门的过程，牵动了门边炸弹的引线，炸弹开始了倒计时。】");
        s.narrate("【“五”】");
        s.narrate("【“四”】");
        s.narrate("【“三”】");
        s.narrate("【“二”】");
        s.narrate("【“一”】");
        s.say("丹", "不！不要！");
        s.narrate("【“零”】");
        labFire(s);
        s.narrate("【黑影躲避不及，瞬间被大火吞噬了。】");
        s.say("丹", "啊！起火了！救命！");
        s.narrate("【这时，门被打开了。】");
        s.portrait("胥洋", "胥洋着火");
        s.say("胥洋", "快！往这边逃！");
        s.narrate("【只见一个男人舍命冲进火场，身体已被大火团团包围。】");
        s.say("丹", "！");
        s.say("胥洋", "还愣什么啊！快逃啊！");
        s.command("clearItems");
        s.command("clearPortraits");
        s.cg("黑屏", "迅速");
        s.narrate("【体力不支的丹晕了过去。】");
        s.narrate("……");
        s.say("???", "请注意，研究室遭到破坏，需要修复，系统将在一分钟后重启。");
        s.narrate("……");
        s.say("???", "请注意，系统将在三十秒后重启……");
        s.narrate("……");
        s.say("???", "请注意，系统将在五秒后重启……");
        s.narrate("……");
        s.narrate("【不知过了多久……】");
        s.teleport({210, 18.86f, -621}, {226, 17, -589}, "room_doc");
        s.cg("档案室");
        s.cg("黑屏");
        s.say("丹", "唔……这是哪里……");
        s.command("clearCg");
        s.say("丹", "……");
        s.say("丹", "这里是……");
        s.camera({226, 18.86f, -615}, {172, 16, -597}, "room_doc");
        s.say("丹", "……");
        s.say("丹", "啊！我的东西……");
        s.narrate("【丹发现身上的物品都不见了。】");
        s.say("丹", "难道是……之前爆炸……逃得太匆忙……东西……都弄丢了吗……");
        s.say("丹", "唔……记不清楚了……");
        s.say("丹", "咦？这是……");
        s.cg("纸条");
        s.narrate("【写有“2044年4月4日”字样的纸片掉在了地上。】");
        s.say("丹", "……");
        s.say("丹", "这个笔迹，怎么越看越眼熟……");
        s.narrate("【丹找来了纸笔，将纸条上的文字手抄了一遍。】");
        s.say("丹", "！");
        s.say("丹", "怎……怎么会……");
        s.cg("纸条2");
        s.say("丹", "为什么……我的笔迹……会和纸条上的一模一样？");
        s.narrate("【而且……】");
        s.cg("纸堆1", "白屏");
        s.cg("纸堆2", "白屏");
        s.cg("纸堆3", "白屏");
        s.cg("黑屏");
        s.narrate("【周遭的一切似乎印证了一个可怕的事实。】");
        s.say("丹", "……");
        s.say("丹", "难……难道说……这就是……");
        // Symbol 1784 前两镜一起推近背景和人物，第三镜只留眼部特写。
        QJsonObject dream{{"overlay", "梦境死神"}, {"matrix", QJsonArray{1, 0, 0, 1, 163, 48}}};
        s.command("showCg", {"梦境走廊", "", dream});
        s.narrate("【回忆梦境。】");
        s.say("???", "不要再逃避了……");
        dream.insert("scale", 2.5);
        dream.insert("x", -424);
        dream.insert("y", -180.5);
        s.command("showCg", {"梦境走廊", "白屏", dream});
        s.say("???", "执念只会让你重复犯错……");
        s.command("showCg", {"梦境死神", "白屏", QJsonObject{
            {"scale", 8}, {"x", -654.75}, {"y", -466.6}}});
        s.say("???", "而且是不断地重复……");
        s.say("丹", "不———————————————————————！");
        s.cg("循环结局", "白屏");
        s.say("丹", "不……不可能……那只是一场梦而已，不是真的，绝不是真的！");
        s.narrate("【丹否定了自己之前的想法。】");
        s.cg("绑匪");
        s.narrate("【回忆。】");
        s.say("???", "哼哼哼哼哼……");
        s.say("???", "听着，你们一家人，永远都逃不出我的手掌心！");
        s.say("???", "呀哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈……");
        s.command("clearCg");
        s.narrate("【冷静下来的丹，似乎找到了答案。】");
        s.cg("愤怒1");
        s.say("丹", "2044年4月4日，十年前的绑架案……那个黑影……");
        s.say("丹", "没错，一定是他，那个绑匪，他没死，至今仍不肯放过我们。");
        s.say("丹", "他纠结同伙，抓了小七，布局了这一切……");
        s.say("丹", "可恶……欺人太甚，实在欺人太甚！");
        s.cg("愤怒2", "白屏");
        s.say("丹", "为了小七，也为了当年的血债，我不会束手就擒的！");
        s.say("丹", "黑影，现在是你血债血还的时候了！");
        s.cg("档案室门");
        s.narrate("【丹起身往门外走去。】");
        s.narrate("【此刻，她充满杀气，仿佛变了一个人……】");
        s.narrate("【她决定直面黑影，为了小七，为了复仇，她不惜拼上性命。】");
        s.narrate("【解开了反锁的门。】");
        s.cg("黑屏");
    }

    void module_2(StorySequence &s) const
    {
        s.narrate("“迷失结局” 达成！");
        s.action([world = m_world] {
            if (world && world->hasFact("trigger.end1_lab_trigger"))
                world->setFact("ending.lost");
        });
        s.command("showCast");
    }

    void module_3(StorySequence &s) const
    {
        // 原作 _6_End1.setValue(3)。暗线仍在当前轮，直到 _17_AnXian 第 9 段才加一。
        s.action([world = m_world, resetMap = m_resetMap] {
            if (world)
                world->setFact(active);
            if (resetMap)
                resetMap();
        });
        // 恢复房间时直接重置门状态，普通开锁操作会被火灾状态 14 拦截。
        s.command("setDoorState", {"room_doc", "doc_6E", 1});        // d93/94
        s.command("setDoorState", {"room_6ncorridor", "6N_lab", 0}); // d79/80
        s.command("setDoorState", {"room_6ncorridor", "6N_lab", 12});
        s.command("setDoorState", {"room_lab", "lab_doc", 1});        // d87/88
        // m38 得到正确方位即可解开。已经提前解出的密码器不能再把门锁死。
        if (!m_world || !m_world->hasFact("event.puzzle_billard_lock.solved"))
            s.command("setDoorState", {"room_billard", "billard_5E", 0}); // d73/74
        s.command("setDoorState", {"room_5wcorridor", "5W_billard", 1}); // d71/72
        s.teleport({248, 18.86f, -676}, {171, 16, -685}, "room_6ecorridor");
        s.command("clearCg", {"迅速"});
    }

    WorldState *m_world;
    std::function<void()> m_resetMap;
};

class LoopPlot final : public StoryPlot
{
public:
    LoopPlot(RoomManager *rooms, WorldState *world) : m_rooms(rooms), m_world(world) {}
    QString id() const override { return "_17_AnXian"; }
    QStringList events() const override { return {"puzzle_deathsong.solved"}; }

    Request onEvent(const QString &event) const override
    {
        if (event == "puzzle_deathsong.solved" && m_world)
            return checkRoom("room_deathsong", *m_world);
        return {};
    }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (!world.hasFact(active))
            return {};
        if (room == "room_lab" && world.hasFact("trigger.loop.napoleon"))
            return {"module_7", "trigger.loop.final"};
        if (room == "room_lab")
            return {"module_1", "trigger.loop.lab"};
        if (room == "room_deathsong" && world.hasFact("flag.loop.with_xuyang")
            && world.hasFact("event.puzzle_deathsong.solved"))
            return {"module_2", "trigger.loop.ruyi"};
        if (room == "room_billard" && world.hasFact("trigger.loop.ruyi"))
            return {"module_4", "trigger.loop.billard"};
        if (room == "room_5wcorridor" && world.hasFact("trigger.loop.billard"))
            return {"module_5", "trigger.loop.fight"};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (!m_world)
            return;
        if (module == "module_1")
            module_1(s);
        else if (module == "module_2") {
            // 原作 jump 连播两段，中间不交还控制权，也不产生中途存档。
            module_2(s);
            module_3(s);
        } else if (module == "module_3")
            module_3(s);
        else if (module == "module_4")
            module_4(s);
        else if (module == "module_5")
            module_5(s);
        else if (module == "module_6")
            module_6(s);
        else if (module == "module_7")
            module_7(s);
        else if (module == "module_8")
            module_8(s);
        else if (module == "module_9")
            module_9(s);
    }

    static void workbench(StorySequence &s)
    {
        // Symbol 1884 第 76 帧，桌上的枪是独立元件 439。
        s.command("showCg", {"胥洋昏迷", "", QJsonObject{
            {"overlay", "../images/revolver"}, {"brightnessOverlay", 0.80078125},
            {"matrix", QJsonArray{-0.538666, -0.201385, -0.201370, 0.538574, 466.1, 7.5}}}});
    }

    void module_1(StorySequence &s) const
    {
        s.say("丹", "咦？");
        s.say("丹", "之前这里……不是刚经历了火灾吗？");
        s.narrate("【丹惊讶的发现，刚经历了一场大火的研究室居然恢复了原貌。】");
        s.narrate("【而且……】");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.cg("炸弹");
        s.narrate("【似乎门边的炸弹，也恢复了原样……】");
        s.say("丹", "……");
        s.command("clearCg");
        s.camera({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.say("丹", "这到底是……怎么回事？");
        s.say("丹", "……");
        s.say("丹", "咦？！");
        workbench(s);
        s.say("丹", "胥洋？！");
        s.action([world = m_world] { world->setFact("flag.known.xuyang"); });
        s.say("胥洋", "……");
        s.say("胥洋", "唔……");
        s.command("clearCg");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "啊……头好疼……");
        s.say("丹", "胥洋！真的是你胥洋！你怎么会在这里？");
        s.say("胥洋", "啊……我有点想不起来了……");
        s.say("胥洋", "哦，对了，你是谁？我们认识？");
        s.say("丹", "我……");
        s.say("胥洋", "感觉好像在哪见过你……");
        s.say("胥洋", "啊，那个，你见过一个叫冷如心的女孩吗？扎着两条长长的辫子。");
        s.say("丹", "……");
        s.say("丹", "我不知道……");
        s.say("胥洋", "……");
        s.say("胥洋", "我觉得，其实你就是如心吧……");
        s.say("丹", "！");
        s.narrate("【胥洋的回答让丹感到意外。】");
        s.say("胥洋", "虽然外表不同，但是你的声音并没有什么改变……");
        s.say("胥洋", "在我所认识的女孩当中，拥有这种独特可爱的嗓音的人只有一个，那就是你——如心。");
        s.say("丹", "……");
        s.say("丹", "胥洋……");
        s.say("丹", "……");
        s.cg("拥抱3");
        s.action([world = m_world] { world->setFact("flag.known.ruxin"); });
        s.say("如心", "是的，胥洋，我就是如心。");
        s.say("如心", "原以为，我已经改头换面，获得了新生……难道这一切……只是一场梦而已吗？");
        s.say("如心", "我不甘心……我真的不甘心就这样死去……");
        s.command("clearCg");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "放心吧，如心。不管是生也好，死也罢，我都会一直陪在你身边。");
        s.say("胥洋", "现在重要的是，我们必须离开这里。");
        s.say("如心", "话说这里……到底是什么地方？");
        s.say("胥洋", "没猜错的话，应该是一个虚拟空间。");
        s.say("如心", "虚拟空间？！");
        s.say("胥洋", "不错，只有虚拟空间技术，才有可能将你改头换面，变成别人的样子。");
        s.say("如心", "……");
        s.say("如心", "你的意思是，我们被某种力量，带入了这个空间？");
        s.say("胥洋", "极有可能。");
        s.say("如心", "那么，我妹妹如意，会不会也被卷了进来？");
        s.say("胥洋", "……");
        s.say("胥洋", "抱歉，具体我也不是很清楚……");
        s.say("如心", "难道，这一切，真的是绑匪的阴谋？");
        s.portrait("胥洋", "胥洋_差分坚定");
        s.say("胥洋", "什么阴谋？");
        s.narrate("【如心把在魔方旅馆冒险的一段经历告诉了胥洋。】");
        s.say("胥洋", "……");
        s.portrait("胥洋", "胥洋_差分闭眼");
        s.say("胥洋", "黑影……绑匪……");
        s.say("胥洋", "还有这个基于魔方旅馆所构建的虚拟空间……");
        s.cg("死界死神");
        s.narrate("【胥洋的回忆。】");
        s.say("布莉萝", "炼狱是基于如心的潜意识所建。");
        s.say("布莉萝", "你所要做的是劝服如心，并且帮助她打开绿门，来到她的遗像前。");
        s.say("布莉萝", "但这风险很大，假如失败了，你也会和如心一样，陷入永无止境的循环之中。");
        s.cg("黑屏");
        s.say("胥洋", "……");
        s.say("胥洋", "（我想起来了……）");
        s.say("胥洋", "（可是，让如心去面对自己的遗像，这样会不会太残酷了呢？）");
        s.say("胥洋", "（而且折腾了这么久还没成功，证明这种简单粗暴的做法在如心身上起不了作用。）");
        s.say("胥洋", "（或许……相比死亡的现实，如心宁可活在这炼狱的虚幻中……）");
        s.say("胥洋", "（可恶，这该死的炼狱规则，难道就没有一个变通的做法吗……）");
        s.say("胥洋", "（对了，假如之前的猜测没错，炼狱确实是虚拟空间的话……）");
        s.command("clearCg");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "让我先在这里的电脑上研究一下吧，说不定能发现点什么。");
        s.say("如心", "嗯，好的。");
        s.command("clearPortraits");
        s.narrate("【胥洋开始在电脑上研究。】");
        s.narrate("……");
        s.say("胥洋", "果然没错，这里确实是一个虚拟空间！");
        s.say("如心", "虚……虚拟空间？！");
        s.say("如心", "那……那我们该怎么办？");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "这里是虚拟空间的话，我们可以利用空间隧道逃出去。");
        s.say("如心", "啊，就跟胥洋你研究的虚拟空间一样。");
        s.say("胥洋", "没错，不过这需要一些时间。");
        s.narrate("【砰！】");
        s.portrait("胥洋", "胥洋_差分坚定");
        s.say("如心", "啊！怎么会有枪声？会不会是如意……");
        s.say("胥洋", "走，我陪你一起看看去！");
        s.command("clearPortraits");
        s.teleport({188, 18.86f, -596}, {222, 16, -649}, "room_doc");
        s.action([world = m_world] { world->setFact("flag.loop.with_xuyang"); });
    }

    static void module_2(StorySequence &s)
    {
        s.say("如心", "……");
        s.say("如心", "胥洋，你有没有闻到一股什么味道。");
        s.portrait("胥洋", "胥洋_差分震惊");
        s.say("胥洋", "好像是血腥味……不好！");
        s.command("clearPortraits");
        s.camera({556.3f, 18.86f, -227}, {556.3f, 15, -253}, "room_deathsong");
        // 第 77 帧是镜像的洗手间和独立的如意剪影，矩阵抵消底图的水平翻转。
        s.command("showCg", {"死亡之歌洗手间", "迅速", QJsonObject{
            {"mirrorX", true}, {"overlay", "如意尸体"},
            {"matrix", QJsonArray{-0.844788, -0.039902, -0.039902, 0.844788, 536.2, 203.45}}}});
        s.say("如心", "！");
        s.cg("黑屏", "迅速");
        // 元件 1859 本身还带有 (-75.05, -219.65) 的位图偏移。
        s.command("showCg", {"如意之死", "白屏", QJsonObject{{"x", -214.05}, {"y", -766.55}}});
        s.command("showCg", {"如意之死", "白屏", QJsonObject{{"x", -114.05}, {"y", -465.55}}});
        s.command("showCg", {"如意之死", "白屏", QJsonObject{{"x", -75.05}, {"y", -219.65}}});
        s.cg("黑屏", "迅速");
        s.say("如心", "小……小七——！");
        s.cg("如意之死4");
        s.say("如心", "小七，我是姐姐啊！你醒醒！醒醒啊！");
        s.narrate("【可是，任凭如心如何努力，小七始终是无动于衷。】");
        s.camera({556.3f, 18.86f, -261}, {554, 12, -292}, "room_deathsong");
        s.command("clearCg");
        s.narrate("……");
        s.narrate("……\n……");
        s.narrate("……\n……\n……");
        s.say("如心", "……");
        s.say("如心", "这，一定是黑影干的……");
        s.say("如心", "黑影……我绝对，饶不了你！");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "如心，我理解你的心情，但再难过下去也无济于事。");
        s.say("胥洋", "我们现在要做就是离开这里。");
        s.say("胥洋", "只有离开这里，我们才能确定如意的生死。");
        s.say("如心", "你的意思是，如意没死？");
        s.say("胥洋", "毕竟这里是虚拟空间。");
        s.say("胥洋", "退一万步说，假如如意真的不幸遇难，我也会想办法让她复活的。");
        s.say("如心", "真有那种办法吗？");
        s.say("胥洋", "如心，请相信我，好吗？");
        s.say("如心", "……");
        s.say("如心", "嗯。");
        s.cg("黑屏");
    }

    void module_3(StorySequence &s) const
    {
        s.narrate("【安置好如意的尸体后，胥洋和如心回到了研究室。】");
        s.teleport({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.command("clearCg");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "看来我们得抓紧时间了。");
        s.say("如心", "怎么了？胥洋。");
        s.say("胥洋", "你看那边。");
        s.command("clearPortraits");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.cg("炸弹");
        s.say("胥洋", "那边有个定时炸弹，似乎在告诉我们，时间不多了。");
        s.say("如心", "赫！");
        s.command("clearCg");
        s.say("如心", "难道……不能拆掉么？");
        s.portrait("胥洋", "胥洋_差分闭眼");
        s.say("胥洋", "不能拆除，只能通过修改系统，终止这个炸弹的程序。");
        s.say("胥洋", "但终止这个程序需要冒极大的风险。目前来看，只有不到百分之十的几率可以成功。");
        s.say("如心", "……");
        s.say("如心", "万一失败的话……");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "不过没关系，时间还有，我们完全可以赶在炸弹爆炸之前，把空间隧道激活。");
        s.say("胥洋", "哦，对了，要启动空间隧道，还需要有能量源的支持。");
        s.say("胥洋", "如心，你在这留守，我去找能量源。");
        s.say("如心", "……");
        s.say("如心", "不，胥洋，时间紧，你留守，我去找。");
        s.portrait("胥洋", "胥洋_差分震惊");
        s.say("胥洋", "不行，你一个人找我不放心，要不我们一起去吧。");
        s.say("如心", "不，胥洋，我没事。这里还有许多事情需要你亲自操办，请你一定要让我去找。");
        s.say("胥洋", "可是外面不是有危险吗？你一个女孩子……");
        s.say("如心", "放心吧，我一路走过来了，路熟。");
        s.say("如心", "若遇到危险，我会躲开的。");
        s.say("如心", "关键是，现在时间紧迫，必须当机立断，不能再磨蹭下去了。");
        s.portrait("胥洋", "胥洋_差分闭眼");
        s.say("胥洋", "……");
        s.say("胥洋", "好吧，既然你这么坚持的话，请千万注意安全。");
        s.say("如心", "放心，我会的。");
        s.say("如心", "只是……这个能量源具体在哪？");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "从系统显示上看，能量源似乎在一楼，你可以去那边找找看。");
        s.say("如心", "好的，那我走了。");
        s.say("胥洋", "嗯，如心，早去早回，千万别意气用事。");
        s.command("clearPortraits");
        s.action([world = m_world] { world->setFact("flag.loop.with_xuyang", false); });
        s.camera({129, 18.86f, -596}, {153, 16, -596}, "room_lab");
        s.teleport({188, 18.86f, -596}, {222, 16, -649}, "room_doc");
        s.cg("黑屏");
        s.say("如心", "（抱歉，胥洋，让我现在心平气和，我实在做不到。）");
        s.say("如心", "（假如下次再给我遇到黑影，我不会再去逃避。）");
        s.cg("愤怒2");
        s.say("如心", "（我必须拿出勇气，让它血债血偿。）");
        s.command("clearCg");
    }

    static void module_4(StorySequence &s)
    {
        s.say("如心", "！");
        s.camera({715, 18.86f, -160}, {715, 16, -82}, "room_billard");
        s.portrait("黑影", "黑影1");
        s.say("如心", "黑……黑影！");
        s.say("如心", "好哇，我正要找你算账！");
        s.narrate("【如心猛地向黑影扑去。】");
        s.say("如心", "……");
        s.command("clearPortraits");
        s.cg("黑屏", "迅速");
        s.narrate("【黑影像受惊了的兔子，转身就跑。】");
        s.narrate("【黑影打开了门，逃了出去。】");
        s.command("clearCg");
        s.narrate("【随后，黑影把门反锁了。】");
        // d71/72 从五西可以直接解除反锁，娱乐室这边仍需钥匙。d65/66 同时打开。
        s.command("setDoorState", {"room_5wcorridor", "5W_billard", 0});
        s.command("setDoorState", {"room_5wcorridor", "5W_billard", 3});
        s.command("setDoorState", {"room_5wcorridor", "5W_lifesong", 1});
        s.say("如心", "……");
        s.say("如心", "居然逃跑了，可恶！");
        s.say("如心", "不过，看来我得想办法把这道门解开才行。");
    }

    void module_5(StorySequence &s) const
    {
        s.say("如心", "……");
        s.camera({718, 18.86f, -22}, {756, 16, 28}, "room_5wcorridor");
        s.say("如心", "……");
        s.camera({721, 18.86f, -16}, {712, 17, 49}, "room_5wcorridor");
        s.say("如心", "怎么，又回到这个走廊了吗？");
        s.narrate("【咚。】");
        s.action([rooms = m_rooms] {
            if (!rooms)
                return;
            if (auto *door = rooms->doorSystem()->findDoor("room_5wcorridor", "5F_elevator")) {
                door->restoreState(DoorState::Open, 1);
                door->openTemporarily(5.0f);
            }
        });
        s.narrate("【电梯门打开了。】");
        s.say("如心", "谁？");
        s.camera({733, 18.86f, 19}, {708, 17, 19}, "room_5wcorridor");
        s.portrait("黑影", "黑影1");
        s.say("如心", "！");
        s.command("shake", {20.0 / 400, 50});
        s.cg("黑屏", "迅速");
        s.say("如心", "哈啊！");
        s.say("如心", "看我掐死你！");
        s.command("showCg", {"走廊打斗4", "", QJsonObject{{"y", -563}}});
        s.narrate("【如心死死地掐住了黑影的脖子。】");
        s.say("黑影", "……");
        s.command("showCg", {"走廊打斗4", "", QJsonObject{{"y", -50}}});
        s.say("如心", "受死吧！");
        s.say("如心", "……");
        s.command("showCg", {"走廊打斗6", "迅速", QJsonObject{{"y", -51}}});
        s.say("如心", "咦？");
        s.command("showCg", {"走廊打斗4", "白屏", QJsonObject{{"y", -563}}});
        s.command("showCg", {"走廊打斗1", "白屏", QJsonObject{{"y", -563}}});
        s.command("showCg", {"走廊打斗3", "白屏", QJsonObject{{"y", -50}}});
        s.command("showCg", {"走廊打斗6", "白屏", QJsonObject{{"y", -51}}});
        s.cg("黑屏", "迅速");
        s.narrate("【忽然间，如心似乎走神了。】");
        s.say("如心", "……");
        s.command("clearCg");
        s.command("shake", {20.0 / 400, 50});
        s.say("如心", "啊！");
        s.narrate("【黑影趁如心不备，踹开如心夺路而逃。】");
        s.camera({714, 18.86f, -19}, {665, 17, -23}, "room_5wcorridor");
        s.say("如心", "站住！别跑！");
        s.narrate("【黑影逃进了“生命之歌”。】");
        s.narrate("【随后，黑影把门反锁了。】");
        // d65/66 的反锁方向与生命之歌原有的 directRoom 一致。
        s.command("setDoorState", {"room_5wcorridor", "5W_lifesong", 0});
        s.say("如心", "……");
        s.say("如心", "又一次逃跑了，实在是太可恶了！");
        s.say("如心", "可是，我刚才……到底是怎么了？");
    }

    static void module_6(StorySequence &s)
    {
        s.command("showCg", {"拿破仑", "", QJsonObject{{"y", -93}, {"brightness", 0.7109375}}});
        s.say("如心", "啊……这不是战神拿破仑吗……");
        s.say("如心", "……");
        s.say("如心", "或许，我应该去找些武器……");
        s.say("如心", "对了！");
        workbench(s);
        s.say("如心", "胥洋的工作台上，不就有一把手枪吗。");
        s.command("clearCg");
        s.say("如心", "要是有枪的话……");
    }

    void module_7(StorySequence &s) const
    {
        s.camera({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.say("如心", "胥洋……");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "如心，你回来啦，没事吧？");
        s.say("如心", "嗯，没事……");
        s.say("如心", "那个，事情进展十分顺利，相信很快就能找到能量源了。");
        s.say("如心", "我想……");
        s.say("胥洋", "那就好，如心，你先在这歇歇，我去档案室查点资料。");
        s.command("clearPortraits");
        s.narrate("【还没等如心说完，胥洋就匆匆离开了。】");
        s.cg("黑屏");
        s.say("如心", "……");
        s.say("如心", "（胥洋很忙啊，我还是自己找手枪吧。）");
        s.cg("工作台");
        s.narrate("【如心搜索着胥洋的工作台。】");
        s.cg("黑屏");
        s.say("如心", "找到了！可是……");
        s.command("showCg", {"../images/revolver", "", QJsonObject{{"x", 197.95}, {"y", 116}}});
        s.say("如心", "这好像是一把没装子弹的枪……");
        s.cg("黑屏");
        s.narrate("【开门声。】");
        s.say("如心", "是胥洋回来了吗？");
        s.command("clearCg");
        s.say("如心", "咦？");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.portrait("黑影", "黑影1");
        s.say("如心", "！");
        s.say("如心", "黑……黑影！");
        s.say("如心", "你是怎么进来的……");
        s.say("如心", "啊！不好了……");
        s.cg("炸弹");
        s.narrate("【黑影开门的时候，牵动了炸弹的引线。】");
        s.narrate("【炸弹开始了倒计时。】");
        s.say("如心", "……");
        s.say("如心", "完了……");
        s.say("如心", "一切都完了……");
        s.say("如心", "然而这一切，怎么那样地似曾相似……");
        s.say("如心", "难道说……");

        // 原作“真面目”两帧复用死界底图。第一帧倪丹和表情在镜像黑影上方。
        const QJsonArray dan{1, 0, 0, 1, 166, 27};
        const QJsonArray layers{
            QJsonObject{{"overlay", "../chara/黑影2"}, {"matrix", QJsonArray{-1, 0, 0, 1, 372.45, 11.95}}},
            QJsonObject{{"overlay", "../chara/倪丹"}, {"matrix", dan}},
            QJsonObject{{"overlay", "../chara/478"}, {"matrix", dan}}
        };
        s.command("showCg", {"死界", "白屏", QJsonObject{{"layers", layers}}});
        s.say("如心", "这就是……");
        s.command("showCg", {"死界", "白屏", QJsonObject{
            {"overlay", "../chara/黑影2"}, {"matrix", QJsonArray{-1, 0, 0, 1, 524.45, 11}}}});
        s.say("如心", "小布所说的……");
        s.command("showCg", {"梦境走廊", "白屏", QJsonObject{
            {"overlay", "梦境死神"}, {"matrix", QJsonArray{1, 0, 0, 1, 163, 48}},
            {"scale", 2.5}, {"x", -424}, {"y", -180.5}}});
        s.say("布莉萝", "循环炼狱。");
        labFire(s);
        s.narrate("【炸弹爆炸，引燃了整个房间。】");
        s.narrate("【呆若木鸡的如心躲避不及，瞬间被大火吞噬。】");
        s.select({
            {"提交成绩", [this](StorySequence &branch) { module_8(branch); }},
            {"继续游戏", [this](StorySequence &branch) { module_9(branch); }}
        });
    }

    void module_8(StorySequence &s) const
    {
        s.narrate("“循环结局”达成！");
        s.action([world = m_world] {
            if (world->hasFact("trigger.loop.final"))
                world->setFact("ending.loop");
        });
        s.command("showCast");
    }

    void module_9(StorySequence &s) const
    {
        const int current = m_world->loopCount();
        s.cg("黑屏");
        s.narrate(QStringLiteral("【如心死亡，系统重启，第 %1 轮循环结束。】").arg(current));
        s.command("clearItems");
        s.narrate("……");
        s.narrate("……\n……");
        s.narrate("……\n……\n……");
        s.narrate(QStringLiteral("【如心重生，进入梦境，第 %1 轮循环开始。】").arg(qint64(current) + 1));
        s.narrate("……");
        s.narrate("唔……");
        s.narrate("这里是哪，我怎么会在这里……");
        s.narrate("之前的记忆……");
        s.narrate("唔，头好痛啊……");
        s.narrate("什么都记不得了……");
        s.narrate("……");
        s.narrate("墙上好像有张照片……");
        s.narrate("这是……");
        s.narrate("咦？");
        s.narrate("！！");
        s.narrate("……");
        s.narrate("冷如心，女，2054年4月16日卒，终年18岁。");
        s.narrate("事到如今……");
        s.narrate("如心，你还不肯面对现实吗？");
        s.narrate("墙上的照片正是属于你的遗照，在事实面前，你还要选择逃避吗？");
        s.narrate("小……小布？");
        s.narrate("不……不要……");
        s.action([world = m_world] {
            if (world->hasFact("trigger.loop.final"))
                world->setFact("flag.loop.restart");
        });
    }

    RoomManager *m_rooms;
    WorldState *m_world;
};
} // namespace

std::unique_ptr<StoryPlot> createLostPlot(WorldState *world, std::function<void()> resetMap)
{
    return std::make_unique<LostPlot>(world, std::move(resetMap));
}

std::unique_ptr<StoryPlot> createLoopPlot(RoomManager *rooms, WorldState *world)
{
    return std::make_unique<LoopPlot>(rooms, world);
}
