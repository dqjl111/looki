#include "lk3D/render/l3drenderer.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dtransform.h"
#include "lkcore/ldebug.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#include <d3dcompiler.h>
#include <windows.h>
#endif

LK_NAMESPACE_BEGIN

namespace {

constexpr uint32_t kVertexFloats = 21;
constexpr int kMaxSkinJoints = 64;
constexpr uint32_t kSkinConstantFloats = 16 + 4 + 16 * uint32_t(kMaxSkinJoints);

void writeUint32AsFloats(float *dst, uint32_t value)
{
    std::memcpy(dst, &value, sizeof(value));
}

void writeDebugVertex(float *dst, const LVector4D &clip, const LVector4D &color)
{
    dst[0] = clip.x();
    dst[1] = clip.y();
    dst[2] = clip.z();
    dst[3] = clip.w();
    dst[4] = color.x();
    dst[5] = color.y();
    dst[6] = color.z();
    dst[7] = color.w();
    dst[8] = 0.0f;
    dst[9] = 0.0f;
    dst[10] = 0.0f;
    dst[11] = 0.0f;
    dst[12] = 1.0f;
    dst[13] = 1.0f;
    dst[14] = 0.0f;
    dst[15] = 0.0f;
    dst[16] = 0.0f;
    writeUint32AsFloats(dst + 17, 0);
    writeUint32AsFloats(dst + 18, 0);
    writeUint32AsFloats(dst + 19, 0);
    writeUint32AsFloats(dst + 20, 0);
}

std::vector<float> buildSkinConstantData(const L3DSkinBatchData &skin)
{
    std::vector<float> data(kSkinConstantFloats, 0.0f);
    skin.mvp.copyDataTo(data.data());
    const uint32_t jointCount = uint32_t(std::min<size_t>(
            skin.jointMatrices.size(), size_t(kMaxSkinJoints)));
    data[16] = float(jointCount);
    for (uint32_t i = 0; i < jointCount; ++i) {
        skin.jointMatrices[i].copyDataTo(data.data() + 20 + i * 16);
    }
    return data;
}

LShader compileHlsl(const char *source, const char *target, LShader::Stage stage)
{
    LShader result;
#ifdef _WIN32
    ID3DBlob *code = nullptr;
    ID3DBlob *error = nullptr;
    const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr,
                                  "main", target, 0, 0, &code, &error);
    if (FAILED(hr)) {
        if (error != nullptr) {
            lWarn() << "[lk3d] HLSL compile failed:"
                    << static_cast<const char *>(error->GetBufferPointer());
            error->Release();
        }
        return result;
    }
    if (error != nullptr) {
        error->Release();
    }
    auto shaderCode = std::make_shared<LShaderCode>();
    const uint8_t *begin = static_cast<const uint8_t *>(code->GetBufferPointer());
    shaderCode->m_shader.assign(begin, begin + code->GetBufferSize());
    const char *entry = "main";
    shaderCode->m_entryPoint.assign(entry, entry + 4);
    code->Release();

    LShaderKey key;
    key.m_source = LShader::DxbcShader;
    key.m_variant = LShader::StandardShader;
    result.m_stage = stage;
    result.m_shaders[key] = shaderCode;
#else
    (void)source;
    (void)target;
    (void)stage;
#endif
    return result;
}

} // namespace

L3DRenderer::L3DRenderer()
    : LObject()
{
}

L3DRenderer::~L3DRenderer()
{
    shutdown();
}

uint32_t L3DRenderer::vertexCapacity() const
{
    return m_maxVertices;
}

bool L3DRenderer::initialize(const std::shared_ptr<LRhi> &rhi,
                             const std::shared_ptr<LWindow> &window)
{
    if (rhi == nullptr || window == nullptr || m_initialized) {
        return false;
    }
    m_rhi = rhi;
    m_offscreen = false;
    m_renderTarget.reset();
    m_renderPass.reset();
    m_swapChain = rhi->newSwapChain();
    m_swapChain->m_window = window;
    if (!createResources()) {
        m_swapChain.reset();
        m_rhi.reset();
        return false;
    }
    m_queue = makeInit<L3DRenderQueue>(3);
    startRenderThread();
    return true;
}

bool L3DRenderer::initializeOffscreen(
        const std::shared_ptr<LRhi> &rhi,
        const std::shared_ptr<LRhiTextureRenderTarget> &target,
        const LSize<int> &pixelSize)
{
    if (rhi == nullptr || target == nullptr || m_initialized) {
        return false;
    }
    m_rhi = rhi;
    m_offscreen = true;
    m_renderTarget = target;
    m_targetSize = pixelSize;
    m_renderPass = target->newCompatibleRenderPassDescriptor();
    if (m_renderPass == nullptr || !createResources()) {
        m_renderPass.reset();
        m_renderTarget.reset();
        m_rhi.reset();
        return false;
    }
    m_initialized = true;
    return true;
}

bool L3DRenderer::setOffscreenTarget(
        const std::shared_ptr<LRhiTextureRenderTarget> &target,
        const LSize<int> &pixelSize)
{
    if (!m_offscreen || target == nullptr) {
        return false;
    }
    m_renderTarget = target;
    m_targetSize = pixelSize;
    m_renderPass = target->newCompatibleRenderPassDescriptor();
    m_pipelineCache.clear();
    m_defaultPipeline = m_renderPass != nullptr ? getPipeline(L3DPipelineKey()) : nullptr;
    return m_renderPass != nullptr && m_defaultPipeline != nullptr;
}

bool L3DRenderer::targetAvailable() const
{
    if (!m_initialized) {
        return false;
    }
    return m_offscreen ? (m_renderTarget != nullptr) : (m_swapChain != nullptr);
}

bool L3DRenderer::createResources()
{
    const LShader vertexShader = compileHlsl(
        "struct VSIn { float4 pos : POSITION; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
        "struct VSOut { float4 pos : SV_Position; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
        "VSOut main(VSIn i) { VSOut o; o.pos = i.pos; o.color = i.color; o.uv = i.uv; return o; }\n",
        "vs_5_0", LShader::VertexStage);
    const LShader skinVertexShader = compileHlsl(
        "cbuffer SkinGlobals : register(b0) {\n"
        "    row_major float4x4 MVP;\n"
        "    float4 SkinParams;\n"
        "    row_major float4x4 Palette[64];\n"
        "};\n"
        "struct VSIn {\n"
        "    float4 pos : POSITION;\n"
        "    float4 color : COLOR;\n"
        "    float2 uv : TEXCOORD0;\n"
        "    float4 weights : BLENDWEIGHT;\n"
        "    uint4 indices : BLENDINDICES;\n"
        "};\n"
        "struct VSOut { float4 pos : SV_Position; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
        "VSOut main(VSIn v) {\n"
        "    VSOut o;\n"
        "    float4 local = float4(0, 0, 0, 0);\n"
        "    uint jointCount = (uint)SkinParams.x;\n"
        "    [unroll] for (int k = 0; k < 4; ++k) {\n"
        "        if (v.weights[k] > 0.0f && v.indices[k] < jointCount) {\n"
        "            local += mul(Palette[v.indices[k]], v.pos) * v.weights[k];\n"
        "        }\n"
        "    }\n"
        "    if (dot(v.weights, float4(1, 1, 1, 1)) <= 0.0001f) local = v.pos;\n"
        "    local.w = v.pos.w;\n"
        "    o.pos = mul(MVP, local);\n"
        "    o.color = v.color;\n"
        "    o.uv = v.uv;\n"
        "    return o;\n"
        "}\n",
        "vs_5_0", LShader::VertexStage);
    const LShader fragmentShader = compileHlsl(
        "Texture2D<float4> tex : register(t0);\n"
        "SamplerState samp : register(s0);\n"
        "struct VSOut { float4 pos : SV_Position; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
        "float4 main(VSOut i) : SV_Target { return tex.Sample(samp, i.uv) * i.color; }\n",
        "ps_5_0", LShader::FragmentStage);

    m_texture = m_rhi->newTexture(LRhiTexture::RGBA8, LSize<int>(4, 4));
    m_sampler = m_rhi->newSampler(LRhiSampler::Linear, LRhiSampler::Linear,
                                  LRhiSampler::Linear, LRhiSampler::Repeat,
                                  LRhiSampler::Repeat, LRhiSampler::Repeat);
    if (!m_texture->create() || !m_sampler->create()) {
        lWarn() << "[lk3d] failed to create texture or sampler";
        return false;
    }

    m_srb = m_rhi->newShaderResourceBindings();
    m_srb->m_bindings.push_back(LRhiShaderResourceBinding::sampledTexture(
            0, LRhiShaderResourceBindingStage::Fragment, m_texture, m_sampler));
    if (!m_srb->create()) {
        lWarn() << "[lk3d] failed to create shader resource bindings";
        return false;
    }

    m_vertexShader = vertexShader;
    m_skinVertexShader = skinVertexShader;
    m_fragmentShader = fragmentShader;
    m_defaultPipeline = getPipeline(L3DPipelineKey());
    if (m_defaultPipeline == nullptr) {
        lWarn() << "[lk3d] failed to create default graphics pipeline";
        return false;
    }

    m_vertexBuffer = m_rhi->newBuffer(LRhiBuffer::Dynamic, LRhiBufferUsage::Vertex,
                                      m_maxVertices * kVertexFloats * sizeof(float));
    m_indexBuffer = m_rhi->newBuffer(LRhiBuffer::Dynamic, LRhiBufferUsage::Index,
                                     m_maxIndices * sizeof(uint16_t));
    if (!m_vertexBuffer->create() || !m_indexBuffer->create()) {
        lWarn() << "[lk3d] failed to create vertex or index buffer";
        return false;
    }

    std::vector<uint8_t> textureData(4 * 4 * 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const uint8_t *color = ((x / 2) ^ (y / 2)) == 0
                    ? reinterpret_cast<const uint8_t *>("\xff\xff\xff\xff")
                    : reinterpret_cast<const uint8_t *>("\xc0\xc0\xc0\xff");
            std::memcpy(textureData.data() + (y * 4 + x) * 4, color, 4);
        }
    }
    LRhiTextureSubresourceUploadDescription upload(textureData);
    upload.m_dataStride = 4 * 4;
    upload.m_sourceSize = LSize<int>(4, 4);
    LRhiTextureUploadDescription textureDescription(LRhiTextureUploadEntry(0, 0, upload));
    m_initialUpdates = m_rhi->newResourceUpdateBatch();
    m_initialUpdates->uploadTexture(m_texture, textureDescription);

    m_initialized = true;
    return true;
}

std::shared_ptr<LRhiGraphicsPipeline> L3DRenderer::getPipeline(const L3DPipelineKey &key)
{
    std::map<L3DPipelineKey, std::shared_ptr<LRhiGraphicsPipeline> >::iterator it =
            m_pipelineCache.find(key);
    if (it != m_pipelineCache.end()) {
        return it->second;
    }

    std::shared_ptr<LRhiGraphicsPipeline> pipeline = m_rhi->newGraphicsPipeline();
    pipeline->m_shaderResourceBindings = m_srb;
    pipeline->m_renderPassDesc = m_renderPass != nullptr
            ? m_renderPass
            : (m_swapChain != nullptr
               ? m_swapChain->newCompatibleRenderPassDescriptor() : nullptr);
    pipeline->m_shaderStages.push_back(LRhiShaderStage(
            LRhiShaderStage::Vertex, key.skinned ? m_skinVertexShader : m_vertexShader));
    pipeline->m_shaderStages.push_back(LRhiShaderStage(LRhiShaderStage::Fragment, m_fragmentShader));

    LRhiVertexInputBinding vertexBinding;
    vertexBinding.m_stride = kVertexFloats * sizeof(float);
    LRhiVertexInputAttribute positionAttribute;
    positionAttribute.m_binding = 0;
    positionAttribute.m_location = 0;
    positionAttribute.m_format = LRhiVertexInputAttribute::Float4;
    positionAttribute.m_offset = 0;
    positionAttribute.m_name = "POSITION";
    LRhiVertexInputAttribute colorAttribute;
    colorAttribute.m_binding = 0;
    colorAttribute.m_location = 1;
    colorAttribute.m_format = LRhiVertexInputAttribute::Float4;
    colorAttribute.m_offset = 4 * sizeof(float);
    colorAttribute.m_name = "COLOR";
    LRhiVertexInputAttribute uvAttribute;
    uvAttribute.m_binding = 0;
    uvAttribute.m_location = 2;
    uvAttribute.m_format = LRhiVertexInputAttribute::Float2;
    uvAttribute.m_offset = 8 * sizeof(float);
    uvAttribute.m_name = "TEXCOORD";
    pipeline->m_vertexInputLayout.m_bindings.push_back(vertexBinding);
    pipeline->m_vertexInputLayout.m_attributes.push_back(positionAttribute);
    pipeline->m_vertexInputLayout.m_attributes.push_back(colorAttribute);
    pipeline->m_vertexInputLayout.m_attributes.push_back(uvAttribute);
    if (key.skinned) {
        LRhiVertexInputAttribute weightAttribute;
        weightAttribute.m_binding = 0;
        weightAttribute.m_location = 3;
        weightAttribute.m_format = LRhiVertexInputAttribute::Float4;
        weightAttribute.m_offset = 13 * sizeof(float);
        weightAttribute.m_name = "BLENDWEIGHT";
        LRhiVertexInputAttribute indexAttribute;
        indexAttribute.m_binding = 0;
        indexAttribute.m_location = 4;
        indexAttribute.m_format = LRhiVertexInputAttribute::UInt4;
        indexAttribute.m_offset = 17 * sizeof(float);
        indexAttribute.m_name = "BLENDINDICES";
        pipeline->m_vertexInputLayout.m_attributes.push_back(weightAttribute);
        pipeline->m_vertexInputLayout.m_attributes.push_back(indexAttribute);
    }

    pipeline->m_depthTest = key.depthTest;
    pipeline->m_depthWrite = key.depthWrite;
    pipeline->m_depthOp = LRhiGraphicsPipeline::Less;

    if (key.blendMode != 0) {
        LRhiGraphicsPipeline::TargetBlend blend;
        blend.enable = true;
        if (key.blendMode == 1) {           // Alpha
            blend.srcColor = LRhiGraphicsPipeline::SrcAlpha;
            blend.dstColor = LRhiGraphicsPipeline::OneMinusSrcAlpha;
            blend.srcAlpha = LRhiGraphicsPipeline::One;
            blend.dstAlpha = LRhiGraphicsPipeline::OneMinusSrcAlpha;
        } else {                            // Additive
            blend.srcColor = LRhiGraphicsPipeline::SrcAlpha;
            blend.dstColor = LRhiGraphicsPipeline::One;
            blend.srcAlpha = LRhiGraphicsPipeline::One;
            blend.dstAlpha = LRhiGraphicsPipeline::One;
        }
        pipeline->m_targetBlends.push_back(blend);
    }

    if (key.cullMode != 0) {
        pipeline->m_cullMode = key.cullMode == 1
                ? LRhiGraphicsPipeline::Front : LRhiGraphicsPipeline::Back;
    }

    if (!pipeline->create()) {
        lWarn() << "[lk3d] failed to create pipeline for key" << key.code();
        return nullptr;
    }
    m_pipelineCache[key] = pipeline;
    return pipeline;
}

// ---- 逻辑线程：纯 CPU，无任何 RHI 调用，也不访问前端 ECS 节点 ----
L3DFrameData L3DRenderer::prepareFrame(const L3DBackendScene &scene)
{
    L3DFrameData frame;
    frame.frameNumber = m_frameCounter.fetch_add(1, std::memory_order_relaxed);
    if (!targetAvailable()) {
        return frame;
    }

    const L3DBackendFrameContext &context = scene.frameContext();
    if (!m_offscreen && context.window.expired()) {
        return frame;
    }
    frame.clearColor = context.clearColor;
    frame.viewport = context.viewport;
    frame.hasViewport = context.hasViewport;

    // 收集本帧需要上传的纹理；RHI 资源只在渲染线程创建。
    scene.visitTextures([&frame](const std::shared_ptr<L3DBackendTextureData> &texture) {
        if (texture == nullptr || texture->pixels.empty()
                || texture->width <= 0 || texture->height <= 0) {
            return;
        }
        L3DTextureUpload upload;
        upload.textureId = texture->frontId;
        upload.width = texture->width;
        upload.height = texture->height;
        upload.version = texture->version;
        upload.rgba = texture->pixels;
        frame.textureUploads.push_back(upload);
    });

    // 只从后端快照收集绘制视图（含 LayerFilter 判定）。
    std::vector<L3DRenderView> views;
    scene.visitEntities([&views, &context](const std::shared_ptr<L3DBackendEntityData> &entity) {
        if (!context.layerFilter.empty()) {
            bool matched = false;
            for (const std::wstring &layer : entity->layers) {
                if (layer == context.layerFilter) {
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                return;
            }
        }
        if (entity->mesh == nullptr || entity->mesh->vertices.empty()) {
            return;
        }
        L3DRenderView view;
        view.mesh = entity->mesh;
        view.skin = entity->skin;
        view.material = entity->material;
        view.worldMatrix = entity->worldMatrix;
        views.push_back(view);
    });

    const LSize<int> pixelSize = m_offscreen
            ? m_targetSize : m_swapChain->currentPixelSize();
    const float aspect = pixelSize.m_y > 0
            ? float(pixelSize.m_x) / float(pixelSize.m_y) : 1.0f;

    // 标准列向量管线：clip = clipCorr * projection * view * model * vertex。
    LMatrix4x4 view;
    LMatrix4x4 projection;
    if (context.hasCamera) {
        view = context.cameraViewMatrix;
        projection.perspective(context.fieldOfView, aspect,
                               context.nearPlane, context.farPlane);
    } else {
        view.translate(0.0f, 0.0f, -1.6f);
        projection.perspective(45.0f, aspect, 0.1f, 100.0f);
    }
    LMatrix4x4 clipCorr = m_rhi->clipSpaceCorrMatrix();
    if (m_rhi->isClipDepthZeroToOne()) {
        LMatrix4x4 depthFix;
        depthFix(2, 2) = 0.5f;
        depthFix(2, 3) = 0.5f;
        clipCorr = depthFix;
    }
    const LMatrix4x4 viewProjection = clipCorr * projection * view;

    frame.vertexData.resize(m_maxVertices * kVertexFloats);
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;

    for (const L3DRenderView &viewItem : views) {
        const std::vector<L3DMesh::Vertex> &source = viewItem.mesh->vertices;
        const std::vector<uint16_t> &indices = viewItem.mesh->indices;
        if (vertexCount + source.size() > m_maxVertices ||
                indexCount + indices.size() > m_maxIndices) {
            continue;
        }
        // 蒙皮矩阵的 joint world * inverseBind 已经把顶点从绑定空间带到世界空间，
        // 因此不再叠加网格节点自身的 worldMatrix（glTF 规范中该变换对蒙皮网格忽略）。
        const bool hasSkin = viewItem.skin != nullptr
                && !viewItem.skin->jointMatrices.empty();
        const LMatrix4x4 model = hasSkin ? LMatrix4x4() : viewItem.worldMatrix;
        const LMatrix4x4 mvp = viewProjection * model;
        const LVector4D tint = viewItem.material != nullptr
                ? viewItem.material->tint : LVector4D(1.0f, 1.0f, 1.0f, 1.0f);

        // 按材质状态生成批次。相邻相同状态合并为一个批次，避免频繁切换 pipeline。
        L3DPipelineKey state;
        state.skinned = hasSkin;
        if (viewItem.material != nullptr) {
            state.depthTest = viewItem.material->depthTest;
            state.depthWrite = viewItem.material->depthWrite;
            state.blendMode = viewItem.material->blendMode;
            state.cullMode = viewItem.material->cullMode;
        }
        const uint64_t batchTextureId = viewItem.material != nullptr
                ? viewItem.material->textureId : 0;
        bool merged = false;
        if (!frame.batches.empty()) {
            L3DBatch &last = frame.batches.back();
            if (!state.skinned && last.state.code() == state.code()
                    && last.textureId == batchTextureId
                    && last.firstIndex + last.indexCount == indexCount) {
                last.indexCount += uint32_t(indices.size());
                merged = true;
            }
        }
        if (!merged) {
            L3DBatch batch;
            batch.firstIndex = indexCount;
            batch.indexCount = uint32_t(indices.size());
            batch.state = state;
            batch.textureId = batchTextureId;
            if (hasSkin) {
                batch.skin.skinned = true;
                // 蒙皮矩阵已把顶点带到世界空间，因此 MVP 不再乘模型矩阵。
                batch.skin.mvp = viewProjection;
                const size_t jointCount = std::min<size_t>(
                        viewItem.skin->jointMatrices.size(), size_t(kMaxSkinJoints));
                batch.skin.jointMatrices.assign(
                        viewItem.skin->jointMatrices.begin(),
                        viewItem.skin->jointMatrices.begin() + std::ptrdiff_t(jointCount));
            }
            frame.batches.push_back(batch);
        }

        const uint32_t vertexBase = vertexCount;
        for (const L3DMesh::Vertex &vertex : source) {
            const LVector4D local(vertex.px, vertex.py, vertex.pz, vertex.pw);
            // 非蒙皮网格继续走原有 CPU 烘焙路径；蒙皮网格把局部坐标交给 VS。
            const LVector4D position = hasSkin ? local : mvp * local;
            float *dst = frame.vertexData.data() + vertexCount * kVertexFloats;
            dst[0] = position.x();
            dst[1] = position.y();
            dst[2] = position.z();
            dst[3] = position.w();
            dst[4] = vertex.r * tint.x();
            dst[5] = vertex.g * tint.y();
            dst[6] = vertex.b * tint.z();
            dst[7] = vertex.a * tint.w();
            dst[8] = vertex.u;
            dst[9] = vertex.v;
            dst[10] = vertex.nx;
            dst[11] = vertex.ny;
            dst[12] = vertex.nz;
            for (int c = 0; c < 4; ++c) {
                dst[13 + c] = vertex.jointWeights[c];
                const uint32_t jointIndex = std::min<uint32_t>(
                        vertex.jointIndices[c], uint32_t(kMaxSkinJoints - 1));
                writeUint32AsFloats(dst + 17 + c, jointIndex);
            }
            ++vertexCount;
        }
        // 索引需加上顶点基址偏移：多个网格共享一个顶点缓冲。
        for (uint16_t index : indices) {
            frame.indexData.push_back(uint16_t(vertexBase + index));
        }
        indexCount += uint32_t(indices.size());
    }

    // 调试骨架：为启用 L3DDebugSkeleton 的骨架绘制三轴标记。
    const uint32_t debugIndexStart = indexCount;
    uint32_t debugIndexCount = 0;
    scene.visitEntities([&](const std::shared_ptr<L3DBackendEntityData> &entity) {
        for (const std::shared_ptr<L3DBackendDebugSkeletonData> &debug :
             entity->debugSkeletons) {
            if (debug == nullptr) {
                continue;
            }
            const float s = debug->markerSize;
            const LVector3D localTriangles[3][3] = {
                { LVector3D(0.0f, 0.0f, 0.0f), LVector3D(s, s * 0.25f, 0.0f),
                  LVector3D(s, -s * 0.25f, 0.0f) },
                { LVector3D(0.0f, 0.0f, 0.0f), LVector3D(s * 0.25f, s, 0.0f),
                  LVector3D(-s * 0.25f, s, 0.0f) },
                { LVector3D(0.0f, 0.0f, 0.0f), LVector3D(0.0f, s * 0.25f, s),
                  LVector3D(0.0f, -s * 0.25f, s) },
            };
            const LVector4D colors[3] = {
                LVector4D(1.0f, 0.2f, 0.2f, 1.0f),
                LVector4D(0.2f, 1.0f, 0.2f, 1.0f),
                LVector4D(0.2f, 0.4f, 1.0f, 1.0f),
            };
            for (const LMatrix4x4 &jointMatrix : debug->jointMatrices) {
                for (int axis = 0; axis < 3; ++axis) {
                    if (vertexCount + 3 > m_maxVertices || indexCount + 3 > m_maxIndices) {
                        continue;
                    }
                    const uint32_t base = vertexCount;
                    for (int corner = 0; corner < 3; ++corner) {
                        const LVector3D &local = localTriangles[axis][corner];
                        const LVector4D world = jointMatrix * LVector4D(
                                local.x(), local.y(), local.z(), 1.0f);
                        const LVector4D clip = viewProjection * world;
                        writeDebugVertex(
                                frame.vertexData.data() + size_t(vertexCount) * kVertexFloats,
                                clip, colors[axis]);
                        ++vertexCount;
                    }
                    frame.indexData.push_back(uint16_t(base));
                    frame.indexData.push_back(uint16_t(base + 1));
                    frame.indexData.push_back(uint16_t(base + 2));
                    indexCount += 3;
                    debugIndexCount += 3;
                }
            }
        }
    });
    if (debugIndexCount > 0) {
        L3DBatch debugBatch;
        debugBatch.firstIndex = debugIndexStart;
        debugBatch.indexCount = debugIndexCount;
        debugBatch.state.depthWrite = false;
        frame.batches.push_back(debugBatch);
    }

    frame.vertexData.resize(size_t(vertexCount) * kVertexFloats);
    return frame;
}

void L3DRenderer::prepareAndEnqueue(const L3DBackendScene &scene)
{
    if (m_queue == nullptr || !m_renderRunning.load(std::memory_order_relaxed)) {
        return;
    }
    L3DFrameData frame = prepareFrame(scene);
    m_queue->enqueue(std::move(frame));
}

// ---- 渲染线程：全部 RHI 调用集中于此 ----
void L3DRenderer::uploadFrameBuffers(const L3DFrameData &frame)
{
    const bool hasDraw = !frame.batches.empty() && !frame.vertexData.empty()
            && !frame.indexData.empty();
    if (!hasDraw) {
        return;
    }
    char *indexDst = m_indexBuffer->beginFullDynamicBufferUpdateForCurrentFrame();
    if (indexDst != nullptr) {
        std::memcpy(indexDst, frame.indexData.data(),
                    frame.indexData.size() * sizeof(uint16_t));
    }
    m_indexBuffer->endFullDynamicBufferUpdateForCurrentFrame();

    char *vertexDst = m_vertexBuffer->beginFullDynamicBufferUpdateForCurrentFrame();
    if (vertexDst != nullptr) {
        std::memcpy(vertexDst, frame.vertexData.data(),
                    frame.vertexData.size() * sizeof(float));
    }
    m_vertexBuffer->endFullDynamicBufferUpdateForCurrentFrame();
}

void L3DRenderer::recordFrame(const L3DFrameData &frame,
                              LRhiCommandBuffer *commandBuffer,
                              const LSize<int> &pixelSize)
{
    if (commandBuffer == nullptr) {
        return;
    }
    if (m_initialUpdates != nullptr) {
        commandBuffer->resourceUpdate(m_initialUpdates);
        m_initialUpdates.reset();
    }

    if (!frame.textureUploads.empty()) {
        std::shared_ptr<LRhiResourceUpdateBatch> updates = m_rhi->newResourceUpdateBatch();
        for (const L3DTextureUpload &upload : frame.textureUploads) {
            TextureEntry &entry = m_textureCache[upload.textureId];
            if (entry.texture == nullptr) {
                entry.texture = m_rhi->newTexture(
                        LRhiTexture::RGBA8, LSize<int>(upload.width, upload.height));
                if (!entry.texture->create()) {
                    lWarn() << "[lk3d] failed to create texture" << upload.textureId;
                    entry.texture.reset();
                    continue;
                }
                entry.srb = m_rhi->newShaderResourceBindings();
                entry.srb->m_bindings.push_back(LRhiShaderResourceBinding::sampledTexture(
                        0, LRhiShaderResourceBindingStage::Fragment,
                        entry.texture, m_sampler));
                if (!entry.srb->create()) {
                    lWarn() << "[lk3d] failed to create texture srb" << upload.textureId;
                    entry.srb.reset();
                    continue;
                }
                entry.version = 0;
            }
            if (entry.version != upload.version) {
                LRhiTextureSubresourceUploadDescription desc(upload.rgba);
                desc.m_dataStride = upload.width * 4;
                desc.m_sourceSize = LSize<int>(upload.width, upload.height);
                LRhiTextureUploadDescription texDesc(LRhiTextureUploadEntry(0, 0, desc));
                updates->uploadTexture(entry.texture, texDesc);
                entry.version = upload.version;
            }
        }
        commandBuffer->resourceUpdate(updates);
    }

    auto ensureSkinBatchEntry = [&](size_t batchIndex, const L3DBatch &batch)
            -> std::shared_ptr<LRhiShaderResourceBindings> {
        if (m_skinBatchCache.size() <= batchIndex) {
            m_skinBatchCache.resize(batchIndex + 1);
        }
        SkinBatchEntry &entry = m_skinBatchCache[batchIndex];
        if (entry.uniformBuffer == nullptr) {
            entry.uniformBuffer = m_rhi->newBuffer(
                    LRhiBuffer::Dynamic, LRhiBufferUsage::Uniform,
                    kSkinConstantFloats * sizeof(float));
            if (entry.uniformBuffer == nullptr || !entry.uniformBuffer->create()) {
                lWarn() << "[lk3d] failed to create skin uniform buffer";
                entry.uniformBuffer.reset();
                return nullptr;
            }
        }
        if (entry.srb == nullptr || entry.textureId != batch.textureId) {
            std::shared_ptr<LRhiTexture> texture = m_texture;
            auto textureIt = m_textureCache.find(batch.textureId);
            if (textureIt != m_textureCache.end() && textureIt->second.texture != nullptr) {
                texture = textureIt->second.texture;
            }
            entry.srb = m_rhi->newShaderResourceBindings();
            entry.srb->m_bindings.push_back(LRhiShaderResourceBinding::sampledTexture(
                    0, LRhiShaderResourceBindingStage::Fragment, texture, m_sampler));
            entry.srb->m_bindings.push_back(LRhiShaderResourceBinding::uniformBuffer(
                    0, LRhiShaderResourceBindingStage::Vertex, entry.uniformBuffer));
            if (!entry.srb->create()) {
                lWarn() << "[lk3d] failed to create skin srb";
                entry.srb.reset();
                return nullptr;
            }
            entry.textureId = batch.textureId;
        }
        const std::vector<float> constants = buildSkinConstantData(batch.skin);
        entry.uniformBuffer->fullDynamicBufferUpdateForCurrentFrame(
                constants.data(), uint32_t(constants.size() * sizeof(float)));
        return entry.srb;
    };

    // Viewport：FrameGraph 的 L3DViewport 以归一化坐标指定绘制区域。
    // beginPass 会设置全屏 viewport，因此必须在 beginPass 之后覆盖。
    if (frame.hasViewport) {
        LRhiViewport viewport;
        viewport.m_rect = LRect<double>(
                frame.viewport.x * pixelSize.m_x,
                frame.viewport.y * pixelSize.m_y,
                frame.viewport.width * pixelSize.m_x,
                frame.viewport.height * pixelSize.m_y,
                false);
        commandBuffer->setViewport(viewport);
    }

    const bool hasDraw = !frame.batches.empty() && !frame.vertexData.empty()
            && !frame.indexData.empty();
    if (hasDraw) {
        LRhiCommandBuffer::VertexInput bindings[] = { { m_vertexBuffer, 0 } };
        commandBuffer->setVertexInput(0, 1, bindings, m_indexBuffer, 0,
                                      LRhiCommandBuffer::IndexUInt16);
        std::shared_ptr<LRhiGraphicsPipeline> currentPipeline;
        std::shared_ptr<LRhiShaderResourceBindings> currentSrb;
        for (size_t batchIndex = 0; batchIndex < frame.batches.size(); ++batchIndex) {
            const L3DBatch &batch = frame.batches[batchIndex];
            std::shared_ptr<LRhiGraphicsPipeline> pipeline = getPipeline(batch.state);
            if (pipeline == nullptr || batch.indexCount == 0) {
                continue;
            }
            std::shared_ptr<LRhiShaderResourceBindings> srb = m_srb;
            if (batch.skin.skinned) {
                srb = ensureSkinBatchEntry(batchIndex, batch);
                if (srb == nullptr) {
                    continue;
                }
            } else {
                auto textureIt = m_textureCache.find(batch.textureId);
                if (textureIt != m_textureCache.end() && textureIt->second.srb != nullptr) {
                    srb = textureIt->second.srb;
                }
            }
            if (srb != currentSrb) {
                commandBuffer->setShaderResources(srb);
                currentSrb = srb;
            }
            if (pipeline != currentPipeline) {
                commandBuffer->setGraphicsPipeline(pipeline);
                currentPipeline = pipeline;
            }
            commandBuffer->drawIndexed(batch.indexCount, 1, batch.firstIndex);
        }
    }
}

void L3DRenderer::submitFrame(const L3DFrameData &frame)
{
    if (!m_initialized || m_swapChain == nullptr) {
        return;
    }
    uploadFrameBuffers(frame);
    if (m_rhi->beginFrame(m_swapChain) != LRhi::FrameOpSuccess) {
        return;
    }
    std::shared_ptr<LRhiCommandBuffer> commandBuffer = m_swapChain->currentFrameCommandBuffer();
    if (commandBuffer == nullptr) {
        m_rhi->endFrame(m_swapChain);
        return;
    }
    commandBuffer->beginPass(m_swapChain->currentFrameRenderTarget(),
                             frame.clearColor, LRhiDepthStencilClearValue());
    recordFrame(frame, commandBuffer.get(), m_swapChain->currentPixelSize());
    commandBuffer->endPass();
    m_rhi->endFrame(m_swapChain);
    m_submittedFrames.fetch_add(1, std::memory_order_relaxed);
}

void L3DRenderer::renderExternal(const L3DBackendScene &scene,
                                 LRhiCommandBuffer *commandBuffer)
{
    if (!m_offscreen || !targetAvailable() || commandBuffer == nullptr) {
        return;
    }
    L3DFrameData frame = prepareFrame(scene);
    uploadFrameBuffers(frame);
    recordFrame(frame, commandBuffer, m_targetSize);
    m_submittedFrames.fetch_add(1, std::memory_order_relaxed);
}

void L3DRenderer::startRenderThread()
{
    if (m_renderRunning.exchange(true, std::memory_order_relaxed)) {
        return;
    }
    m_renderThread = std::thread([this] { renderThreadMain(); });
}

void L3DRenderer::stopRenderThread()
{
    if (!m_renderRunning.exchange(false, std::memory_order_relaxed)) {
        return;
    }
    if (m_queue != nullptr) {
        m_queue->wakeAll();
    }
    if (m_renderThread.joinable()) {
        m_renderThread.join();
    }
}

void L3DRenderer::renderThreadMain()
{
#ifdef _WIN32
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#endif

    while (m_renderRunning.load(std::memory_order_relaxed)) {
        L3DFrameData frame;
        if (m_queue != nullptr && m_queue->waitAndDequeue(frame)) {
            submitFrame(frame);
        }
#ifdef _WIN32
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
#endif
    }

#ifdef _WIN32
    CoUninitialize();
#endif
}

void L3DRenderer::shutdown()
{
    stopRenderThread();
    if (m_queue != nullptr) {
        m_queue->clear();
    }
    m_initialUpdates.reset();
    m_pipelineCache.clear();
    m_textureCache.clear();
    m_defaultPipeline.reset();
    m_srb.reset();
    m_sampler.reset();
    m_texture.reset();
    m_indexBuffer.reset();
    m_vertexBuffer.reset();
    m_skinBatchCache.clear();
    m_renderPass.reset();
    m_renderTarget.reset();
    m_swapChain.reset();
    m_rhi.reset();
    m_queue.reset();
    m_targetSize = LSize<int>();
    m_offscreen = false;
    m_initialized = false;
}

LK_NAMESPACE_END
