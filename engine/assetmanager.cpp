#include "assetmanager.h"
// By doubao

#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDir>
#include <QDebug>
#include <map>
#include <sstream>
#include <string>
#include "utils.h"

// 定义全局AssetManager实例
AssetManager assetManager;

// 分割字符串的辅助函数（处理OBJ/MTL的行解析，按空格分割）
static std::vector<std::string> splitString(const std::string& str, char delimiter = ' ')
{
    std::vector<std::string> parts;
    std::stringstream ss(str);
    std::string part;
    while (std::getline(ss, part, delimiter))
    {
        if (!part.empty())
            parts.push_back(part);
    }
    return parts;
}

std::map<QString, int> AssetManager::loadMTL(const QString& mtlPath, const QString& baseDir, bool streamable)
{
    std::map<QString, int> mtlMap;
    QFile mtlFile(mtlPath);
    if (!mtlFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "[MTL] Failed to open:" << mtlPath;
        return mtlMap;
    }

    qInfo() << "[MTL] Parsing file:" << mtlPath;

    QTextStream in(&mtlFile);
    QString currentMtlName;
    Material currentMat;
    int reusedMatId = -1;
    bool hasMat = false;

    auto commitMaterial = [&]() {
        if (!hasMat)
            return;
        if (reusedMatId >= 0) {
            mtlMap[currentMtlName] = reusedMatId;
            return;
        }
        if (currentMat.mipmap2.empty())
            currentMat.mipmap2 = Material::buildPlaceholderMipmap();
        m_materials.push_back(std::move(currentMat));
        const int matId = int(m_materials.size()) - 1;
        mtlMap[currentMtlName] = matId;
    };

    while (!in.atEnd()) {
        QString line = in.readLine().simplified();
        if (line.isEmpty() || line.startsWith('#')) continue;
        std::vector<std::string> parts = splitString(line.toStdString());

        if (parts[0] == "newmtl") {
            commitMaterial();
            currentMtlName = (parts.size() > 1) ? QString::fromStdString(parts[1]) : "default";
            currentMat = Material();
            reusedMatId = -1;
            hasMat = true;
        }
        else if (parts[0] == "map_Kd" && hasMat) {
            QString texRelPath = QString::fromStdString(parts[1]);
            QString texAbsPath = QDir(baseDir).absoluteFilePath(texRelPath);
            QString cacheKey = QFileInfo(texAbsPath).canonicalFilePath();
            if (cacheKey.isEmpty())
                cacheKey = QFileInfo(texAbsPath).absoluteFilePath();

            const auto cached = m_textureMaterialCache.constFind(cacheKey);
            if (cached != m_textureMaterialCache.constEnd()) {
                reusedMatId = cached.value();
                // 若被非流式动态物体复用，则取消流式卸载标记并确保常驻。
                if (!streamable && m_materials[reusedMatId].streamable) {
                    m_materials[reusedMatId].streamable = false;
                    if (!m_materials[reusedMatId].resident) {
                        QImage img(m_materials[reusedMatId].sourcePath);
                        if (!img.isNull()) {
                            m_materials[reusedMatId].mipmap2 = Material::buildMipmapChain(img, m_materials[reusedMatId].keepAlpha);
                            m_materials[reusedMatId].resident = true;
                        }
                    }
                }
                continue;
            }

            if (streamable) {
                if (!QFileInfo::exists(texAbsPath)) {
                    qWarning() << "  [!] Texture file missing:" << texAbsPath;
                } else {
                    currentMat.sourcePath = cacheKey;
                    currentMat.streamable = true;
                    currentMat.resident = false;
                    currentMat.mipmap2 = Material::buildPlaceholderMipmap();
                    reusedMatId = int(m_materials.size());
                    m_materials.push_back(std::move(currentMat));
                    currentMat = Material();
                    m_textureMaterialCache.insert(cacheKey, reusedMatId);
                }
                continue;
            }

            currentMat.img = QImage(texAbsPath);
            if (currentMat.img.isNull()) {
                qWarning() << "  [!] Failed to load texture:" << texAbsPath;
            } else {
                currentMat.sourcePath = cacheKey;
                currentMat.streamable = false;
                currentMat.resident = true;
                currentMat.updateImage();
                reusedMatId = int(m_materials.size());
                m_materials.push_back(std::move(currentMat));
                currentMat = Material();
                m_textureMaterialCache.insert(cacheKey, reusedMatId);
                qInfo() << "  [+] Texture loaded:" << texAbsPath;
            }
        }
    }

    // 别忘了保存最后一个材质块
    commitMaterial();

    mtlFile.close();
    return mtlMap;
}
GameObject *AssetManager::loadOBJ(const QString& objPath, bool isStatic)
{
    QFile objFile(objPath);
    if (!objFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "[OBJ] Failed to open:" << objPath;
        return nullptr;
    }

    qInfo() << "[OBJ] Loading:" << objPath;

    std::vector<Vec3> tempPos;
    std::vector<Vec3> tempUV;
    std::map<QString, int> mtlNameToId;

    Mesh currentMesh;
    currentMesh.materialID = -1;
    std::map<std::pair<uint, uint>, uint> vertexMap;

    QString objBaseDir = QFileInfo(objPath).absolutePath();
    QTextStream in(&objFile);
    QList<MeshActor*> subObjects;

    QString currentObjectName;

    auto flushMesh = [&]() {
        if (currentMesh.triangles.empty()) return;
        currentMesh.meshID = m_meshes.size();
        m_meshes.push_back(currentMesh);
        auto *actor = new MeshActor(currentMesh.meshID, isStatic);
        // 保留 OBJ 的 o/g 名字；RoomManager 用 INTERACT_<id> 找可交互几何。
        if (!currentObjectName.isEmpty())
            actor->setObjectName(currentObjectName);
        subObjects.push_back(actor);
        currentMesh = Mesh();
        currentMesh.materialID = -1;
        vertexMap.clear();
    };

    // Max 里的 PH_* 只是 manifest 标志物，不参与渲染
    bool skipObject = false;

    while (!in.atEnd()) {
        QString line = in.readLine().simplified();
        if (line.isEmpty() || line.startsWith('#')) continue;
        std::vector<std::string> parts = splitString(line.toStdString());
        if (parts.empty()) continue;

        std::string cmd = parts[0];

        if (cmd == "v") {
            tempPos.emplace_back(std::stof(parts[1]), std::stof(parts[2]), std::stof(parts[3]));
        }
        else if (cmd == "vt") {
            tempUV.emplace_back(std::stof(parts[1]), 1.0f - std::stof(parts[2]), 0.0f);
        }
        else if (cmd == "mtllib") {
            QString mtlAbsPath = QDir(objBaseDir).absoluteFilePath(QString::fromStdString(parts[1]));
            auto newMtls = loadMTL(mtlAbsPath, objBaseDir, isStatic);
            mtlNameToId.insert(newMtls.begin(), newMtls.end());
        }
        else if (cmd == "o" || cmd == "g") {
            // 新对象开始前先结束上一块，此时 currentObjectName 还是上一块的
            // 名字，否则 o/g 先改名会把前一个网格挂到下一个名字上。
            flushMesh();
            bool placeholder = false;
            for (size_t i = 1; i < parts.size(); ++i) {
                if (QString::fromStdString(parts[i]).startsWith("PH_")) {
                    placeholder = true;
                    break;
                }
            }
            if (parts.size() > 1)
                currentObjectName = QString::fromStdString(parts[1]);
            skipObject = placeholder;
        }
        else if (cmd == "usemtl") {
            QString mtlName = QString::fromStdString(parts[1]);
            flushMesh();
            if (mtlNameToId.count(mtlName)) {
                currentMesh.materialID = mtlNameToId[mtlName];
            } else {
                currentMesh.materialID = -1;
            }
        }
        else if (cmd == "f") {
            if (skipObject) continue;
            // parts[0] 是 "f"，后面可能有 3 个、4 个或更多顶点
            if (parts.size() < 4) continue;

            std::vector<uint> faceVertexIndices; // 存储当前面转换后的顶点索引
            bool faceValid = true;

            // 1. 先解析并存储该面所有的顶点
            for (size_t i = 1; i < parts.size(); ++i) {
                std::vector<std::string> vParts = splitString(parts[i], '/');
                if (vParts.empty()) { faceValid = false; break; }

                uint posIdx = std::stoull(vParts[0]) - 1;
                uint uvIdx = (vParts.size() > 1 && !vParts[1].empty()) ? (std::stoull(vParts[1]) - 1) : 0;

                if (posIdx >= tempPos.size()) { faceValid = false; break; }

                // 使用 Map 复用顶点，减少冗余
                std::pair<uint, uint> key = {posIdx, uvIdx};
                if (vertexMap.find(key) == vertexMap.end()) {
                    Vertex v;
                    v.pos = tempPos[posIdx];
                    v.uv = (uvIdx < tempUV.size()) ? tempUV[uvIdx] : Vec3(0, 0, 0);
                    vertexMap[key] = (uint)currentMesh.vertices.size();
                    currentMesh.vertices.push_back(v);
                }
                faceVertexIndices.push_back(vertexMap[key]);
            }

            if (!faceValid || faceVertexIndices.size() < 3) continue;

            // 2. 扇形剖分：将多边形拆分为 (n-2) 个三角形
            for (size_t i = 1; i < faceVertexIndices.size() - 1; ++i) {
                Triangle tri;
                tri.vid[0] = faceVertexIndices[0];
                tri.vid[1] = faceVertexIndices[i];
                tri.vid[2] = faceVertexIndices[i + 1];

                // 计算该三角形的面法线
                Vec3 v0 = currentMesh.vertices[tri.vid[0]].pos;
                Vec3 v1 = currentMesh.vertices[tri.vid[1]].pos;
                Vec3 v2 = currentMesh.vertices[tri.vid[2]].pos;
                tri.hardNormal = (v1 - v0).cross(v2 - v0);
                tri.hardNormal.normalize();

                currentMesh.triangles.push_back(tri);
            }
        }
    }

    flushMesh();

    GameObject *ret = nullptr;
    if(subObjects.size()){
        ret = new GameObject();
        for(MeshActor *actor:subObjects)
            actor->setParent(ret);
    }

    objFile.close();
    qInfo() << "[OBJ] Load finished. Total SubMeshes:" << m_meshes.size();

    return ret;
}

int AssetManager::addMaterial(const QImage &img, bool keepAlpha)
{
    if (img.isNull()) return -1;
    Material m;
    m.img = img;
    m.keepAlpha = keepAlpha;
    m.updateImage();
    m_materials.push_back(std::move(m));
    return int(m_materials.size()) - 1;
}

int AssetManager::addStreamableMaterial(const QString &sourcePath, bool keepAlpha)
{
    const QFileInfo info(sourcePath);
    if (!info.exists())
        return -1;

    Material m;
    m.sourcePath = info.canonicalFilePath();
    if (m.sourcePath.isEmpty())
        m.sourcePath = info.absoluteFilePath();
    m.keepAlpha = keepAlpha;
    m.streamable = true;
    m.resident = false;
    m.mipmap2 = Material::buildPlaceholderMipmap();
    m_materials.push_back(std::move(m));
    return int(m_materials.size()) - 1;
}

int AssetManager::addMesh(const Mesh &mesh)
{
    Mesh copy = mesh;
    copy.meshID = uint(m_meshes.size());
    m_meshes.push_back(std::move(copy));
    return int(m_meshes.size()) - 1;
}

int clg2(int x){
    for(int i=1;i<=20;i++){
        if((1<<i)>=x)return i;
    }
    return 20;
}

std::vector<TextureMap> Material::buildMipmapChain(const QImage &src, bool keepAlpha)
{
    std::vector<TextureMap> chain;
    if (src.isNull())
        return chain;
    int w = 1 << clg2(src.width());
    int h = 1 << clg2(src.height());
    w = std::max(w, h);
    h = w;
    const bool storeAlpha = keepAlpha && src.hasAlphaChannel();
    chain.reserve(9);
    QImage curr = (src.width() == w && src.height() == h)
        ? src
        : src.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int mipLevel = 0; mipLevel <= 8; ++mipLevel) {
        int currW = (w - 1) / (1 << mipLevel) + 1;
        int currH = (h - 1) / (1 << mipLevel) + 1;
        if (curr.width() != currW || curr.height() != currH)
            curr = curr.scaled(currW, currH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        chain.emplace_back(curr, storeAlpha && mipLevel == 0);
    }
    return chain;
}

std::vector<TextureMap> Material::buildLowResMipmap(const std::vector<TextureMap> &fullMipmap)
{
    if (fullMipmap.size() < 9)
        return buildPlaceholderMipmap();
    // 选取 <= 16x16 的最高清晰度小 mip，填满前几级，总占用仅 ~1 KB，
    // 卸载高清贴图后仍能保留正确色调与模糊轮廓，且完全满足渲染器 9 级索引假设。
    size_t baseIdx = 0;
    while (baseIdx + 1 < fullMipmap.size() && fullMipmap[baseIdx].w > 16)
        ++baseIdx;
    std::vector<TextureMap> low;
    low.reserve(9);
    for (size_t i = 0; i < 9; ++i) {
        const size_t srcIdx = std::min(fullMipmap.size() - 1, std::max(baseIdx, i));
        low.push_back(fullMipmap[srcIdx]);
    }
    return low;
}

std::vector<TextureMap> Material::buildPlaceholderMipmap(uint32_t argb)
{
    QImage dot(1, 1, QImage::Format_ARGB32);
    dot.setPixel(0, 0, argb);
    TextureMap one(dot, false);
    std::vector<TextureMap> chain;
    chain.reserve(9);
    for (int i = 0; i < 9; ++i)
        chain.push_back(one);
    return chain;
}

void Material::updateImage(){
    mipmap2 = buildMipmapChain(img, keepAlpha);
    // mipmap2 已包含渲染所需的全部像素数据，立即释放原图 QImage 省下 ~300MB 内存。
    img = QImage();
}

TextureMap::TextureMap(const QImage &img, bool keepAlpha){
    w = img.width();
    h = img.height();

    assert(__builtin_popcount(w) == 1 && w == h);
    tiles.clear();
    smallPixels.clear();
    if(keepAlpha)
        alpha.assign(size_t(w) * size_t(h), 255u);
    else
        alpha.clear();

    const QImage src = (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_RGB32)
        ? img
        : img.convertToFormat(QImage::Format_ARGB32);

    if (w < textureTileSize) {
        smallPixels.assign(size_t(w) * size_t(h) * 3u + 1u, 0u);
        for (int y = 0; y < h; ++y) {
            const QRgb *scan = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            uint8_t *dst = smallPixels.data() + size_t(y) * size_t(w) * 3u;
            for (int x = 0; x < w; ++x) {
                const uint32_t c = scan[x];
                dst[0] = uint8_t(c & 0xffu);
                dst[1] = uint8_t((c >> 8) & 0xffu);
                dst[2] = uint8_t((c >> 16) & 0xffu);
                dst += 3;
                if (keepAlpha)
                    alpha[size_t(y) * size_t(w) + size_t(x)] = uint8_t(c >> 24);
            }
        }
        return;
    }

    int ph = (h-1) / textureTileSize + 1;
    int pw = (w-1) / textureTileSize + 1;
    tiles.resize(ph);
    for(auto [id, line]: enumerate(tiles)){
        line.resize(pw);
        for(int i=0;i<pw;i++){
            int currY = id * textureTileSize;
            int currX = i  * textureTileSize;
            std::memset(line[i].pixels, 0, sizeof(line[i].pixels));
            for(int dy=0; dy<textureTileSize; dy++){
                if(currY+dy >= h)break;
                const QRgb *scan = reinterpret_cast<const QRgb *>(src.constScanLine(currY + dy));
                uint8_t *dst = line[i].pixels + (dy * textureTileSize * 3);
                for(int dx=0; dx<textureTileSize; dx++){
                    if(currX+dx >= w)break;
                    const uint32_t c = scan[currX + dx];
                    dst[0] = uint8_t(c & 0xffu);
                    dst[1] = uint8_t((c >> 8) & 0xffu);
                    dst[2] = uint8_t((c >> 16) & 0xffu);
                    dst += 3;
                    if(keepAlpha)
                        alpha[size_t(currY + dy) * size_t(w) + size_t(currX + dx)] = uint8_t(c >> 24);
                }
            }
        }
    }
}
