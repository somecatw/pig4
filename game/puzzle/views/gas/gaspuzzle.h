#pragma once

#include "puzzle.h"

class Door;

// m15 的两个房间共用一个槽位。空架是唯一会释放毒气的状态。
class GasPuzzle final : public Puzzle
{
public:
    using Puzzle::Puzzle;
    static QImage rackImage(const QString &item);
    void bindEntrances(Door *door, Door *window);
    void syncEntrances() const;
    bool leaking() const { return m_item.isEmpty(); }
    bool holdsItem(const QString &item) const override
    {
        return !leaking() && item == m_item;
    }
    QString promptText(const QString &selected) const override;
    void interact(const QString &selected) override;
    void applyWorldAppearance(MeshActor *) override;
    QJsonObject saveState() const override;
    bool restoreState(const QJsonObject &state, QString *errorMessage) override;

private:
    QString m_item = QStringLiteral("shotgun");
    Door *m_door = nullptr;
    Door *m_window = nullptr;
};
