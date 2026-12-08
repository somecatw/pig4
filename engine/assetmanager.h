#ifndef ASSETMANAGER_H
#define ASSETMANAGER_H
#include <cstring>
#include <cstdint>
#include <QString>
#include "structures.h"
#include "gameobject.h"
#include <map>

const int textureTileSize = 64;
struct TextureTile{
    // RGB24 紧凑存储 (B, G, R)：12 KiB/tile (-25% 带宽)。
    // 末尾 +1B padding 保证最后一个像素做 4B memcpy 读取不越界。
    uint8_t pixels[textureTileSize * textureTileSize * 3 + 1];
};

struct TextureMap{
    int w,h;
    int w2k, h2k;
    std::vector<std::vector<TextureTile>> tiles;
    // 仅对带透明通道的 base mip 保存 8-bit alpha（绝大多数烘焙贴图为空）
    std::vector<uint8_t> alpha;
    uint pixel(uint x, uint y)const{
        // 不检查范围
        uint qx = x/textureTileSize;
        uint qy = y/textureTileSize;
        uint rx = x%textureTileSize;
        uint ry = y%textureTileSize;
        const uint8_t *p = tiles[qy][qx].pixels + ((ry * textureTileSize + rx) * 3u);
        uint32_t v;
        std::memcpy(&v, p, 4);
        return v & 0xffffffu;
    }
    uint alphaAt(uint x, uint y)const{
        if(alpha.empty()) return 255u;
        return alpha[y * uint(w) + x];
    }
    TextureMap(){};
    TextureMap(const QImage &img, bool keepAlpha = false);
};

struct Material{
    QImage img;
    bool keepAlpha = false;
    std::vector<TextureMap> mipmap2;
    void updateImage();
};

class AssetManager
{
public:
    AssetManager() = default;
    ~AssetManager() = default;

    // 核心接口：加载OBJ文件，返回是否成功
    // objPath: OBJ文件绝对/相对路径（Qt的QString兼容跨平台）
    GameObject *loadOBJ(const QString& objPath, bool isStatic = false);
    // MeshActor *loadActor(const QString &objPath);

    // 公共获取接口（只读，避免外部修改内部数据）
    std::vector<Mesh>& getMeshes() { return m_meshes; }
    std::vector<Material>& getMaterials() { return m_materials; }

    // 运行时资源注册（用于 manifest 生成的 sprite 等）
    int addMaterial(const QImage &img, bool keepAlpha = false);
    int addMesh(const Mesh &mesh);

private:
    // 辅助方法：加载MTL材质文件（解析漫反射贴图map_Kd）
    // mtlPath: MTL文件路径，baseDir: OBJ所在目录（解决贴图相对路径问题）
    std::map<QString, int> loadMTL(const QString& mtlPath, const QString& baseDir);

    // 成员变量：存储所有加载的网格和材质
    std::vector<Mesh> m_meshes;
    std::vector<Material> m_materials;
};

class SceneManager{
public:

};



extern AssetManager assetManager;

#endif // ASSETMANAGER_H
