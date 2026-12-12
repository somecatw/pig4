#include "buildingmanifest.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDebug>
#include <algorithm>

BuildingDef BuildingManifest::load(const QString &path)
{
    BuildingDef def;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "building manifest not found:" << path;
        return def;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "building manifest parse error:" << path << err.errorString();
        return def;
    }

    const QJsonObject root = doc.object();
    def.building = root.value("building").toString();
    def.scale = float(root.value("scale").toDouble(28.0));
    def.flipX = root.value("flipX").toBool(true);
    def.floorOffsetY = float(root.value("floorOffsetY").toDouble(-2.3328));
    def.anchorRoom = root.value("anchorRoom").toString();

    const QJsonArray rooms = root.value("rooms").toArray();
    for (const QJsonValue &v : rooms) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        RoomDef room;
        room.id = o.value("id").toString();
        room.label = o.value("label").toString();
        room.scene = o.value("scene").toString();
        room.markers = o.value("markers").toString();
        const QJsonArray cell = o.value("cell").toArray();
        if (cell.size() == 3) {
            room.cell[0] = cell[0].toInt();
            room.cell[1] = cell[1].toInt();
            room.cell[2] = cell[2].toInt();
        }
        const QJsonArray span = o.value("span").toArray();
        if (span.size() == 3) {
            for (int i = 0; i < 3; ++i)
                room.span[i] = std::max(0.01f, float(span[i].toDouble(1.0)));
        }
        room.yaw = float(o.value("yaw").toDouble(0.0));
        if (room.id.isEmpty() || room.scene.isEmpty()) {
            qWarning() << "building manifest: room missing id/scene, skipped";
            continue;
        }
        def.rooms.push_back(room);
    }

    const QJsonArray verticalLinks = root.value("verticalLinks").toArray();
    for (const QJsonValue &v : verticalLinks) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        VerticalLinkDef link;
        link.lower = o.value("lower").toString();
        link.upper = o.value("upper").toString();
        link.enableEvent = o.value("enableEvent").toString();
        link.disableEvent = o.value("disableEvent").toString();
        if (!link.lower.isEmpty() && !link.upper.isEmpty())
            def.verticalLinks.push_back(link);
        else
            qWarning() << "building manifest: verticalLink missing lower/upper, skipped";
    }

    const QJsonArray portals = root.value("portals").toArray();
    for (const QJsonValue &v : portals) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        PortalDef portal;
        portal.id = o.value("id").toString();
        portal.fromRoom = o.value("from").toString();
        portal.marker = o.value("marker").toString();
        portal.toRoom = o.value("to").toString();
        portal.kind = o.value("kind").toString();

        auto readVec3 = [](const QJsonValue &value, float out[3]) -> bool {
            const QJsonArray a = value.toArray();
            if (a.size() != 3) return false;
            for (int i = 0; i < 3; ++i) out[i] = float(a[i].toDouble());
            return true;
        };
        auto readEnd = [&](const QJsonValue &value, PortalEnd &end) -> bool {
            const QJsonObject o = value.toObject();
            end.valid = readVec3(o.value("pos"), end.pos)
                     && readVec3(o.value("lookAt"), end.lookAt);
            return end.valid;
        };

        const QJsonObject ends = o.value("ends").toObject();
        for (auto it = ends.constBegin(); it != ends.constEnd(); ++it) {
            PortalEnd end;
            if (readEnd(it.value(), end))
                portal.ends.insert(it.key(), end);
            else
                qWarning() << "building manifest: portal end needs pos/lookAt"
                           << portal.id << it.key();
        }

        // 兼容旧的单侧 enter：只给 to 侧一个落点。
        const QJsonObject enter = o.value("enter").toObject();
        if (portal.ends.isEmpty() && !enter.isEmpty()) {
            PortalEnd end;
            if (readEnd(enter, end))
                portal.ends.insert(portal.toRoom, end);
            else
                qWarning() << "building manifest: portal enter needs pos/lookAt" << portal.id;
        }

        if (!portal.fromRoom.isEmpty() && !portal.toRoom.isEmpty())
            def.portals.push_back(portal);
    }

    const QJsonArray locks = root.value("locks").toArray();
    for (const QJsonValue &v : locks) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        LockDef lock;
        lock.room = o.value("room").toString();
        lock.marker = o.value("marker").toString();
        lock.type = o.value("type").toString();
        lock.id = o.value("id").toString();
        lock.label = o.value("label").toString();
        lock.directRoom = o.value("directRoom").toString();
        lock.oneWayRoom = o.value("oneWayRoom").toString();
        if (!lock.room.isEmpty() && !lock.marker.isEmpty() && !lock.type.isEmpty())
            def.locks.push_back(lock);
        else
            qWarning() << "building manifest: lock missing room/marker/type, skipped";
    }

    const QJsonArray doorStates = root.value("doorStates").toArray();
    for (const QJsonValue &v : doorStates) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        DoorStateDef state;
        state.room = o.value("room").toString();
        state.marker = o.value("marker").toString();
        state.state = o.value("state").toInt(-1);
        state.prompt = o.value("prompt").toString();
        state.notice = o.value("notice").toString();
        state.action = o.value("action").toString(QStringLiteral("none"));
        if (!state.room.isEmpty() && !state.marker.isEmpty()
            && state.state >= 0) {
            def.doorStates.push_back(state);
        } else {
            qWarning() << "building manifest: doorState missing room/marker/state, skipped";
        }
    }

    const QJsonArray connections = root.value("connections").toArray();
    for (const QJsonValue &v : connections) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        ConnectionDef connection;
        connection.event = o.value("event").toString();
        connection.room = o.value("room").toString();
        connection.marker = o.value("marker").toString();
        connection.action = o.value("action").toString();
        if (!connection.event.isEmpty() && !connection.room.isEmpty()
            && !connection.marker.isEmpty() && !connection.action.isEmpty())
            def.connections.push_back(connection);
        else
            qWarning() << "building manifest: connection missing field, skipped";
    }

    const QJsonArray storyTriggers = root.value("storyTriggers").toArray();
    for (const QJsonValue &v : storyTriggers) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        StoryTriggerDef trigger;
        trigger.id = o.value("id").toString();
        trigger.event = o.value("event").toString();
        trigger.story = o.value("story").toString();
        trigger.room = o.value("room").toString();
        trigger.once = o.value("once").toBool(true);
        trigger.when = o.value("when");
        if (!trigger.event.isEmpty() && !trigger.story.isEmpty())
            def.storyTriggers.push_back(trigger);
        else
            qWarning() << "building manifest: storyTrigger missing event/story, skipped";
    }

    const QJsonArray interactions = root.value("interactions").toArray();
    for (const QJsonValue &v : interactions) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        InteractionDef interaction;
        interaction.room = o.value("room").toString();
        interaction.marker = o.value("marker").toString();
        interaction.prompt = o.value("prompt").toString();
        interaction.notice = o.value("notice").toString();
        interaction.story = o.value("story").toString();
        if (!interaction.room.isEmpty() && !interaction.marker.isEmpty())
            def.interactions.push_back(interaction);
        else
            qWarning() << "building manifest: interaction missing room/marker, skipped";
    }

    const QJsonArray clocks = root.value("clocks").toArray();
    for (const QJsonValue &v : clocks) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        ClockDef clock;
        clock.room = o.value("room").toString();
        clock.marker = o.value("marker").toString();
        clock.hour = o.value("hour").toInt(12);
        clock.minute = o.value("minute").toInt(0);
        clock.prompt = o.value("prompt").toString();
        clock.notice = o.value("notice").toString();
        if (!clock.room.isEmpty() && !clock.marker.isEmpty())
            def.clocks.push_back(clock);
        else
            qWarning() << "building manifest: clock missing room/marker, skipped";
    }

    const QJsonArray textSprites = root.value("textSprites").toArray();
    for (const QJsonValue &v : textSprites) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        TextSpriteDef sprite;
        sprite.room = o.value("room").toString();
        sprite.marker = o.value("marker").toString();
        sprite.text = o.value("text").toString();
        sprite.fontFamily = o.value("font").toString(QStringLiteral("Consolas"));
        sprite.pixelSize = o.value("pixelSize").toInt(44);
        if (o.value("color").isString())
            sprite.color = QColor(o.value("color").toString());
        if (o.value("background").isString())
            sprite.background = QColor(o.value("background").toString());
        sprite.width = o.value("width").toInt(1024);
        sprite.height = o.value("height").toInt(256);
        sprite.rotate = o.value("rotate").toInt(0);
        sprite.interactive = o.value("interactive").toBool(false);
        sprite.prompt = o.value("prompt").toString();
        sprite.notice = o.value("notice").toString();
        if (!sprite.room.isEmpty() && !sprite.marker.isEmpty() && !sprite.text.isEmpty())
            def.textSprites.push_back(sprite);
        else
            qWarning() << "building manifest: textSprite missing room/marker/text, skipped";
    }

    const QJsonArray pickups = root.value("pickups").toArray();
    for (const QJsonValue &v : pickups) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        PickupDef pickup;
        pickup.room = o.value("room").toString();
        pickup.marker = o.value("marker").toString();
        pickup.item = o.value("item").toString();
        if (!pickup.room.isEmpty() && !pickup.marker.isEmpty() && !pickup.item.isEmpty())
            def.pickups.push_back(pickup);
        else
            qWarning() << "building manifest: pickup missing room/marker/item, skipped";
    }

    const QJsonArray blockers = root.value("blockers").toArray();
    for (const QJsonValue &v : blockers) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        BlockerDef blocker;
        blocker.room = o.value("room").toString();
        blocker.marker = o.value("marker").toString();
        if (o.value("color").isString())
            blocker.color = QColor(o.value("color").toString());
        blocker.depth = float(o.value("depth").toDouble(0.0));
        if (!blocker.room.isEmpty() && !blocker.marker.isEmpty())
            def.blockers.push_back(blocker);
        else
            qWarning() << "building manifest: blocker missing room/marker, skipped";
    }

    const QJsonObject floorRotation = root.value("floorRotation").toObject();
    if (!floorRotation.isEmpty()) {
        def.floorRotation.turnEvent = floorRotation.value("turnEvent").toString();
        def.floorRotation.resetEvent = floorRotation.value("resetEvent").toString();
        for (const QJsonValue &value : floorRotation.value("floors").toArray())
            def.floorRotation.floors.push_back(value.toInt());
        if (!def.floorRotation.isValid())
            qWarning() << "building manifest: floorRotation incomplete, ignored";
    }

    const QJsonObject elevator = root.value("elevator").toObject();
    if (!elevator.isEmpty()) {
        for (const QJsonValue &value : elevator.value("disableEvents").toArray())
            def.elevator.disableEvents.push_back(value.toString());
        for (const QJsonValue &value : elevator.value("enableEvents").toArray())
            def.elevator.enableEvents.push_back(value.toString());
        def.elevator.disabledNotice = elevator.value("disabledNotice").toString(
            def.elevator.disabledNotice);
    }

    const QJsonArray puzzles = root.value("puzzles").toArray();
    for (const QJsonValue &v : puzzles) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        PuzzleDef puzzle;
        puzzle.room = o.value("room").toString();
        puzzle.marker = o.value("marker").toString();
        puzzle.kind = o.value("kind").toString(QStringLiteral("keypad"));
        const QJsonArray spriteSize = o.value("spriteSize").toArray();
        if (spriteSize.size() == 2) {
            for (int i = 0; i < 2; ++i)
                puzzle.spriteSize[i] = float(spriteSize[i].toDouble(0.0));
        }
        const QJsonArray spriteOffset = o.value("spriteOffset").toArray();
        if (spriteOffset.size() == 3) {
            for (int i = 0; i < 3; ++i)
                puzzle.spriteOffset[i] = float(spriteOffset[i].toDouble(0.0));
        }
        puzzle.config = o;
        if (!puzzle.room.isEmpty() && !puzzle.marker.isEmpty())
            def.puzzles.push_back(puzzle);
        else
            qWarning() << "building manifest: puzzle missing room/marker, skipped";
    }

    return def;
}

QString roomDisplayLabel(const RoomDef &def)
{
    if (!def.label.isEmpty())
        return def.label;

    QString digits;
    for (QChar c : def.id) {
        if (c.isDigit())
            digits += c;
    }
    if (digits.isEmpty())
        return def.id;

    const int floor = digits.at(0).digitValue();
    static const QStringList floorNames = {
        QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
        QStringLiteral("四"), QStringLiteral("五")
    };
    const QString floorName = (floor >= 1 && floor <= floorNames.size())
        ? floorNames.at(floor - 1) : QString::number(floor);
    return floorName + QStringLiteral("楼·") + digits + QStringLiteral("房");
}
