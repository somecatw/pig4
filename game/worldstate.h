#ifndef WORLDSTATE_H
#define WORLDSTATE_H

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// WorldState：游戏"发生过什么 / 当前是什么"的统一入口。
// - facts：可查询、需要落盘的布尔事实（event.* / got.* / visited.* / flag.*）。
//   事件由总线观察者自动记账；获得道具、访问房间、剧情命令由产生方显式写。
// - resolvers：按前缀现查、不落盘的状态（item. / here. / placed. / floors.），
//   谓词求值时直接询问真正的持有者（机关、背包、房间系统），避免双份真相。
class WorldState
{
public:
    // parts 是叶子按 '.' 拆分后的完整片段（含前缀）。
    using Resolver = std::function<bool(const QStringList &parts)>;

    bool hasFact(const QString &fact) const { return m_facts.contains(fact); }
    void setFact(const QString &fact, bool on = true);
    const QSet<QString> &facts() const { return m_facts; }
    QStringList sortedFacts() const;

    void registerResolver(const QString &prefix, Resolver resolver);
    bool hasResolver(const QString &prefix) const { return m_resolvers.contains(prefix); }
    QStringList resolverPrefixes() const;
    // 叶子求值：前缀命中 resolver 时交给它，否则按 facts 精确查找。
    bool evaluateLeaf(const QString &leaf, bool *value,
                      QString *errorMessage = nullptr) const;

    // 跨剧情的计数和布尔事实一起存档。旧档缺少计数时从零开始。
    int counter(const QString &key) const { return m_counters.value(key).toInt(); }
    void setCounter(const QString &key, int value) { m_counters.insert(key, value); }
    // 原作 Main.xunhuan。新游戏和没有循环记录的存档都从第 66 轮开始。
    static constexpr int FirstLoop = 66;
    int loopCount() const;
    void advanceLoop();

    QJsonObject saveState() const;
    bool restoreState(const QJsonObject &state,
                      QString *errorMessage = nullptr);

private:
    QSet<QString> m_facts;
    QJsonObject m_counters;
    QHash<QString, Resolver> m_resolvers;
};

#endif // WORLDSTATE_H
