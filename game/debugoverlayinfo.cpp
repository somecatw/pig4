#include "inventorywidget.h"
#include "debugoverlayinfo.h"

#include "door.h"
#include "gameui.h"
#include "parallel_render.h"
#include "playercontroller.h"
#include "puzzle.h"
#include "room.h"
#include "roommanager.h"
#include "stage3d.h"
#include "structures.h"
#include "worldstate.h"

#include <QSysInfo>
#include <QTextDocument>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace {

const QList<InteractTarget> &emptyTargets()
{
    static const QList<InteractTarget> empty;
    return empty;
}

QString richTextToPlain(const QString &text)
{
    if (!Qt::mightBeRichText(text))
        return text;
    QTextDocument doc;
    doc.setHtml(text);
    return doc.toPlainText();
}

} // namespace

QPair<QString, QString> buildDebugOverlayColumns(const DebugOverlaySnapshot &snap)
{
    if (snap.camera == nullptr || snap.stage == nullptr)
        return {};

    const Vec3 eye = snap.camera->camInfo.pos;
    const Vec3 feet = {eye.x, eye.y + PlayerController::EyeHeight, eye.z};
    const Vec3 fwd = snap.camera->camInfo.frame.axisZ.normalized();

    constexpr float pi = 3.14159265358979323846f;
    float yaw = std::atan2(-fwd.x, fwd.z) * 180.0f / pi;
    if (yaw < 0.0f)
        yaw += 360.0f;
    const float pitch = std::asin(std::clamp(fwd.y, -1.0f, 1.0f)) * 180.0f / pi;

    QString facing;
    if (yaw >= 315.0f || yaw < 45.0f)       facing = QStringLiteral("south (+Z)");
    else if (yaw < 135.0f)                  facing = QStringLiteral("west (-X)");
    else if (yaw < 225.0f)                  facing = QStringLiteral("north (-Z)");
    else                                    facing = QStringLiteral("east (+X)");

    auto f2 = [](float v) { return QString::number(v, 'f', 2); };
    auto f3 = [](float v) { return QString::number(v, 'f', 3); };

#ifdef NDEBUG
    const QString buildType = QStringLiteral("Release");
#else
    const QString buildType = QStringLiteral("Debug");
#endif
#if defined(_MSC_VER)
    const QString compiler = QStringLiteral("MSVC %1").arg(_MSC_VER);
#elif defined(__clang__)
    const QString compiler = QStringLiteral("Clang %1.%2")
        .arg(__clang_major__).arg(__clang_minor__);
#elif defined(__GNUC__)
    const QString compiler = QStringLiteral("GCC %1.%2")
        .arg(__GNUC__).arg(__GNUC_MINOR__);
#else
    const QString compiler = QStringLiteral("unknown compiler");
#endif

    const double frameMs = snap.stage->avgFrameTime / 1000.0;
    const double renderMs = snap.stage->avgRenderTime / 1000.0;
    const double fps = snap.actualFps;

    QString lookLine = QStringLiteral("Looking at: —");
    QStringList lookDetails;
    const Ray ray = snap.camera->pixelToRay(
        snap.camera->camInfo.width * tileSize / 2,
        snap.camera->camInfo.height * tileSize / 2);
    const QList<InteractTarget> &targets = snap.roomManager != nullptr
        ? snap.roomManager->interactables() : emptyTargets();

    if (snap.hoveredTarget >= 0 && snap.hoveredTarget < targets.size()) {
        const InteractTarget &target = targets[snap.hoveredTarget];

        QString label = snap.stage->interactionPrompt;
        if (label.startsWith(QStringLiteral("[F] ")))
            label.remove(0, 4);
        label = richTextToPlain(label);
        if (label.isEmpty())
            label = target.id;
        lookLine = QStringLiteral("Looking at: ") + label;

        QString kind = QStringLiteral("target");
        QString state;
        if (target.puzzle != nullptr) {
            kind = QStringLiteral("puzzle (") + target.puzzle->kind() + QLatin1Char(')');
            state = target.puzzle->debugStateText();
        } else if (target.door != nullptr) {
            kind = target.door->isWindow() ? QStringLiteral("window")
                                           : QStringLiteral("door");
            switch (target.door->state()) {
            case DoorState::Locked: state = QStringLiteral("Locked"); break;
            case DoorState::Closed: state = QStringLiteral("Closed"); break;
            case DoorState::Open:   state = QStringLiteral("Open");   break;
            }
        } else if (target.sprite != nullptr) {
            kind = QStringLiteral("sprite");
        } else if (target.hotspot != nullptr) {
            kind = QStringLiteral("hotspot");
        }

        QString detail = QStringLiteral("  ") + target.id
                       + QStringLiteral(" · ") + kind;
        if (!state.isEmpty())
            detail += QStringLiteral(" · ") + state;
        if (target.room != nullptr)
            detail += QStringLiteral(" · ") + target.room->def.id;
        lookDetails << detail;

        if (target.door != nullptr && target.door->isLocked())
            lookDetails << QStringLiteral("  lock: ") + target.door->lockDisplayName();

        float dis = 0.0f;
        if (snap.raycastTarget && snap.raycastTarget(target, ray, dis)) {
            const Vec3 hit = ray.point + ray.direction * dis;
            lookDetails << QStringLiteral("  hit %1 / %2 / %3  ·  d=%4")
                .arg(f3(hit.x), f3(hit.y), f3(hit.z), f2(dis));
        }
    } else {
        const SceneRayHit sceneHit = snap.stage->raytest(ray);
        if (!sceneHit.miss()) {
            lookLine = QStringLiteral("Looking at: mesh #%1  tri #%2")
                .arg(sceneHit.actor->meshID).arg(sceneHit.triangleID);
            lookDetails << QStringLiteral("  hit %1 / %2 / %3  ·  d=%4")
                .arg(f3(sceneHit.pos.x), f3(sceneHit.pos.y), f3(sceneHit.pos.z),
                     f2(sceneHit.dis));
        } else {
            const StaticRayHit staticHit = snap.stage->raytestStatic(ray);
            if (staticHit.hit) {
                lookLine = QStringLiteral("Looking at: static geometry");
                lookDetails << QStringLiteral("  hit %1 / %2 / %3  ·  d=%4")
                    .arg(f3(staticHit.pos.x), f3(staticHit.pos.y), f3(staticHit.pos.z),
                         f2(staticHit.dis));
            }
        }
    }

    const int blockX = int(std::floor(feet.x));
    const int blockY = int(std::floor(feet.y));
    const int blockZ = int(std::floor(feet.z));

    QStringList left;
    left << QStringLiteral("pig4  %1  ·  %2  ·  Qt %3")
        .arg(buildType, compiler, QString::fromLatin1(qVersion()));
    left << QStringLiteral("%1 fps  ·  frame %2 ms  ·  render %3 ms%4")
        .arg(QString::number(fps, 'f', 1),
             QString::number(frameMs, 'f', 2),
             QString::number(renderMs, 'f', 2),
#ifdef Q_OS_ANDROID
             QStringLiteral("  ·  cpu %1 ms").arg(snap.mainCpuMs, 0, 'f', 2)
#else
             QString()
#endif
        );
#ifdef Q_OS_ANDROID
    left << snap.adpf;
#endif
    {
        const double clipUs = double(frameStat.frontClipNs) * 1e-3;
        const double projUs = double(frameStat.vertexProjectNs) * 1e-3;
        const double fragUs = double(frameStat.getFragmentsNs) * 1e-3;
        const double binUs = double(frameStat.binningNs) * 1e-3;
        const double tileWallUs = frameStat.parallelRenderNs > frameStat.binningNs
            ? double(frameStat.parallelRenderNs - frameStat.binningNs) * 1e-3
            : 0.0;
        const uint64_t rasterUs = frameStat.rasterUs.load(std::memory_order_relaxed);
        const uint64_t shadeUs = frameStat.shadeUs.load(std::memory_order_relaxed);
        const uint64_t tileCpuUs = rasterUs + shadeUs;
        const int threadCount = taskDispatcher.disp.activeThreads();
        const double invThreads = 1.0 / double(threadCount);

        left << QStringLiteral("Render (%1T): %2 V · %3 T · %4 tile-frags · %5 px")
            .arg(threadCount)
            .arg(frameStat.vcnt)
            .arg(frameStat.tcnt)
            .arg(frameStat.tileFragmentSum)
            .arg(frameStat.pixelIterated.load(std::memory_order_relaxed));
        if(snap.stage->occlusionEnabled()){
            const auto &o = snap.stage->occlusionStats();
            left << QStringLiteral("Occlusion %1 us · %2 occluders · culled %3/%4 meshes (%5 T)")
                .arg(o.elapsedNs / 1000).arg(o.occluders).arg(o.skipped).arg(o.tested).arg(o.trianglesSkipped);
        }
        left << QStringLiteral("Stages (us): clip %1 · proj %2 · frag %3 · bin %4 · tile %5")
            .arg(QString::number(clipUs, 'f', 0),
                 QString::number(projUs, 'f', 0),
                 QString::number(fragUs, 'f', 0),
                 QString::number(binUs, 'f', 0),
                 QString::number(tileWallUs, 'f', 0));
        left << QStringLiteral("Tile CPU sum/avg (us): raster %1/%2 · shade %3/%4 · total %5/%6")
            .arg(rasterUs).arg(QString::number(double(rasterUs) * invThreads, 'f', 0))
            .arg(shadeUs).arg(QString::number(double(shadeUs) * invThreads, 'f', 0))
            .arg(tileCpuUs).arg(QString::number(double(tileCpuUs) * invThreads, 'f', 0));
    }
    left << QString();
    left << QStringLiteral("XYZ: %1 / %2 / %3  (eye)")
        .arg(f2(eye.x), f2(eye.y), f2(eye.z));
    left << QStringLiteral("Feet: %1 / %2 / %3")
        .arg(f2(feet.x), f2(feet.y), f2(feet.z));
    left << QStringLiteral("Block: %1 %2 %3").arg(blockX).arg(blockY).arg(blockZ);
    left << QStringLiteral("Facing: %1  (yaw %2° / pitch %3°)")
        .arg(facing, QString::number(yaw, 'f', 1), QString::number(pitch, 'f', 1));
    left << QStringLiteral("Forward: %1 / %2 / %3")
        .arg(f3(fwd.x), f3(fwd.y), f3(fwd.z));
    left << QString();
    left << lookLine;
    left.append(lookDetails);

    QString roomText = snap.currentRoom.isEmpty()
        ? QStringLiteral("—") : snap.currentRoom;
    if (!snap.roomLabelText.isEmpty())
        roomText += QStringLiteral(" · ") + snap.roomLabelText;

    QString cellText = QStringLiteral("—");
    if (snap.roomManager != nullptr && !snap.currentRoom.isEmpty()) {
        if (Room *room = snap.roomManager->room(snap.currentRoom)) {
            cellText = QStringLiteral("[%1, %2, %3]")
                .arg(room->def.cell[0]).arg(room->def.cell[1])
                .arg(room->def.cell[2]);
            if (room->def.span[0] != 1.0f || room->def.span[1] != 1.0f
                || room->def.span[2] != 1.0f) {
                cellText += QStringLiteral(" span [%1, %2, %3]")
                    .arg(QString::number(room->def.span[0], 'g', 3),
                         QString::number(room->def.span[1], 'g', 3),
                         QString::number(room->def.span[2], 'g', 3));
            }
        }
    }

    const QStringList renderRooms = snap.roomManager != nullptr
        ? snap.roomManager->renderRoomIds() : QStringList();
    const QStringList collisionRooms = snap.roomManager != nullptr
        ? snap.roomManager->collisionRoomIds() : QStringList();

    const int invSize = snap.inventoryCount;
    const QString selected = snap.selectedItem.isEmpty()
        ? QStringLiteral("—") : snap.selectedItem;

    int doorTotal = 0, doorOpen = 0, doorLocked = 0;
    if (snap.roomManager != nullptr) {
        for (Door *door : snap.roomManager->doors()) {
            if (door == nullptr) continue;
            ++doorTotal;
            if (door->isOpen()) ++doorOpen;
            if (door->isLocked()) ++doorLocked;
        }
    }

    const BuildingDef &building = snap.roomManager != nullptr
        ? snap.roomManager->building() : BuildingDef();

    QStringList right;
    right << QStringLiteral("Room: %1").arg(roomText);
    right << QStringLiteral("Cell: %1").arg(cellText);
    right << QStringLiteral("Render: %1 / %2 rooms")
        .arg(renderRooms.size())
        .arg(snap.roomManager != nullptr ? snap.roomManager->rooms().size() : 0);
    right << QStringLiteral("  %1")
        .arg(renderRooms.isEmpty() ? QStringLiteral("—")
                                   : renderRooms.join(QStringLiteral(", ")));
    right << QStringLiteral("Collision: %1 / %2 rooms")
        .arg(collisionRooms.size())
        .arg(snap.roomManager != nullptr ? snap.roomManager->rooms().size() : 0);
    right << QStringLiteral("  %1")
        .arg(collisionRooms.isEmpty() ? QStringLiteral("—")
                                      : collisionRooms.join(QStringLiteral(", ")));
    right << QStringLiteral("Building: %1 rooms · %2 portals · %3 locks · %4 conn · %5 vert")
        .arg(snap.roomManager != nullptr ? snap.roomManager->rooms().size() : 0)
        .arg(building.portals.size()).arg(building.locks.size())
        .arg(building.connections.size())
        .arg(building.verticalLinks.size());
    right << QStringLiteral("Doors: %1 · open %2 · locked %3")
        .arg(doorTotal).arg(doorOpen).arg(doorLocked);
    right << QStringLiteral("Inventory: %1 items · page %2/%3")
        .arg(invSize).arg(snap.inventoryPage + 1).arg(InventoryWidget::PageCount);
    right << QStringLiteral("Selected: %1").arg(selected);
    if (snap.world != nullptr) {
        const QStringList facts = snap.world->sortedFacts();
        const QStringList prefixes = snap.world->resolverPrefixes();
        right << QStringLiteral("World: %1 facts · resolvers %2")
            .arg(facts.size())
            .arg(prefixes.isEmpty() ? QStringLiteral("—")
                                    : prefixes.join(QStringLiteral(", ")));
        QStringList preview;
        for (int i = 0; i < facts.size() && i < 4; ++i) {
            QString fact = facts.at(i);
            if (fact.size() > 28)
                fact = fact.left(27) + QChar(0x2026);
            preview << fact;
        }
        if (facts.size() > 4)
            preview << QStringLiteral("+%1").arg(facts.size() - 4);
        right << QStringLiteral("  %1")
            .arg(preview.isEmpty() ? QStringLiteral("—")
                                   : preview.join(QStringLiteral(", ")));
    }
    right << QString();
    right << QStringLiteral("Viewport: %1x%2 · buffer %3x%4")
        .arg(snap.stage->width()).arg(snap.stage->height())
        .arg(snap.stage->renderSize().width()).arg(snap.stage->renderSize().height());
    right << QStringLiteral("Frame: %1 verts · %2 tris · %3 tile frags")
        .arg(frameStat.vcnt).arg(frameStat.tcnt).arg(frameStat.tileFragmentSum);
    right << QStringLiteral("Pixels: %1")
        .arg(QString::number(frameStat.pixelIterated.load()));
    right << QStringLiteral("BVH: %1 active nodes · meshes %2 · materials %3")
        .arg(snap.stage->staticBVHNodeCount()).arg(snap.stage->runtimeMeshCount())
        .arg(snap.stage->materialCount());
    right << QStringLiteral("Dynamic colliders: %1")
        .arg(snap.stage->dynamicColliderCount());
    right << QString();
    right << QStringLiteral("OS: %1").arg(QSysInfo::prettyProductName());
    right << QStringLiteral("CPU: %1 · Qt %2")
        .arg(QSysInfo::currentCpuArchitecture(), QString::fromLatin1(qVersion()));
    right << QString();
    right << QStringLiteral("F3 debug · WASD move · F interact");
    right << QStringLiteral("Q/E item · drag look · Space jump");

    return {left.join(QLatin1Char('\n')), right.join(QLatin1Char('\n'))};
}
