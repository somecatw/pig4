#include "gameobject.h"
#include "assetmanager.h"
#include "render.h"
#include <QDebug>

GameObject::GameObject(QObject *parent)
    : QObject{parent}, transform()
{}

void MeshActor::setScale(float s){
    modified = true;
    this->scale = s;
}

void GameObject::updatePosition(const Transform &t){}

void GameObject::submitForRender(){}

bool GameObject::culledBy(const Frustum &frustum){ return false; }

void GameObject::translate(const Vec3 &v){
    modified = true;
    transform = transform * Transform::translate(v);
}

void GameObject::localTranslate(const Vec3 &v){
    modified = true;
    transform = Transform::translate(v) * transform;
}

void GameObject::moveToLocalPos(const Vec3 &v){
    modified = true;
    transform.translation = v;
}
void GameObject::setTransform(const Transform &t){
    modified = true;
    transform = t;
}
const Transform &GameObject::getTransform()const{
    return transform;
}

void GameObject::rotateAroundAxis(const Vec3 &v, float rad){
    modified = true;
    Vec3 tmp = transform.translation;
    transform = transform * Transform::rotateAroundAxis(v, rad);
    transform.translation = tmp;
}
Transform GameObject::getGlobalTransform()const{
    GameObject *f = parent();
    if(f == nullptr) return Transform();
    return transform * f->getGlobalTransform();
}

GameObject *GameObject::parent() const{
    return dynamic_cast<GameObject*>(QObject::parent());
}

QList<GameObject*> GameObject::children() const{
    QList<GameObject*> ret;
    for(QObject *obj: QObject::children()){
        GameObject *p = dynamic_cast<GameObject*>(obj);
        if(p != nullptr) ret.push_back(p);
    }
    return ret;
}

MeshActor::MeshActor(uint _meshID, bool _isStatic, QObject *_parent)
    : GameObject(_parent), meshID(_meshID){
    isStatic = _isStatic;
    mesh = assetManager.getMeshes().at(meshID);
}

void MeshActor::updatePosition(const Transform &t){
    mesh = assetManager.getMeshes().at(meshID);
    mesh.scale(this->scale);
    mesh.applyTransform(t);
    m_boundsDirty = true;
}

void MeshActor::setMesh(const Mesh &m){
    mesh = m;
    m_boundsDirty = true;
}

const BBox3D &MeshActor::worldBounds(){
    if(m_boundsDirty){
        BBox3D box;
        for(const Vertex &v : mesh.vertices){
            box.x1 = std::min(box.x1, v.pos.x);
            box.x2 = std::max(box.x2, v.pos.x);
            box.y1 = std::min(box.y1, v.pos.y);
            box.y2 = std::max(box.y2, v.pos.y);
            box.z1 = std::min(box.z1, v.pos.z);
            box.z2 = std::max(box.z2, v.pos.z);
        }
        m_bounds = box;
        m_boundsDirty = false;
    }
    return m_bounds;
}

bool MeshActor::culledBy(const Frustum &frustum){
    return !mesh.vertices.empty() && frustum.culls(worldBounds());
}

void MeshActor::submitForRender(){
    mesh.shaderConfig = shaderConfigOverride;
    submitMesh(mesh);
}

Camera::Camera(const CameraInfo &info, QObject *parent): GameObject(parent), camInfo(info){}

void Camera::updatePosition(const Transform &t){
    camInfo.pos = t.translation;
    camInfo.frame.axisX = t.rotation.row(0);
    camInfo.frame.axisY = t.rotation.row(1);
    camInfo.frame.axisZ = t.rotation.row(2);
}

Ray Camera::pixelToRay(int x, int y)const{
    int w = camInfo.width * tileSize;
    int h = camInfo.height * tileSize;
    float fx = ((float)x/w - 0.5f) * camInfo.screenSize.x;
    float fy = ((float)y/h - 0.5f) * camInfo.screenSize.y;
    Vec3 dir = camInfo.frame.axisZ * camInfo.focalLength + camInfo.frame.axisX * fx + camInfo.frame.axisY * fy;
    return {camInfo.pos, dir.normalized()};
}
