#include "lk3D/render/backend/l3dbackendscene.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3dtextures.h"
#include <unordered_set>

LK_NAMESPACE_BEGIN

void L3DBackendScene::sync(
        const std::shared_ptr<L3DEntity> &sceneRoot,
        const std::shared_ptr<L3DFrameGraphNode> &frameGraphRoot,
        const std::vector<std::shared_ptr<L3DChange> > &changes)
{
    m_lastChangeCount = changes.size();

    std::unordered_map<uint64_t, LMatrix4x4> localMatrices;
    std::unordered_set<uint64_t> seen;
    std::unordered_set<uint64_t> seenTextures;
    m_order.clear();
    collectEntity(sceneRoot, 0, localMatrices, seen, seenTextures);

    for (auto it = m_entities.begin(); it != m_entities.end();) {
        if (seen.find(it->first) == seen.end()) {
            it = m_entities.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_textures.begin(); it != m_textures.end();) {
        if (seenTextures.find(it->first) == seenTextures.end()) {
            it = m_textures.erase(it);
        } else {
            ++it;
        }
    }

    // 父在子前，直接按深度优先顺序累乘世界矩阵。
    for (const std::shared_ptr<L3DBackendEntityData> &data : m_order) {
        LMatrix4x4 local;
        auto localIt = localMatrices.find(data->frontId);
        if (localIt != localMatrices.end()) {
            local = localIt->second;
        }
        LMatrix4x4 parentWorld;
        if (data->parentId != 0) {
            auto parentIt = m_entities.find(data->parentId);
            if (parentIt != m_entities.end()) {
                parentWorld = parentIt->second->worldMatrix;
            }
        }
        data->worldMatrix = parentWorld * local;
    }

    m_frameContext.window.reset();
    m_frameContext.cameraId = 0;
    m_frameContext.hasCamera = false;
    m_frameContext.fieldOfView = 45.0f;
    m_frameContext.nearPlane = 0.1f;
    m_frameContext.farPlane = 1000.0f;
    m_frameContext.clearColor = LColor(24, 38, 64);
    m_frameContext.viewport = L3DViewportRect();
    m_frameContext.hasViewport = false;
    m_frameContext.layerFilter.clear();
    m_frameContext.hasLight = false;
    m_frameContext.lightPosition = LVector3D();
    m_frameContext.lightColor = LVector3D(0.0f, 0.0f, 0.0f);
    m_frameContext.lightIntensity = 0.0f;

    // 取场景中第一个启用的点光源，世界坐标由实体世界矩阵的平移列给出。
    for (const std::shared_ptr<L3DBackendEntityData> &data : m_order) {
        if (data->light == nullptr) {
            continue;
        }
        m_frameContext.hasLight = true;
        m_frameContext.lightPosition = LVector3D(
                data->worldMatrix(0, 3), data->worldMatrix(1, 3), data->worldMatrix(2, 3));
        m_frameContext.lightColor = data->light->color;
        m_frameContext.lightIntensity = data->light->intensity;
        break;
    }

    std::unordered_set<uint64_t> frameGraphSeen;
    collectFrameGraph(frameGraphRoot, 0, frameGraphSeen);
    for (auto it = m_frameGraphNodes.begin(); it != m_frameGraphNodes.end();) {
        if (frameGraphSeen.find(it->first) == frameGraphSeen.end()) {
            it = m_frameGraphNodes.erase(it);
        } else {
            ++it;
        }
    }

    if (m_frameContext.cameraId != 0) {
        auto it = m_entities.find(m_frameContext.cameraId);
        if (it != m_entities.end() && it->second->camera != nullptr) {
            const std::shared_ptr<L3DBackendCameraData> &camera = it->second->camera;
            m_frameContext.hasCamera = true;
            m_frameContext.cameraViewMatrix = camera->viewMatrix;
            m_frameContext.fieldOfView = camera->fieldOfView;
            m_frameContext.nearPlane = camera->nearPlane;
            m_frameContext.farPlane = camera->farPlane;
        }
    }
}

void L3DBackendScene::collectEntity(
        const std::shared_ptr<L3DEntity> &entity, uint64_t parentId,
        std::unordered_map<uint64_t, LMatrix4x4> &localMatrices,
        std::unordered_set<uint64_t> &seen,
        std::unordered_set<uint64_t> &seenTextures)
{
    if (entity == nullptr || !entity->isEnabled()) {
        return;
    }
    const uint64_t id = entity->id();
    seen.insert(id);

    std::shared_ptr<L3DBackendEntityData> data = m_entities[id];
    if (data == nullptr) {
        data = makeInit<L3DBackendEntityData>();
        m_entities[id] = data;
    }
    data->frontId = id;
    data->parentId = parentId;
    data->layers.clear();
    data->debugSkeletons.clear();
    m_order.push_back(data);

    bool hasMesh = false;
    bool hasSkin = false;
    bool hasMaterial = false;
    bool hasCamera = false;
    bool hasLight = false;

    for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
        std::shared_ptr<L3DTransform> transform =
                std::dynamic_pointer_cast<L3DTransform>(component);
        if (transform != nullptr) {
            localMatrices[id] = transform->localMatrix();
            continue;
        }
        std::shared_ptr<L3DMesh> mesh = std::dynamic_pointer_cast<L3DMesh>(component);
        if (mesh != nullptr) {
            if (data->mesh == nullptr) {
                data->mesh = makeInit<L3DBackendMeshData>();
            }
            data->mesh->vertices = mesh->vertices();
            data->mesh->indices = mesh->indices();
            hasMesh = true;
            continue;
        }
        std::shared_ptr<L3DSkin> skin = std::dynamic_pointer_cast<L3DSkin>(component);
        if (skin != nullptr) {
            if (data->skin == nullptr) {
                data->skin = makeInit<L3DBackendSkinData>();
            }
            data->skin->jointMatrices = skin->jointMatrices();
            hasSkin = true;
            continue;
        }
        std::shared_ptr<L3DDebugSkeleton> debugSkeleton =
                std::dynamic_pointer_cast<L3DDebugSkeleton>(component);
        if (debugSkeleton != nullptr && debugSkeleton->isEnabled()
                && debugSkeleton->skeleton() != nullptr) {
            std::shared_ptr<L3DBackendDebugSkeletonData> mirror =
                    makeInit<L3DBackendDebugSkeletonData>();
            mirror->markerSize = debugSkeleton->markerSize();
            const std::vector<std::shared_ptr<L3DEntity> > &joints =
                    debugSkeleton->skeleton()->joints();
            mirror->jointMatrices.resize(joints.size());
            for (size_t i = 0; i < joints.size(); ++i) {
                if (joints[i] == nullptr) {
                    continue;
                }
                std::shared_ptr<L3DTransform> transform =
                        joints[i]->component<L3DTransform>();
                if (transform != nullptr) {
                    mirror->jointMatrices[i] = transform->worldMatrix();
                }
            }
            data->debugSkeletons.push_back(mirror);
            continue;
        }
        std::shared_ptr<L3DMaterial> material =
                std::dynamic_pointer_cast<L3DMaterial>(component);
        if (material != nullptr) {
            if (data->material == nullptr) {
                data->material = makeInit<L3DBackendMaterialData>();
            }
            data->material->tint = material->tint();
            data->material->shadingModel = uint8_t(material->shadingModel());
            data->material->diffuse = material->diffuse();
            data->material->ambient = material->ambient();
            data->material->specular = material->specular();
            data->material->shininess = material->shininess();
            data->material->depthTest = material->depthTest();
            data->material->depthWrite = material->depthWrite();
            data->material->blendMode = uint8_t(material->blendMode());
            data->material->cullMode = uint8_t(material->cullMode());
            std::shared_ptr<L3DTexture> texture = material->texture();
            data->material->textureId = texture != nullptr ? texture->id() : 0;
            hasMaterial = true;
            continue;
        }
        std::shared_ptr<L3DPointLight> light =
                std::dynamic_pointer_cast<L3DPointLight>(component);
        if (light != nullptr) {
            if (data->light == nullptr) {
                data->light = makeInit<L3DBackendLightData>();
            }
            data->light->color = light->color();
            data->light->intensity = light->intensity();
            hasLight = true;
            continue;
        }
        std::shared_ptr<L3DCamera> camera = std::dynamic_pointer_cast<L3DCamera>(component);
        if (camera != nullptr) {
            if (data->camera == nullptr) {
                data->camera = makeInit<L3DBackendCameraData>();
            }
            data->camera->fieldOfView = camera->fieldOfView();
            data->camera->nearPlane = camera->nearPlane();
            data->camera->farPlane = camera->farPlane();
            data->camera->viewMatrix = camera->viewMatrix();
            hasCamera = true;
            continue;
        }
        std::shared_ptr<L3DLayer> layer = std::dynamic_pointer_cast<L3DLayer>(component);
        if (layer != nullptr) {
            data->layers.push_back(layer->layer());
            continue;
        }
        std::shared_ptr<L3DTexture> texture = std::dynamic_pointer_cast<L3DTexture>(component);
        if (texture != nullptr) {
            const uint64_t textureId = texture->id();
            seenTextures.insert(textureId);
            std::shared_ptr<L3DBackendTextureData> mirror = m_textures[textureId];
            if (mirror == nullptr) {
                mirror = makeInit<L3DBackendTextureData>();
                m_textures[textureId] = mirror;
            }
            mirror->frontId = textureId;
            mirror->width = texture->width();
            mirror->height = texture->height();
            if (mirror->version != texture->version() || mirror->pixels.empty()) {
                mirror->pixels = texture->pixels();
                mirror->version = texture->version();
            }
        }
    }

    if (!hasMesh) {
        data->mesh.reset();
    }
    if (!hasSkin) {
        data->skin.reset();
    }
    if (!hasMaterial) {
        data->material.reset();
    }
    if (!hasCamera) {
        data->camera.reset();
    }
    if (!hasLight) {
        data->light.reset();
    }

    for (const std::shared_ptr<LTreeObj> &child : entity->children()) {
        std::shared_ptr<L3DEntity> childEntity = std::dynamic_pointer_cast<L3DEntity>(child);
        if (childEntity != nullptr) {
            collectEntity(childEntity, id, localMatrices, seen, seenTextures);
        }
    }
}

void L3DBackendScene::collectFrameGraph(
        const std::shared_ptr<L3DFrameGraphNode> &node, uint64_t parentId,
        std::unordered_set<uint64_t> &seen)
{
    if (node == nullptr) {
        return;
    }
    const uint64_t id = node->id();
    seen.insert(id);

    std::shared_ptr<L3DBackendFrameGraphData> data = m_frameGraphNodes[id];
    if (data == nullptr) {
        data = makeInit<L3DBackendFrameGraphData>();
        m_frameGraphNodes[id] = data;
    }
    data->frontId = id;
    data->parentId = parentId;
    data->kind = node->kind();

    switch (node->kind()) {
    case L3DFrameGraphNode::Kind::SurfaceSelector: {
        std::shared_ptr<L3DSurfaceSelector> selector =
                std::dynamic_pointer_cast<L3DSurfaceSelector>(node);
        if (selector != nullptr && selector->window() != nullptr) {
            m_frameContext.window = selector->window();
        }
        break;
    }
    case L3DFrameGraphNode::Kind::CameraSelector: {
        std::shared_ptr<L3DCameraSelector> selector =
                std::dynamic_pointer_cast<L3DCameraSelector>(node);
        if (selector != nullptr && selector->camera() != nullptr) {
            m_frameContext.cameraId = selector->camera()->id();
        }
        break;
    }
    case L3DFrameGraphNode::Kind::ClearBuffers: {
        std::shared_ptr<L3DClearBuffers> clear =
                std::dynamic_pointer_cast<L3DClearBuffers>(node);
        if (clear != nullptr) {
            m_frameContext.clearColor = clear->clearColor();
        }
        break;
    }
    case L3DFrameGraphNode::Kind::Viewport: {
        std::shared_ptr<L3DViewport> viewport =
                std::dynamic_pointer_cast<L3DViewport>(node);
        if (viewport != nullptr) {
            m_frameContext.viewport.x = viewport->x();
            m_frameContext.viewport.y = viewport->y();
            m_frameContext.viewport.width = viewport->width();
            m_frameContext.viewport.height = viewport->height();
            m_frameContext.hasViewport = true;
        }
        break;
    }
    case L3DFrameGraphNode::Kind::LayerFilter: {
        std::shared_ptr<L3DLayerFilter> filter =
                std::dynamic_pointer_cast<L3DLayerFilter>(node);
        if (filter != nullptr) {
            m_frameContext.layerFilter = filter->layer();
        }
        break;
    }
    default:
        break;
    }

    for (const std::shared_ptr<LTreeObj> &child : node->children()) {
        std::shared_ptr<L3DFrameGraphNode> childNode =
                std::dynamic_pointer_cast<L3DFrameGraphNode>(child);
        collectFrameGraph(childNode, id, seen);
    }
}

void L3DBackendScene::visitEntities(
        const std::function<void(const std::shared_ptr<L3DBackendEntityData> &)> &visitor) const
{
    for (const std::shared_ptr<L3DBackendEntityData> &data : m_order) {
        visitor(data);
    }
}

std::shared_ptr<L3DBackendEntityData> L3DBackendScene::entity(uint64_t frontId) const
{
    auto it = m_entities.find(frontId);
    return it == m_entities.end() ? nullptr : it->second;
}

void L3DBackendScene::visitTextures(
        const std::function<void(const std::shared_ptr<L3DBackendTextureData> &)> &visitor) const
{
    for (const auto &entry : m_textures) {
        visitor(entry.second);
    }
}

std::shared_ptr<L3DBackendTextureData> L3DBackendScene::texture(uint64_t frontId) const
{
    auto it = m_textures.find(frontId);
    return it == m_textures.end() ? nullptr : it->second;
}

LK_NAMESPACE_END
