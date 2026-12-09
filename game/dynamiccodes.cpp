#include "dynamiccodes.h"

#include <QJsonValue>
#include <QRegularExpression>

DynamicCodeRegistry::DynamicCodeRegistry(QObject *parent)
    : QObject(parent)
{
}

void DynamicCodeRegistry::clear()
{
    if (m_codes.isEmpty())
        return;
    m_codes.clear();
    emit codesChanged();
}

bool DynamicCodeRegistry::hasCode(const QString &id) const
{
    return m_codes.contains(id);
}

QString DynamicCodeRegistry::code(const QString &id, const QString &fallback) const
{
    const auto it = m_codes.constFind(id);
    if (it != m_codes.constEnd() && !it.value().isEmpty())
        return it.value();
    return fallback;
}

void DynamicCodeRegistry::setCode(const QString &id, const QString &value)
{
    if (id.isEmpty() || m_codes.value(id) == value)
        return;
    m_codes.insert(id, value);
    emit codesChanged();
}

QString DynamicCodeRegistry::resolveText(const QString &text) const
{
    if (!text.contains(QStringLiteral("{{code:")))
        return text;

    static const QRegularExpression re(QStringLiteral("\\{\\{code:([^}]+)\\}\\}"));
    QString result;
    int lastPos = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        result.append(text.mid(lastPos, m.capturedStart() - lastPos));
        const QString id = m.captured(1).trimmed();
        result.append(code(id, m.captured(0)));
        lastPos = m.capturedEnd();
    }
    result.append(text.mid(lastPos));
    return result;
}

QJsonObject DynamicCodeRegistry::saveState() const
{
    QJsonObject obj;
    for (auto it = m_codes.constBegin(); it != m_codes.constEnd(); ++it)
        obj.insert(it.key(), it.value());
    return obj;
}

void DynamicCodeRegistry::restoreState(const QJsonObject &state)
{
    if (state.isEmpty())
        return;
    for (auto it = state.constBegin(); it != state.constEnd(); ++it) {
        if (it.value().isString() && !it.key().isEmpty())
            m_codes.insert(it.key(), it.value().toString());
    }
    emit codesChanged();
}
