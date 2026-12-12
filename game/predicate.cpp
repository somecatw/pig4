#include "predicate.h"
#include "worldstate.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace {

QString displayNode(const QJsonValue &node)
{
    if (node.isString())
        return node.toString();
    if (node.isBool())
        return node.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (node.isObject())
        return QString::fromUtf8(QJsonDocument(node.toObject()).toJson(QJsonDocument::Compact));
    if (node.isArray())
        return QString::fromUtf8(QJsonDocument(node.toArray()).toJson(QJsonDocument::Compact));
    return QStringLiteral("<invalid>");
}

Predicate::Result errorResult(const QString &text)
{
    Predicate::Result result;
    result.ok = false;
    result.detail = text;
    return result;
}

Predicate::Result evaluateObject(const QJsonObject &object, const WorldState &world)
{
    const QStringList keys = object.keys();
    if (keys.size() != 1) {
        return errorResult(QStringLiteral("predicate object needs exactly one of all/any/not: ")
                           + displayNode(QJsonValue(object)));
    }
    const QString &key = keys.first();
    const QJsonValue child = object.value(key);

    if (key == QStringLiteral("not")) {
        const Predicate::Result inner = Predicate::evaluate(child, world);
        if (!inner.ok)
            return inner;
        Predicate::Result result;
        result.ok = true;
        result.value = !inner.value;
        if (!result.value)
            result.detail = QStringLiteral("expected not: ") + displayNode(child);
        return result;
    }

    if (key != QStringLiteral("all") && key != QStringLiteral("any"))
        return errorResult(QStringLiteral("unknown predicate node: ") + key);

    if (!child.isArray())
        return errorResult(QStringLiteral("predicate '") + key + QStringLiteral("' needs an array"));

    const QJsonArray children = child.toArray();
    QString firstUnmet;
    if (key == QStringLiteral("all")) {
        for (const QJsonValue &value : children) {
            const Predicate::Result result = Predicate::evaluate(value, world);
            if (!result.ok)
                return result;
            if (!result.value) {
                if (firstUnmet.isEmpty())
                    firstUnmet = result.detail;
                Predicate::Result unmet;
                unmet.ok = true;
                unmet.value = false;
                unmet.detail = firstUnmet;
                return unmet;
            }
        }
        Predicate::Result result;
        result.ok = true;
        result.value = true;
        return result;
    }

    for (const QJsonValue &value : children) {
        const Predicate::Result result = Predicate::evaluate(value, world);
        if (!result.ok)
            return result;
        if (result.value) {
            Predicate::Result matched;
            matched.ok = true;
            matched.value = true;
            return matched;
        }
        if (firstUnmet.isEmpty())
            firstUnmet = result.detail;
    }

    Predicate::Result unmet;
    unmet.ok = true;
    unmet.value = false;
    unmet.detail = firstUnmet.isEmpty()
        ? QStringLiteral("any (empty)") : firstUnmet;
    return unmet;
}

} // namespace

namespace Predicate
{

Result evaluate(const QJsonValue &node, const WorldState &world)
{
    Result result;
    result.ok = true;

    if (node.isUndefined() || node.isNull()) {
        result.value = true;
        return result;
    }
    if (node.isBool()) {
        result.value = node.toBool();
        if (!result.value)
            result.detail = displayNode(node);
        return result;
    }
    if (node.isString()) {
        bool value = false;
        QString leafError;
        if (!world.evaluateLeaf(node.toString(), &value, &leafError)) {
            result.ok = false;
            result.detail = leafError;
            return result;
        }
        result.value = value;
        if (!value)
            result.detail = node.toString();
        return result;
    }
    if (node.isObject())
        return evaluateObject(node.toObject(), world);

    result.ok = false;
    result.detail = QStringLiteral("predicate must be string/object/bool: ")
        + displayNode(node);
    return result;
}

} // namespace Predicate
