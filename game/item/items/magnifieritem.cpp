#include "magnifieritem.h"
#include "worldstate.h"

#include <QHash>

namespace {
void searchRoom(const QString &room, const WorldState &world, const ItemViewContext &context)
{
    // _7_Ruby 在逃脱线提前结算四支飞镖，避免黑影给的放大镜再搜出它们。
    static const QHash<QString, QString> darts{
        {"room_billard", "dart_red"}, {"room_5ecorridor", "dart_green"},
        {"room_doc", "dart_blue"}, {"room_6ecorridor", "dart_yellow"}
    };
    QString reward;
    if (!world.hasFact("event.study_cardscan.solved"))
        reward = darts.value(room);

    // _40_FangDaJing 检查取得过研究室的 49 号卡，刷掉卡后仍可搜电池。
    if (room == "room_garden" && world.hasFact("got.loop_keycard"))
        reward = "big_battery";
    else if (room == "room_302" && world.hasFact("event.diary.page.2"))
        reward = "coin";
    else if (room == "room_401" && world.hasFact("event.diary.page.10"))
        reward = "key_4";
    else if (room == "room_conference" && world.hasFact("event.majiang.opened"))
        reward = "shard_red";
    else if (room == "room_lounge" && world.hasFact("event.pool.hidden"))
        reward = "shard_yellow";

    // 投出飞镖、装入电池或放入九巧板后，背包里没有道具也不能再领。
    if (reward.isEmpty() || world.hasFact("got." + reward)) {
        context.showNotice(QStringLiteral("无新发现。"), 2200);
        return;
    }
    context.grantItem(reward);
    context.showNotice(QStringLiteral("得到“%1”。").arg(context.itemName(reward)), 2200);
}
}

ItemRoomAction MagnifierItem::roomAction() const
{
    return {QStringLiteral("搜索房间"), QStringLiteral("搜索房间中……"), 1000, searchRoom};
}
