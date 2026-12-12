#ifndef MINIMAPWIDGET_H
#define MINIMAPWIDGET_H

#include "mapdocument.h"
#include "mathbase.h"

#include <QWidget>

class Camera;
class MapState;
class RoomManager;

// 侧边栏顶部常驻小地图：玩家居中、固定朝向（不旋转）、固定比例。
class MiniMapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MiniMapWidget(QWidget *parent = nullptr);

    void bind(RoomManager *roomManager, Camera *camera, const MapState *state);
    void refresh();

protected:
    void paintEvent(QPaintEvent *evt) override;

private:
    void rebuild();

    static constexpr qreal kFixedScale = 80.0;

    RoomManager *m_roomManager = nullptr;
    Camera *m_camera = nullptr;
    const MapState *m_state = nullptr;
    MapDocument m_document;

    bool m_hasLastCamera = false;
    Vec3 m_lastPos{0.0f, 0.0f, 0.0f};
    Vec3 m_lastDir{0.0f, 0.0f, 0.0f};
    int m_lastFloorIndex = -1;
    bool m_lastRotated = false;
};

#endif // MINIMAPWIDGET_H
