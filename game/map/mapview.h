#ifndef MAPVIEW_H
#define MAPVIEW_H

#include "overlayui.h"
#include "mapdocument.h"

class Camera;
class MapCanvas;
class MapState;
class QLabel;
class QToolButton;
class RoomManager;

// 楼层平面图。只做地图本身：房间地板、内部墙线、门、楼梯/电梯和玩家箭头。
// 旗帜、房间预览、任务文本等外围 UI 暂不实现。
class MapView : public OverlayContent
{
    Q_OBJECT
public:
    MapView(RoomManager *roomManager, Camera *camera,
            const MapState *state, QWidget *parent = nullptr);

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    bool hidesSidebar() const override { return true; }
    bool blocksSidebar() const override { return true; }

private:
    void changeFloor(int delta);
    void updateFloorControls();
    void rebuildMap();

    RoomManager *m_roomManager = nullptr;
    Camera *m_camera = nullptr;
    const MapState *m_state = nullptr;
    MapDocument m_document;
    MapCanvas *m_canvas = nullptr;
    QLabel *m_floorLabel = nullptr;
    QToolButton *m_upButton = nullptr;
    QToolButton *m_downButton = nullptr;
    int m_floorIndex = 0;
};

#endif // MAPVIEW_H
