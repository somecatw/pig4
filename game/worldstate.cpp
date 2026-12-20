#include "worldstate.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonValue>
#include <climits>

#include <algorithm>
#include <utility>

void WorldState::setFact(const QString &fact, bool on)
{
    if (fact.isEmpty()) {
        qWarning() << "WorldState: empty fact name";
        return;
    }
    if (on)
        m_facts.insert(fact);
    else
        m_facts.remove(fact);
}

QStringList WorldState::sortedFacts() const
{
    QStringList facts(m_facts.begin(), m_facts.end());
    std::sort(facts.begin(), facts.end());
    return facts;
}

void WorldState::registerResolver(const QString &prefix, Resolver resolver)
{
    if (prefix.isEmpty() || !resolver) {
        qWarning() << "WorldState: invalid resolver" << prefix;
        return;
    }
    if (m_resolvers.contains(prefix)) {
        qWarning() << "WorldState: duplicate resolver prefix" << prefix;
        return;
    }
    m_resolvers.insert(prefix, std::move(resolver));
}

QStringList WorldState::resolverPrefixes() const
{
    QStringList prefixes = m_resolvers.keys();
    std::sort(prefixes.begin(), prefixes.end());
    return prefixes;
}

bool WorldState::evaluateLeaf(const QString &leaf, bool *value,
                              QString *errorMessage) const
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    if (value == nullptr) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("no output");
        return false;
    }
    if (leaf.isEmpty()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("empty predicate leaf");
        return false;
    }

    const QStringList parts = leaf.split(QLatin1Char('.'));
    const QString &prefix = parts.first();
    const auto it = m_resolvers.constFind(prefix);
    if (it != m_resolvers.constEnd()) {
        *value = it.value()(parts);
        return true;
    }

    // 没有注册前缀的叶子一律当作 facts 精确查找（flag.* / event.* / ...）。
    *value = m_facts.contains(leaf);
    return true;
}

int WorldState::loopCount() const
{
    return qMax(FirstLoop, counter(QStringLiteral("loop.count")));
}

void WorldState::advanceLoop()
{
    const int current = loopCount();
    if (current < INT_MAX)
        setCounter(QStringLiteral("loop.count"), current + 1);
}

QJsonObject WorldState::saveState() const
{
    QJsonArray facts;
    for (const QString &fact : sortedFacts())
        facts.append(fact);

    QJsonObject state;
    state.insert(QStringLiteral("facts"), facts);
    if (!m_counters.isEmpty())
        state.insert(QStringLiteral("counters"), m_counters);
    return state;
}

bool WorldState::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    m_facts.clear();
    m_counters = state.value(QStringLiteral("counters")).toObject();
    const QJsonValue factsValue = state.value(QStringLiteral("facts"));
    if (factsValue.isUndefined() || factsValue.isNull())
        return true;
    if (!factsValue.isArray()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("world.facts 不是数组");
        return false;
    }
    for (const QJsonValue &value : factsValue.toArray()) {
        if (!value.isString()) {
            qWarning() << "WorldState: skip non-string fact entry";
            continue;
        }
        const QString fact = value.toString();
        if (!fact.isEmpty())
            m_facts.insert(fact);
    }
    return true;
}
