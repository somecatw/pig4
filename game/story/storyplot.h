#pragma once

#include "storycatalog.h"
#include "mathbase.h"
#include <memory>

class RoomManager;
class WorldState;

// 和 JSON 脚本共用 StoryStep。编排时不修改世界，快进也按顺序执行操作。
class StorySequence
{
public:
    explicit StorySequence(StoryScript &script) : m_script(script) {}
    void say(const QString &speaker, const QString &text);
    void narrate(const QString &text) { say({}, text); }
    void command(const QString &name, QJsonArray args = {});
    void action(std::function<void()> fn);
    using Option = std::pair<QString, std::function<void(StorySequence &)>>;
    void select(std::initializer_list<Option> options);
    void portrait(const QString &speaker, const QString &image);
    void cg(const QString &image, const QString &transition = {});
    void camera(Vec3 eye, Vec3 target, const QString &room = {});
    void teleport(Vec3 eye, Vec3 target, const QString &room = {});
    void giveItem(const QString &id) { command("giveItem", {id}); }

private:
    StoryScript &m_script;
};

class StoryPlot
{
public:
    struct Request {
        QString module;
        QString onceFact; // 空表示可重复。存档沿用 WorldState 的 trigger.*。
    };
    virtual ~StoryPlot() = default;
    virtual QString id() const = 0;
    virtual QStringList events() const { return {}; }
    virtual Request onEvent(const QString &) const { return {}; }
    // 条件可能因背包变化、剧情结束等被复查，不能在这里累计过门次数。
    virtual Request checkRoom(const QString &, const WorldState &) const { return {}; }
    // 步行或翻窗到达后、房间条件复查前调用。读档、剧情传送与切镜不触发。
    virtual Request onPassage(const QString &, const QString &, WorldState &) const { return {}; }
    StoryScript script(const QString &module) const;

protected:
    virtual void compose(const QString &module, StorySequence &steps) const = 0;
};

std::unique_ptr<StoryPlot> createMeetShadowPlot(RoomManager *rooms, const WorldState *world);
std::unique_ptr<StoryPlot> createShadowEndingAPlot(RoomManager *rooms);
std::unique_ptr<StoryPlot> createShadowEndingBPlot(const WorldState *world);
void shadowAttack(StorySequence &s, const QString &speaker);
std::unique_ptr<StoryPlot> createXuYangPlot(WorldState *world);
std::unique_ptr<StoryPlot> createLostPlot(WorldState *world, std::function<void()> resetMap);
std::unique_ptr<StoryPlot> createLoopPlot(RoomManager *rooms, WorldState *world);
std::unique_ptr<StoryPlot> createEscapePlot(RoomManager *rooms, WorldState *world);
std::unique_ptr<StoryPlot> createExplosionPlot(RoomManager *rooms);
std::unique_ptr<StoryPlot> createFallPlot(const WorldState *world);
std::unique_ptr<StoryPlot> createGasPlot(RoomManager *rooms, const WorldState *world);
