#ifndef L3DBACKENDSCENE_H
#define L3DBACKENDSCENE_H

#include "lk3D/core/l3dchange.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dskinning.h"
#include "lk3D/render/l3drenderqueue.h"
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

LK_NAMESPACE_BEGIN

// 后端渲染数据镜像。所有类型只保存从前端拷贝来的值，
// 不持有任何 L3DNode / L3DComponent 引用，因此渲染 job 可以安全地脱离前端执行。

class LK3DDEF L3DBackendMeshData : public LObject
{
public:
    std::vector<L3DMesh::Vertex> vertices;
    std::vector<uint16_t> indices;
};

// 蒙皮后端快照：只保存求值完成的矩阵调色板，不持有前端骨架引用。
class LK3DDEF L3DBackendSkinData : public LObject
{
public:
    std::vector<LMatrix4x4> jointMatrices;
};

// 骨骼调试快照：关节世界矩阵 + 标记尺寸。
class LK3DDEF L3DBackendDebugSkeletonData : public LObject
{
public:
    std::vector<LMatrix4x4> jointMatrices;
    float markerSize{0.12f};
};

class LK3DDEF L3DBackendMaterialData : public LObject
{
public:
    LVector4D tint{1.0f, 1.0f, 1.0f, 1.0f};
    uint8_t shadingModel{0};   // 0 = Unlit, 1 = Phong
    LVector4D diffuse{1.0f, 1.0f, 1.0f, 1.0f};
    LVector4D ambient{0.15f, 0.15f, 0.15f, 1.0f};
    LVector4D specular{1.0f, 1.0f, 1.0f, 1.0f};
    float shininess{150.0f};
    bool depthTest{true};
    bool depthWrite{true};
    uint8_t blendMode{0};
    uint8_t cullMode{0};
    uint64_t textureId{0};
};

// 点光源后端快照：颜色与强度，世界坐标由实体 worldMatrix 平移决定。
class LK3DDEF L3DBackendLightData : public LObject
{
public:
    LVector3D color{1.0f, 1.0f, 1.0f};
    float intensity{1.0f};
};

class LK3DDEF L3DBackendTextureData : public LObject
{
public:
    uint64_t frontId{0};
    int width{0};
    int height{0};
    uint64_t version{0};
    std::vector<uint8_t> pixels;
};

class LK3DDEF L3DBackendCameraData : public LObject
{
public:
    float fieldOfView{45.0f};
    float nearPlane{0.1f};
    float farPlane{1000.0f};
    LMatrix4x4 viewMatrix;
};

class LK3DDEF L3DBackendEntityData : public LObject
{
public:
    uint64_t frontId{0};
    uint64_t parentId{0};
    LMatrix4x4 worldMatrix;
    std::shared_ptr<L3DBackendMeshData> mesh;
    std::shared_ptr<L3DBackendSkinData> skin;
    std::vector<std::shared_ptr<L3DBackendDebugSkeletonData> > debugSkeletons;
    std::shared_ptr<L3DBackendMaterialData> material;
    std::shared_ptr<L3DBackendCameraData> camera;
    std::shared_ptr<L3DBackendLightData> light;
    std::vector<std::wstring> layers;
};

class LK3DDEF L3DBackendFrameGraphData : public LObject
{
public:
    uint64_t frontId{0};
    uint64_t parentId{0};
    L3DFrameGraphNode::Kind kind{L3DFrameGraphNode::Kind::Root};
};

// 一帧渲染上下文的后端快照，等价于旧的 L3DRenderer::FrameContext，
// 但不含任何前端节点指针。
class LK3DDEF L3DBackendFrameContext : public LObject
{
public:
    std::weak_ptr<LWindow> window;
    uint64_t cameraId{0};
    LMatrix4x4 cameraViewMatrix;
    float fieldOfView{45.0f};
    float nearPlane{0.1f};
    float farPlane{1000.0f};
    bool hasCamera{false};
    LColor clearColor{24, 38, 64};
    L3DViewportRect viewport;
    bool hasViewport{false};
    std::wstring layerFilter;

    // 场景中第一个启用的点光源（世界坐标 + 颜色 * 强度）。
    bool hasLight{false};
    LVector3D lightPosition;
    LVector3D lightColor{0.0f, 0.0f, 0.0f};
    float lightIntensity{0.0f};
};

// 后端场景：由同步 job 每帧从前端 ECS 对账生成。
// 渲染线程/渲染 job 只读取本对象，不接触前端节点。
class LK3DDEF L3DBackendScene : public LObject
{
public:
    void sync(const std::shared_ptr<L3DEntity> &sceneRoot,
              const std::shared_ptr<L3DFrameGraphNode> &frameGraphRoot,
              const std::vector<std::shared_ptr<L3DChange> > &changes);

    const L3DBackendFrameContext &frameContext() const { return m_frameContext; }

    // 深度优先顺序（父在子前），worldMatrix 已按父子关系累乘完毕。
    void visitEntities(
            const std::function<void(const std::shared_ptr<L3DBackendEntityData> &)> &visitor) const;

    std::shared_ptr<L3DBackendEntityData> entity(uint64_t frontId) const;

    void visitTextures(
            const std::function<void(const std::shared_ptr<L3DBackendTextureData> &)> &visitor) const;
    std::shared_ptr<L3DBackendTextureData> texture(uint64_t frontId) const;
    size_t textureCount() const { return m_textures.size(); }

    size_t entityCount() const { return m_order.size(); }
    size_t frameGraphNodeCount() const { return m_frameGraphNodes.size(); }
    size_t lastChangeCount() const { return m_lastChangeCount; }

private:
    void collectEntity(const std::shared_ptr<L3DEntity> &entity, uint64_t parentId,
                       std::unordered_map<uint64_t, LMatrix4x4> &localMatrices,
                       std::unordered_set<uint64_t> &seen,
                       std::unordered_set<uint64_t> &seenTextures);
    void collectFrameGraph(const std::shared_ptr<L3DFrameGraphNode> &node, uint64_t parentId,
                           std::unordered_set<uint64_t> &seen);

    std::unordered_map<uint64_t, std::shared_ptr<L3DBackendEntityData> > m_entities;
    std::vector<std::shared_ptr<L3DBackendEntityData> > m_order;
    std::unordered_map<uint64_t, std::shared_ptr<L3DBackendFrameGraphData> > m_frameGraphNodes;
    std::unordered_map<uint64_t, std::shared_ptr<L3DBackendTextureData> > m_textures;
    L3DBackendFrameContext m_frameContext;
    size_t m_lastChangeCount{0};
};

LK_NAMESPACE_END
#endif
