#ifndef DEBUGOVERLAYINFO_H
#define DEBUGOVERLAYINFO_H

#include <QList>
#include <QPair>
#include <QString>
#include <functional>

class Camera;
class RoomManager;
class Stage3D;
struct InteractTarget;
struct InventoryItem;
struct Ray;

struct DebugOverlaySnapshot
{
    Stage3D *stage = nullptr;
    Camera *camera = nullptr;
    RoomManager *roomManager = nullptr;
    QString currentRoom;
    QString roomLabelText;
    int hoveredTarget = -1;
    const QList<InventoryItem> *inventory = nullptr;
    int inventoryIndex = -1;
    int inventoryPage = 0;
    std::function<bool(const InteractTarget &, const Ray &, float &)> raycastTarget;
};

QPair<QString, QString> buildDebugOverlayColumns(const DebugOverlaySnapshot &snap);

#endif // DEBUGOVERLAYINFO_H
