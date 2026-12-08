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
struct Ray;

struct DebugOverlaySnapshot
{
    Stage3D *stage = nullptr;
    Camera *camera = nullptr;
    RoomManager *roomManager = nullptr;
    QString currentRoom;
    QString roomLabelText;
    int hoveredTarget = -1;
    int inventoryCount = 0;
    int inventoryIndex = -1;
    int inventoryPage = 0;
    QString selectedItem;
    std::function<bool(const InteractTarget &, const Ray &, float &)> raycastTarget;
};

QPair<QString, QString> buildDebugOverlayColumns(const DebugOverlaySnapshot &snap);

#endif // DEBUGOVERLAYINFO_H
