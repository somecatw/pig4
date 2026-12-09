#ifndef DYNAMICCODES_H
#define DYNAMICCODES_H

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

// 动态随机密码注册表：只负责按 codeId 存放、共享查询、模板替换和存档持久化。
// 具体密码的生成逻辑由各 Puzzle 覆写 generateRandomPassword() 在 C++ 中完成。
class DynamicCodeRegistry : public QObject
{
    Q_OBJECT
public:
    explicit DynamicCodeRegistry(QObject *parent = nullptr);

    void clear();

    bool hasCode(const QString &id) const;
    QString code(const QString &id, const QString &fallback = QString()) const;
    void setCode(const QString &id, const QString &value);

    // 将文本中的 "{{code:<id>}}" 占位符替换为对应动态密码。
    QString resolveText(const QString &text) const;

    QJsonObject saveState() const;
    void restoreState(const QJsonObject &state);

signals:
    void codesChanged();

private:
    QHash<QString, QString> m_codes;
};

#endif // DYNAMICCODES_H
