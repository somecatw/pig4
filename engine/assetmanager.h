#ifndef ASSETMANAGER_H
#define ASSETMANAGER_H
#include <cstring>
#include <cstdint>
#include <QHash>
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
    int w = 0, h = 0;
    int w2k = 0, h2k = 0;
    // 大于等于 textureTileSize 的 mip 按 64x64 分块存储；更小的 mip 线性紧凑存储，
    // 避免 32x32..1x1 的 6 级小 mip 每级都浪费 12 KiB。
    std::vector<std::vector<TextureTile>> tiles;
    std::vector<uint8_t> smallPixels;
    // 仅对带透明通道的 base mip 保存 8-bit alpha（绝大多数烘焙贴图为空）
    std::vector<uint8_t> alpha;
    uint pixel(uint x, uint y)const{
        // 不检查范围
        const uint8_t *p = tiles.empty()
            ? smallPixels.data() + ((y * uint(w) + x) * 3u)
            : tiles[y / textureTileSize][x / textureTileSize].pixels
                + (((y % textureTileSize) * textureTileSize + (x % textureTileSize)) * 3u);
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
    QString sourcePath;
    bool keepAlpha = false;
    bool streamable = false;
    bool resident = true;
    std::vector<TextureMap> mipmap2;
    std::vector<TextureMap> lowResMipmap;
    void updateImage();

    static std::vector<TextureMap> buildMipmapChain(const QImage &src, bool keepAlpha);
    static std::vector<TextureMap> buildLowResMipmap(const std::vector<TextureMap> &fullMipmap);
    static std::vector<TextureMap> buildPlaceholderMipmap(uint32_t argb = 0xff38383cu);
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
    // 只登记流式材质（占位 mipmap + sourcePath），等 TextureStreamer 按需解码。
    // 用于 *_lit 这类双套烘焙，避免启动时把整套备选贴图读进内存。
    int addStreamableMaterial(const QString &sourcePath, bool keepAlpha = false);
    int addMesh(const Mesh &mesh);

private:
    // 辅助方法：加载MTL材质文件（解析漫反射贴图map_Kd）
    // mtlPath: MTL文件路径，baseDir: OBJ所在目录（解决贴图相对路径问题）
    std::map<QString, int> loadMTL(const QString& mtlPath, const QString& baseDir, bool streamable = false);

    // 成员变量：存储所有加载的网格和材质
    std::vector<Mesh> m_meshes;
    std::vector<Material> m_materials;
    QHash<QString, int> m_textureMaterialCache;
};

class SceneManager{
public:

};



extern AssetManager assetManager;

#endif // ASSETMANAGER_H
