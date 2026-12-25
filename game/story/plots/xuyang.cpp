#include "story/storyplot.h"

#include "worldstate.h"
#include <QJsonObject>

namespace {
const QString metXuYang = QStringLiteral("trigger.xuyang_meeting");

class XuYangPlot final : public StoryPlot
{
public:
    explicit XuYangPlot(WorldState *world) : m_world(world) {}
    QString id() const override { return "_13_XuYang"; }

    Request checkRoom(const QString &room, const WorldState &world) const override
    {
        if (room == "room_doc" && world.hasFact("got.key_6") && !world.hasFact(metXuYang))
            return {"module_1", metXuYang};
        if (world.hasFact("event.story._5_MeetShadow:module_4.finished")
            && !world.hasFact("trigger.xuyang_radio"))
            return {"module_3", "trigger.xuyang_radio"};
        if (world.hasFact("got.energy_source") && !world.hasFact("trigger.xuyang_alarm"))
            return {"module_4", "trigger.xuyang_alarm"};
        return {};
    }

    Request onPassage(const QString &from, const QString &to, WorldState &world) const override
    {
        // d88 仅从档案室进入研究室。剧情中的首次过门不触发回访。
        if (from == "room_doc" && to == "room_lab" && world.hasFact(metXuYang)
            && !world.hasFact("got.energy_source"))
            return {"module_2", {}};
        return {};
    }

private:
    void compose(const QString &module, StorySequence &s) const override
    {
        if (module == "module_1") {
            module_1(s);
        } else if (module == "module_2") {
            s.say("如心", "（胥洋正在努力破解炼狱系统，暂时不要打扰他了。）");
            s.say("如心", "（我还是赶紧去一楼，把能量源找出来吧。）");
        } else if (module == "module_3") {
            module_3(s);
        } else if (module == "module_4") {
            // 已拿到粉钻的旧存档可能在返程途中，补播通话时保留当前位置。
            bool inLounge = false;
            if (m_world && m_world->evaluateLeaf("here.room_lounge", &inLounge) && inLounge)
                s.camera({83, 18.86f, 635}, {119, 12, 643}, "room_lounge");
            s.say("如心", "！");
            s.narrate("【系统失去能量源，发出崩溃警报。】");
            s.narrate("【如心赶紧拿出对讲机联系胥洋。】");
            s.say("如心", "胥洋，胥洋，我找到能量源了，但是出现了报警的情况，我好害怕……");
            s.say("胥洋", "不要怕，如心，一切都准备好了。你赶紧带上能量源，回到研究室这里来。");
            s.say("如心", "嗯！好！");
        } else if (module == "module_5") {
            // 原作「报纸1～3」在 600×400 黑底上的位置，第三张水平翻转。
            s.command("showCg", {"报纸1", "迅速", QJsonObject{
                {"x", 92.9}, {"y", 69.95}, {"scale", 0.659}}});
            s.narrate("【知名科学家胥洋前往孤儿院领养孤儿。】");
            s.command("showCg", {"报纸2", "迅速", QJsonObject{
                {"x", 141.9}, {"y", 14.55}, {"scale", 0.67264}}});
            s.narrate("【MCDS公司与CTA研究所合作研发虚拟空间。】");
            s.command("showCg", {"报纸3", "迅速", QJsonObject{
                {"x", 135.9}, {"y", 14.55}, {"scale", 0.67264}, {"mirrorX", true}}});
            s.narrate("【魔方旅馆发生爆炸事故，知名科学家胥洋与一名冷姓女子当场身亡。】");
            s.command("clearCg", {"迅速"});
            const bool known = m_world && m_world->hasFact("flag.known.ruxin");
            s.say(known ? "如心" : "丹", "……");
            s.narrate(known ? "【如心感到一阵胸闷，立马起身离去。】"
                            : "【丹感到一阵胸闷，立马起身离去。】");
            s.teleport({-54.26f, 18.86f, -633}, {-54.26f, 18.86f, -596}, "room_6ncorridor");
        }
    }

    static void module_3(StorySequence &s)
    {
        // 原作音效「电话」。
        s.narrate("【对讲机铃响。】");
        s.say("胥洋", "喂喂？如心，你还好吗？");
        s.say("如心", "胥……胥洋……我……我杀死了黑影……");
        s.say("如心", "而且……我……我发现……原来黑影是……");
        s.say("胥洋", "不要怕，如心，这不是真实的，一切都是炼狱的循环系统搞的鬼。");
        s.say("如心", "循……循环系统？");
        s.say("胥洋", "没错，我已经发现了循环系统，原来在这个炼狱里头，一直存在着两个“你”。");
        s.say("如心", "什么？");
        s.say("胥洋", "一个是你自己，另一个是你的克隆体。");
        s.say("如心", "……");
        s.say("胥洋", "炼狱系统似乎利用了你的童年阴影，也就是你对黑影的恐惧，生成了一个死循环。");
        s.say("胥洋", "让你们互相看不清对方，误认为对方是当年的绑匪，然后互相敌对。");
        s.say("如心", "……");
        s.say("胥洋", "其实，先前在研究室见到你的时候，我已经有所察觉。");
        s.say("胥洋", "感觉你像失了忆似的。对我们之前的事情一无所知。");
        s.say("胥洋", "后来，经过对炼狱空间的分析，我才发现，原来在这之前我所遇到的是你的克隆体，也就是你所说的黑影。");
        s.say("胥洋", "或许在你们眼里，只能互相看见对方的影子，但在我眼里，你们简直是一模一样的存在。");
        s.say("如心", "好……好诡异……");
        s.say("如心", "那……那我们该怎么办？");
        s.say("胥洋", "我原想研究下如何破坏这个循环系统，但时间上不允许我这么做。");
        s.say("胥洋", "所以我们还是按原计划激活出口，尽早离开这里。");
        s.say("如心", "那么，我继续寻找能量源。");
        s.say("胥洋", "为以防万一，尽量避免再和黑影发生正面冲突。");
        s.say("如心", "你的意思是，还会有其他的黑影出现吗？");
        s.say("胥洋", "这是循环系统的设定，一个“你”消失了，就会有一个新的“你”诞生。");
        s.say("胥洋", "诞生的地点就在你最初醒来的地方。");
        s.say("如心", "……");
        s.say("如心", "好可怕……");
        s.say("胥洋", "如心，不要怕，相信我，只要离开这里，整个噩梦就会结束！");
        s.say("如心", "嗯。");
        s.say("如心", "胥洋，我明白了。那么，我继续寻找能量源。");
        s.say("胥洋", "嗯，注意安全，我等你的好消息。");
    }

    void module_1(StorySequence &s) const
    {
        const QString stranger = m_world && m_world->hasFact("flag.known.xuyang")
            ? QStringLiteral("胥洋") : QStringLiteral("???");
        s.camera({222, 18.86f, -630}, {202, 10, -586}, "room_doc");
        s.say("丹", "……");
        s.say("丹", "这散落一地的纸片是……");
        s.cg("纸堆1", "白屏");
        s.cg("纸堆2", "白屏");
        s.cg("纸堆3", "白屏");
        // 原作在最后一张纸堆上盖黑幕，直到亮出纸条都看不到房间。
        s.command("setBackground", {"纸堆3"});
        s.cg("黑屏");
        s.say(stranger, "没错，跟你手上的纸条是一样的。");
        s.say("丹", "！");
        s.command("setBackground", {"黑屏"});
        s.cg("纸条");
        s.narrate("【丹下意识地看了看手中的纸条。】");
        s.say("丹", "……");

        s.camera({226, 18.86f, -615}, {172, 16, -597}, "room_doc");
        s.command("clearBackground");
        s.command("clearCg");
        // 原作黑影元件第 10 帧，胥洋立绘的 RGB 分量各乘 26/256。
        s.command("showPortraits", {QJsonObject{
            {"speaker", stranger}, {"image", "胥洋"}, {"brightness", 26.0 / 256.0}
        }});
        s.say(stranger, "而且，经研究发现，这里的纸片是静态的，会不断增加累积，不会因为系统重启而初始化。");
        s.say("丹", "什……什么？");
        s.say(stranger, "这些纸片或许是关于什么的暗示，但已经不重要了，我们现在要做的是赶紧离开这里。");
        s.say("丹", "等等，这个声音……");
        s.say("丹", "你是……");

        s.command("clearPortraits");
        s.portrait("胥洋", "胥洋");
        s.say("丹", "胥洋？");
        s.action([world = m_world] {
            if (world)
                world->setFact("flag.known.xuyang");
        });
        s.say("胥洋", "嗯，你回来啦。");
        s.narrate("【胥洋，男，30岁，科学家，魔方旅馆的主人。】");
        s.say("丹", "胥洋，真的是你啊？太好了！");
        s.portrait("胥洋", "胥洋_差分坚定");
        s.say("胥洋", "啊？我……我们之前不是才见过面吗？");
        s.say("丹", "啊？");
        s.say("胥洋", "额，你全忘了吗？如心。");
        s.say("丹", "……");
        s.say("丹", "如心……");
        s.narrate("【丹眉头紧锁。】");

        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "如心，你怎么了？");
        s.say("胥洋", "如心？");
        s.say("丹", "不……");
        s.say("丹", "我的名字叫倪丹……不是什么如心……");
        s.say("胥洋", "……");
        s.say("胥洋", "如心，我能理解你内心的痛苦。");
        s.say("胥洋", "你希望能以倪丹的身份获得新生，逃避自己已经死亡的现实。");
        s.say("胥洋", "但是，那只不过是一身伪装而已，相信这点你比我更清楚。");
        s.say("胥洋", "否则的话，你也不必千辛万苦地去寻找小七了。");
        s.say("胥洋", "因为小七，是如心你一生中最重要的人。");
        s.say("丹", "……");
        s.narrate("【如心缴械了，原来她这一身倪丹的伪装，只不过是自欺欺人的把戏而已。】");
        s.say("胥洋", "……");
        s.say("胥洋", "如心，你还好吗？");
        s.say("胥洋", "如心？");

        s.action([world = m_world] {
            if (world)
                world->setFact("flag.known.ruxin");
        });
        s.say("如心", "……");
        s.say("如心", "没错，胥洋，你说得对，我一直在欺骗自己，一直在逃避……");
        s.say("如心", "可是，我没有办法，我不想死，我还有妹妹，还有许多未完成的心愿……");
        s.narrate("【如心倒在胥洋的肩上，哭了起来。】");
        s.say("胥洋", "如心，放心吧，还有我在呢，我一定会帮你的。");
        s.say("胥洋", "我发誓，我一定想办法帮你，包括让你重生。");
        s.say("如心", "重……重生？");

        s.cg("拥抱1");
        s.say("胥洋", "没错，相信我，我是个科学家，总会有办法的。");
        s.say("如心", "真……真的吗！");
        s.narrate("【虽然听起来像天方夜谭，但如心宁愿相信胥洋的承诺，这是她目前唯一可以依赖的港湾。】");
        s.command("clearCg");
        s.say("如心", "那……现在我们应该怎么做？");
        s.portrait("胥洋", "胥洋_差分坚定");
        s.say("胥洋", "……");
        s.say("胥洋", "如心……难道你真的失忆了？");
        s.say("如心", "失忆？什么意思？");
        s.portrait("胥洋", "胥洋_差分闭眼");
        s.say("胥洋", "……算了，也罢。");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "如心，现在我们要做的，就是想办法赶紧离开这里。");
        s.say("如心", "离开这里?");
        s.say("胥洋", "你不想去掉这身别扭的伪装，迎回真正的自己吗？");
        s.say("胥洋", "而且，只有离开这里，我们才有走向重生的希望。");
        s.say("如心", "嗯，我明白了。");
        s.say("胥洋", "那就好，跟我来。");

        s.command("clearPortraits");
        s.cg("黑屏", "迅速");
        // 原作 crossTheDoor(88) 会实际改变所在房间，过场结束后玩家留在研究室。
        s.teleport({133, 18.86f, -596.5f}, {102, 15, -626}, "room_lab");
        s.command("clearCg");
        s.narrate("【如心跟着胥洋来到了研究室。】");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "看，我正在努力破解炼狱系统。");
        s.say("如心", "炼狱系统？");
        s.say("胥洋", "没错，我们正处在一个炼狱之中。");
        s.say("如心", "啊？这里不是魔方旅馆吗？");
        s.say("胥洋", "是魔方旅馆，但只是模拟的。");
        s.say("如心", "什么？");
        s.say("胥洋", "炼狱系统根据你生前的记忆和潜意识，在这里营造出一个炼狱空间。");
        s.say("如心", "……");
        s.say("胥洋", "之所以得出这个结论，是因为我对这个系统进行了研究。");
        s.say("胥洋", "看，这个研究室实际上就是整个炼狱系统的控制中心。");
        s.say("如心", "啊……");
        s.say("胥洋", "经过之前的破译，我已经发现了炼狱系统的秘密所在。");
        s.say("胥洋", "它实际上就是一个虚拟空间，和我们研究的HSBD系统大同小异。");
        s.say("如心", "真的？");
        s.narrate("【如心有点难以置信。】");
        s.say("胥洋", "哈，没想到死后的世界也存在着虚拟空间，看来真相已经离我们不远了。");
        s.say("如心", "什么真相？");
        s.say("胥洋", "啊，扯远了，我们现在要做的是……");
        s.say("胥洋", "将空间程序破解，打开空间隧道，也就是空间的出口，然后我们就可以离开这里了。");
        s.say("如心", "真的？");
        s.say("胥洋", "但目前我们遇到两个难题。");
        s.say("如心", "什么难题？");
        s.say("胥洋", "一是要赶在定时炸弹爆炸前，将空间出口的程序找到并调出。二是要找到能量源，将其作为激活空间出口的能量。");
        s.say("如心", "啊！");

        s.cg("炸弹");
        s.narrate("【如心放眼望去，发现了门边的定时炸弹。】");
        s.camera({101, 18.86f, -596}, {53, 15, -594}, "room_lab");
        s.command("clearCg");
        s.command("resetCamera");
        s.say("如心", "时……时间已经不多了啊。");
        s.portrait("胥洋", "胥洋");
        s.say("胥洋", "是啊，我曾经想过去停掉它，但这风险太大了。");
        s.say("胥洋", "不过请你放心，我会赶在爆炸之前，将出口调出。");
        s.say("如心", "可……可是，时间太紧了啊……");
        s.say("如心", "要不这样，你告诉我能量源在哪，我去找来。");
        s.say("胥洋", "不，你还是留在这里吧，你不是说有个奇怪的黑影吗？还是留在这里，比较安全。");
        s.say("如心", "我不怕，只要能离开这可怕的地方，即使让我上刀山下火海，我也不怕。");
        s.narrate("【强烈的信念似乎让如心战胜了对黑影的恐惧。】");
        s.say("胥洋", "……");
        s.say("胥洋", "嗯，好吧，你一定要注意安全，不然的话，我们会前功尽弃。");
        s.say("胥洋", "对了，我刚开了个保险柜，里面找到一些东西，你一定要带上。");

        s.giveItem("revolver");
        s.say("胥洋", "手枪的子弹我已经装填好了，一共6发，都在这保险柜里。");
        s.say("胥洋", "还有这个，若有事，直接用对讲机与我联络。");
        s.giveItem("walkie_talkie");
        s.say("如心", "好。");
        s.say("胥洋", "至于能量源，经过破译，发现它的坐标在一楼某处。");
        s.say("如心", "好的，我会尽快把能量源找出来。");
        s.say("胥洋", "嗯，如心，注意安全。我等你的好消息。");
        s.command("clearPortraits");
    }

    WorldState *m_world;
};
} // namespace

std::unique_ptr<StoryPlot> createXuYangPlot(WorldState *world)
{
    return std::make_unique<XuYangPlot>(world);
}
