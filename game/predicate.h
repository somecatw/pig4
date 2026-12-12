#ifndef PREDICATE_H
#define PREDICATE_H

#include <QJsonValue>
#include <QString>

class WorldState;

// 结构化条件求值：{"all":[...]} / {"any":[...]} / {"not":...}，叶子是字符串。
// 叶子交给 WorldState：命中 resolver 前缀就现查，否则按 facts 精确查找。
namespace Predicate
{
struct Result
{
    bool ok = true;       // false 表示结构或求值错误
    bool value = false;
    QString detail;       // ok=false: 错误信息；否则第一个不满足的原因
};

Result evaluate(const QJsonValue &node, const WorldState &world);
}

#endif // PREDICATE_H
