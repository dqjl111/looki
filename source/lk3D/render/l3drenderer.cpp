#include "lk3D/render/l3drenderer.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dtransform.h"
#include "lkcore/ldebug.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>

#ifdef _WIN32
#include <objbase.h>
#include <windows.h>
#endif

LK_NAMESPACE_BEGIN

namespace {

constexpr uint32_t kVertexFloats = 21;
constexpr int kMaxSkinJoints = 64;

// Globals 常量缓冲布局（float 偏移），与着色器 cbuffer 声明严格对应：
//   [0..15]   ViewProjection        [16..31]  Model
//   [32..35]  Tint                  [36..39]  CameraPos (xyz, w=1)
//   [40..43]  LightPosIntensity     [44..47]  LightColor (rgb, w=1)
//   [48..51]  MaterialDiffuse       [52..55]  MaterialAmbient (rgb, w=shininess)
//   [56..59]  MaterialSpecular      [60..63]  ShadingParams (x=model, y=skinned, z=jointCount)
//   [64..]    Palette[64]
constexpr uint32_t kViewProjectionOffset = 0;
constexpr uint32_t kModelOffset = 16;
constexpr uint32_t kTintOffset = 32;
constexpr uint32_t kCameraPosOffset = 36;
constexpr uint32_t kLightPosIntensityOffset = 40;
constexpr uint32_t kLightColorOffset = 44;
constexpr uint32_t kMaterialDiffuseOffset = 48;
constexpr uint32_t kMaterialAmbientOffset = 52;
constexpr uint32_t kMaterialSpecularOffset = 56;
constexpr uint32_t kShadingParamsOffset = 60;
constexpr uint32_t kPaletteOffset = 64;
// 1088 floats = 4352 bytes，正好是 256 字节的整数倍（D3D12 CBV 对齐要求）。
constexpr uint32_t kGlobalsFloats = kPaletteOffset + 16 * uint32_t(kMaxSkinJoints);

void writeUint32AsFloats(float *dst, uint32_t value)
{
    std::memcpy(dst, &value, sizeof(value));
}

void writeVector4(float *dst, const LVector4D &v)
{
    dst[0] = v.x();
    dst[1] = v.y();
    dst[2] = v.z();
    dst[3] = v.w();
}

void writeDebugVertex(float *dst, const LVector4D &world, const LVector4D &color)
{
    dst[0] = world.x();
    dst[1] = world.y();
    dst[2] = world.z();
    dst[3] = 1.0f;
    dst[4] = color.x();
    dst[5] = color.y();
    dst[6] = color.z();
    dst[7] = color.w();
    dst[8] = 0.0f;
    dst[9] = 0.0f;
    dst[10] = 0.0f;
    dst[11] = 1.0f;
    dst[12] = 0.0f;
    dst[13] = 1.0f;
    dst[14] = 0.0f;
    dst[15] = 0.0f;
    dst[16] = 0.0f;
    writeUint32AsFloats(dst + 17, 0);
    writeUint32AsFloats(dst + 18, 0);
    writeUint32AsFloats(dst + 19, 0);
    writeUint32AsFloats(dst + 20, 0);
}

// 构造单个批次的 Globals 常量数据（行主序矩阵，与 HLSL row_major 对应）。
std::vector<float> buildBatchConstants(const LMatrix4x4 &viewProjection,
                                       const LMatrix4x4 &model,
                                       const LVector4D &tint,
                                       const L3DBackendMaterialData *material,
                                       const LVector4D &cameraPos,
                                       const L3DBackendFrameContext &context,
                                       const std::vector<LMatrix4x4> *jointMatrices)
{
    std::vector<float> data(kGlobalsFloats, 0.0f);
    viewProjection.copyDataTo(data.data() + kViewProjectionOffset);
    model.copyDataTo(data.data() + kModelOffset);
    writeVector4(data.data() + kTintOffset, tint);
    writeVector4(data.data() + kCameraPosOffset, cameraPos);

    if (context.hasLight) {
        data[kLightPosIntensityOffset + 0] = context.lightPosition.x();
        data[kLightPosIntensityOffset + 1] = context.lightPosition.y();
        data[kLightPosIntensityOffset + 2] = context.lightPosition.z();
        data[kLightPosIntensityOffset + 3] = context.lightIntensity;
        data[kLightColorOffset + 0] = context.lightColor.x();
        data[kLightColorOffset + 1] = context.lightColor.y();
        data[kLightColorOffset + 2] = context.lightColor.z();
        data[kLightColorOffset + 3] = 1.0f;
    }

    LVector4D diffuse(1.0f, 1.0f, 1.0f, 1.0f);
    LVector4D ambient(0.15f, 0.15f, 0.15f, 1.0f);
    LVector4D specular(1.0f, 1.0f, 1.0f, 1.0f);
    float shininess = 150.0f;
    float shadingModel = 0.0f;
    if (material != nullptr) {
        diffuse = material->diffuse;
        ambient = material->ambient;
        specular = material->specular;
        shininess = material->shininess;
        shadingModel = material->shadingModel != 0 ? 1.0f : 0.0f;
    }
    writeVector4(data.data() + kMaterialDiffuseOffset, diffuse);
    data[kMaterialAmbientOffset + 0] = ambient.x();
    data[kMaterialAmbientOffset + 1] = ambient.y();
    data[kMaterialAmbientOffset + 2] = ambient.z();
    data[kMaterialAmbientOffset + 3] = shininess;
    writeVector4(data.data() + kMaterialSpecularOffset, specular);
    data[kShadingParamsOffset + 0] = shadingModel;
    data[kShadingParamsOffset + 1] = jointMatrices != nullptr ? 1.0f : 0.0f;

    uint32_t jointCount = 0;
    if (jointMatrices != nullptr) {
        jointCount = uint32_t(std::min<size_t>(jointMatrices->size(), size_t(kMaxSkinJoints)));
        for (uint32_t i = 0; i < jointCount; ++i) {
            (*jointMatrices)[i].copyDataTo(data.data() + kPaletteOffset + i * 16);
        }
    }
    data[kShadingParamsOffset + 2] = float(jointCount);
    return data;
}

// 供 VS/PS 共用的 cbuffer 声明。row_major 与 LMatrix4x4::copyDataTo 的行主序输出匹配，
// 着色器内统一用 mul(Matrix, vector) 做列向量变换。
const char *kGlobalsCbuffer =
        "cbuffer Globals : register(b0) {\n"
        "    row_major float4x4 ViewProjection;\n"
        "    row_major float4x4 Model;\n"
        "    float4 Tint;\n"
        "    float4 CameraPos;\n"
        "    float4 LightPosIntensity;\n"
        "    float4 LightColor;\n"
        "    float4 MaterialDiffuse;\n"
        "    float4 MaterialAmbient;\n"
        "    float4 MaterialSpecular;\n"
        "    float4 ShadingParams;\n"
        "    row_major float4x4 Palette[64];\n"
        "};\n";

const char *kVSOutDecl =
        "struct VSOut {\n"
        "    float4 pos : SV_Position;\n"
        "    float4 color : COLOR;\n"
        "    float2 uv : TEXCOORD0;\n"
        "    float3 worldPos : TEXCOORD1;\n"
        "    float3 normal : TEXCOORD2;\n"
        "};\n";

const char *kVertexMain =
        "VSOut main(VSIn v) {\n"
        "    VSOut o;\n"
        "    float4 worldPos = mul(Model, float4(v.pos.xyz, 1.0));\n"
        "    o.pos = mul(ViewProjection, worldPos);\n"
        "    o.worldPos = worldPos.xyz;\n"
        "    o.normal = normalize(mul(Model, float4(v.normal, 0.0)).xyz + float3(0.0, 0.0, 1e-8));\n"
        "    o.color = v.color * Tint;\n"
        "    o.uv = v.uv;\n"
        "    return o;\n"
        "}\n";

const char *kVertexShaderBody =
        "struct VSIn {\n"
        "    float4 pos : POSITION;\n"
        "    float4 color : COLOR;\n"
        "    float2 uv : TEXCOORD0;\n"
        "    float3 normal : NORMAL;\n"
        "};\n";

const char *kSkinVertexShaderBody =
        "struct VSIn {\n"
        "    float4 pos : POSITION;\n"
        "    float4 color : COLOR;\n"
        "    float2 uv : TEXCOORD0;\n"
        "    float3 normal : NORMAL;\n"
        "    float4 weights : BLENDWEIGHT;\n"
        "    uint4 indices : BLENDINDICES;\n"
        "};\n";

const char *kSkinVertexMain =
        "VSOut main(VSIn v) {\n"
        "    VSOut o;\n"
        "    uint jointCount = (uint)ShadingParams.z;\n"
        "    float4 worldPos = float4(0.0, 0.0, 0.0, 0.0);\n"
        "    float3 normal = float3(0.0, 0.0, 0.0);\n"
        "    [unroll] for (int k = 0; k < 4; ++k) {\n"
        "        if (v.weights[k] > 0.0f && v.indices[k] < jointCount) {\n"
        "            worldPos += mul(Palette[v.indices[k]], v.pos) * v.weights[k];\n"
        "            normal += mul(Palette[v.indices[k]], float4(v.normal, 0.0)).xyz * v.weights[k];\n"
        "        }\n"
        "    }\n"
        "    if (dot(v.weights, float4(1.0, 1.0, 1.0, 1.0)) <= 0.0001f) {\n"
        "        worldPos = v.pos;\n"
        "        normal = v.normal;\n"
        "    }\n"
        "    worldPos.w = 1.0;\n"
        "    o.pos = mul(ViewProjection, worldPos);\n"
        "    o.worldPos = worldPos.xyz;\n"
        "    o.normal = normalize(normal + float3(0.0, 0.0, 1e-8));\n"
        "    o.color = v.color * Tint;\n"
        "    o.uv = v.uv;\n"
        "    return o;\n"
        "}\n";

const char *kFragmentShaderBody =
        "Texture2D<float4> tex : register(t0);\n"
        "SamplerState samp : register(s0);\n"
        "struct PSIn {\n"
        "    float4 pos : SV_Position;\n"
        "    float4 color : COLOR;\n"
        "    float2 uv : TEXCOORD0;\n"
        "    float3 worldPos : TEXCOORD1;\n"
        "    float3 normal : TEXCOORD2;\n"
        "};\n"
        "float4 main(PSIn i) : SV_Target {\n"
        "    float4 base = tex.Sample(samp, i.uv) * i.color * MaterialDiffuse;\n"
        "    if (ShadingParams.x > 0.5) {\n"
        "        float3 N = normalize(i.normal);\n"
        "        float3 Lvec = LightPosIntensity.xyz - i.worldPos;\n"
        "        float3 L = Lvec / max(length(Lvec), 1e-5);\n"
        "        float ndl = saturate(dot(N, L));\n"
        "        float3 V = normalize(CameraPos.xyz - i.worldPos);\n"
        "        float3 H = normalize(L + V);\n"
        "        float spec = ndl > 0.0001 ? pow(saturate(dot(N, H)), max(MaterialAmbient.w, 1.0)) : 0.0;\n"
        "        float3 lightRgb = LightColor.rgb * LightPosIntensity.w;\n"
        "        float3 ambientTerm = base.rgb * MaterialAmbient.rgb;\n"
        "        float3 diffuseTerm = base.rgb * ndl;\n"
        "        float3 specularTerm = MaterialSpecular.rgb * spec;\n"
        "        float3 lit = ambientTerm + (diffuseTerm + specularTerm) * lightRgb;\n"
        "        return float4(lit, base.a);\n"
        "    }\n"
        "    return base;\n"
        "}\n";

// HLSL 源码交给 RHI 统一编译：D3D12 优先 DXC(SM6)，失败回退 FXC(SM5)；D3D11 走 FXC(SM5)。
LShader makeHlslShader(const std::string &source, LShader::Stage stage)
{
    LShader result;
    LShaderKey key(LShader::HlslShader, LShader::StandardShader);
    std::shared_ptr<LShaderCode> shaderCode = std::make_shared<LShaderCode>();
    shaderCode->m_shader.assign(source.begin(), source.end());
    const char *entry = "main";
    shaderCode->m_entryPoint.assign(entry, entry + 4);
    shaderCode->m_entryPoint.push_back(0);
    result.m_stage = stage;
    result.m_shaders[key] = shaderCode;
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
    const std::string globals(kGlobalsCbuffer);
    const LShader vertexShader = makeHlslShader(
            globals + kVertexShaderBody + kVSOutDecl + kVertexMain, LShader::VertexStage);
    const LShader skinVertexShader = makeHlslShader(
            globals + kSkinVertexShaderBody + kVSOutDecl + kSkinVertexMain, LShader::VertexStage);
    const LShader fragmentShader = makeHlslShader(
            std::string(kGlobalsCbuffer) + kFragmentShaderBody, LShader::FragmentStage);

    m_texture = m_rhi->newTexture(LRhiTexture::RGBA8, LSize<int>(4, 4));
    m_sampler = m_rhi->newSampler(LRhiSampler::Linear, LRhiSampler::Linear,
                                  LRhiSampler::Linear, LRhiSampler::Repeat,
                                  LRhiSampler::Repeat, LRhiSampler::Repeat);
    if (!m_texture->create() || !m_sampler->create()) {
        lWarn() << "[lk3d] failed to create texture or sampler";
        return false;
    }

    m_defaultUniformBuffer = m_rhi->newBuffer(LRhiBuffer::Dynamic, LRhiBufferUsage::Uniform,
                                              kGlobalsFloats * sizeof(float));
    if (m_defaultUniformBuffer == nullptr || !m_defaultUniformBuffer->create()) {
        lWarn() << "[lk3d] failed to create default uniform buffer";
        return false;
    }
    {
        std::vector<float> defaultConstants(kGlobalsFloats, 0.0f);
        LMatrix4x4().copyDataTo(defaultConstants.data() + kViewProjectionOffset);
        LMatrix4x4().copyDataTo(defaultConstants.data() + kModelOffset);
        defaultConstants[kMaterialDiffuseOffset + 0] = 1.0f;
        defaultConstants[kMaterialDiffuseOffset + 1] = 1.0f;
        defaultConstants[kMaterialDiffuseOffset + 2] = 1.0f;
        defaultConstants[kMaterialDiffuseOffset + 3] = 1.0f;
        m_defaultUniformBuffer->fullDynamicBufferUpdateForCurrentFrame(
                defaultConstants.data(),
                uint32_t(defaultConstants.size() * sizeof(float)));
    }

    m_srb = m_rhi->newShaderResourceBindings();
    m_srb->m_bindings.push_back(LRhiShaderResourceBinding::uniformBuffer(
            0, LRhiShaderResourceBindingStage::Vertex | LRhiShaderResourceBindingStage::Fragment,
            m_defaultUniformBuffer));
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

    // D3D11 把 m_location 当作语义索引、D3D12 直接解析 m_name；
    // 统一让 m_name 带完整语义名并把 location 置 0，两个后端都与 HLSL 声明一致。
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
    colorAttribute.m_location = 0;
    colorAttribute.m_format = LRhiVertexInputAttribute::Float4;
    colorAttribute.m_offset = 4 * sizeof(float);
    colorAttribute.m_name = "COLOR";
    LRhiVertexInputAttribute uvAttribute;
    uvAttribute.m_binding = 0;
    uvAttribute.m_location = 0;
    uvAttribute.m_format = LRhiVertexInputAttribute::Float2;
    uvAttribute.m_offset = 8 * sizeof(float);
    uvAttribute.m_name = "TEXCOORD";
    LRhiVertexInputAttribute normalAttribute;
    normalAttribute.m_binding = 0;
    normalAttribute.m_location = 0;
    normalAttribute.m_format = LRhiVertexInputAttribute::Float3;
    normalAttribute.m_offset = 10 * sizeof(float);
    normalAttribute.m_name = "NORMAL";
    pipeline->m_vertexInputLayout.m_bindings.push_back(vertexBinding);
    pipeline->m_vertexInputLayout.m_attributes.push_back(positionAttribute);
    pipeline->m_vertexInputLayout.m_attributes.push_back(colorAttribute);
    pipeline->m_vertexInputLayout.m_attributes.push_back(uvAttribute);
    pipeline->m_vertexInputLayout.m_attributes.push_back(normalAttribute);
    if (key.skinned) {
        LRhiVertexInputAttribute weightAttribute;
        weightAttribute.m_binding = 0;
        weightAttribute.m_location = 0;
        weightAttribute.m_format = LRhiVertexInputAttribute::Float4;
        weightAttribute.m_offset = 13 * sizeof(float);
        weightAttribute.m_name = "BLENDWEIGHT";
        LRhiVertexInputAttribute indexAttribute;
        indexAttribute.m_binding = 0;
        indexAttribute.m_location = 0;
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
    const LMatrix4x4 clipCorr = m_rhi->clipSpaceCorrMatrix();
    const LMatrix4x4 viewProjection = clipCorr * projection * view;
    const LMatrix4x4 inverseView = view.inverted();
    const LVector4D cameraColumn = inverseView.column(3);
    const LVector4D cameraPos(cameraColumn.x(), cameraColumn.y(), cameraColumn.z(), 1.0f);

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
        const LVector4D tint = viewItem.material != nullptr
                ? viewItem.material->tint : LVector4D(1.0f, 1.0f, 1.0f, 1.0f);

        // 每个绘制实体生成一个独立批次：材质参数、模型矩阵与蒙皮调色板都写入
        // 该批次专属的常量缓冲，因此不再跨实体合并批次。
        L3DBatch batch;
        batch.firstIndex = indexCount;
        batch.indexCount = uint32_t(indices.size());
        batch.state.skinned = hasSkin;
        batch.textureId = viewItem.material != nullptr ? viewItem.material->textureId : 0;
        if (viewItem.material != nullptr) {
            batch.state.depthTest = viewItem.material->depthTest;
            batch.state.depthWrite = viewItem.material->depthWrite;
            batch.state.blendMode = viewItem.material->blendMode;
            batch.state.cullMode = viewItem.material->cullMode;
        }
        if (hasSkin) {
            batch.skin.skinned = true;
            batch.skin.mvp = viewProjection;
            const size_t jointCount = std::min<size_t>(
                    viewItem.skin->jointMatrices.size(), size_t(kMaxSkinJoints));
            batch.skin.jointMatrices.assign(
                    viewItem.skin->jointMatrices.begin(),
                    viewItem.skin->jointMatrices.begin() + std::ptrdiff_t(jointCount));
            batch.constants = buildBatchConstants(viewProjection, model, tint,
                    viewItem.material.get(), cameraPos, context,
                    &viewItem.skin->jointMatrices);
        } else {
            batch.constants = buildBatchConstants(viewProjection, model, tint,
                    viewItem.material.get(), cameraPos, context, nullptr);
        }
        frame.batches.push_back(batch);

        const uint32_t vertexBase = vertexCount;
        for (const L3DMesh::Vertex &vertex : source) {
            // 统一写模型局部坐标，由顶点着色器完成 MVP 与（可选）GPU 蒙皮。
            float *dst = frame.vertexData.data() + vertexCount * kVertexFloats;
            dst[0] = vertex.px;
            dst[1] = vertex.py;
            dst[2] = vertex.pz;
            dst[3] = vertex.pw;
            dst[4] = vertex.r;
            dst[5] = vertex.g;
            dst[6] = vertex.b;
            dst[7] = vertex.a;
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
                        writeDebugVertex(
                                frame.vertexData.data() + size_t(vertexCount) * kVertexFloats,
                                world, colors[axis]);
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
        debugBatch.constants = buildBatchConstants(viewProjection, LMatrix4x4(),
                LVector4D(1.0f, 1.0f, 1.0f, 1.0f), nullptr, cameraPos, context, nullptr);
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
                              std::shared_ptr<LRhiCommandBuffer> commandBuffer,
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

    // 每个批次绑定独立 SRB：b0 常量（MVP/Model/材质/光照/蒙皮调色板）+ t0 纹理。
    auto ensureBatchEntry = [&](size_t batchIndex, const L3DBatch &batch)
            -> std::shared_ptr<LRhiShaderResourceBindings> {
        if (m_batchCache.size() <= batchIndex) {
            m_batchCache.resize(batchIndex + 1);
        }
        BatchEntry &entry = m_batchCache[batchIndex];
        if (entry.uniformBuffer == nullptr) {
            entry.uniformBuffer = m_rhi->newBuffer(
                    LRhiBuffer::Dynamic, LRhiBufferUsage::Uniform,
                    kGlobalsFloats * sizeof(float));
            if (entry.uniformBuffer == nullptr || !entry.uniformBuffer->create()) {
                lWarn() << "[lk3d] failed to create batch uniform buffer";
                entry.uniformBuffer.reset();
                return nullptr;
            }
        }
        std::shared_ptr<LRhiTexture> texture = m_texture;
        auto textureIt = m_textureCache.find(batch.textureId);
        const bool hasTexture = textureIt != m_textureCache.end()
                && textureIt->second.texture != nullptr
                && textureIt->second.srb != nullptr;
        if (hasTexture) {
            texture = textureIt->second.texture;
        }
        if (entry.srb == nullptr || entry.textureId != batch.textureId
                || entry.hasTexture != hasTexture) {
            entry.srb = m_rhi->newShaderResourceBindings();
            entry.srb->m_bindings.push_back(LRhiShaderResourceBinding::uniformBuffer(
                    0, LRhiShaderResourceBindingStage::Vertex
                    | LRhiShaderResourceBindingStage::Fragment, entry.uniformBuffer));
            entry.srb->m_bindings.push_back(LRhiShaderResourceBinding::sampledTexture(
                    0, LRhiShaderResourceBindingStage::Fragment, texture, m_sampler));
            if (!entry.srb->create()) {
                lWarn() << "[lk3d] failed to create batch srb";
                entry.srb.reset();
                return nullptr;
            }
            entry.textureId = batch.textureId;
            entry.hasTexture = hasTexture;
        }
        if (!batch.constants.empty()) {
            entry.uniformBuffer->fullDynamicBufferUpdateForCurrentFrame(
                    batch.constants.data(),
                    uint32_t(batch.constants.size() * sizeof(float)));
        }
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
        // D3D12 的根签名由当前管线决定、顶点缓冲步长取自当前管线输入布局，
        // 因此必须先绑定管线，再设置顶点输入与着色器资源。
        std::shared_ptr<LRhiGraphicsPipeline> currentPipeline;
        std::shared_ptr<LRhiShaderResourceBindings> currentSrb;
        for (const L3DBatch &batch : frame.batches) {
            if (batch.indexCount == 0) {
                continue;
            }
            currentPipeline = getPipeline(batch.state);
            if (currentPipeline != nullptr) {
                break;
            }
        }
        if (currentPipeline != nullptr) {
            commandBuffer->setGraphicsPipeline(currentPipeline);
            LRhiCommandBuffer::VertexInput bindings[] = { { m_vertexBuffer, 0 } };
            commandBuffer->setVertexInput(0, 1, bindings, m_indexBuffer, 0,
                                          LRhiCommandBuffer::IndexUInt16);
            for (size_t batchIndex = 0; batchIndex < frame.batches.size(); ++batchIndex) {
                const L3DBatch &batch = frame.batches[batchIndex];
                if (batch.indexCount == 0) {
                    continue;
                }
                std::shared_ptr<LRhiGraphicsPipeline> pipeline = getPipeline(batch.state);
                if (pipeline == nullptr) {
                    continue;
                }
                std::shared_ptr<LRhiShaderResourceBindings> srb =
                        ensureBatchEntry(batchIndex, batch);
                if (srb == nullptr) {
                    continue;
                }
                if (pipeline != currentPipeline) {
                    commandBuffer->setGraphicsPipeline(pipeline);
                    currentPipeline = pipeline;
                }
                if (srb != currentSrb) {
                    commandBuffer->setShaderResources(srb);
                    currentSrb = srb;
                }
                commandBuffer->drawIndexed(batch.indexCount, 1, batch.firstIndex);
            }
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
    recordFrame(frame, commandBuffer, m_swapChain->currentPixelSize());
    commandBuffer->endPass();
    m_rhi->endFrame(m_swapChain);
    m_submittedFrames.fetch_add(1, std::memory_order_relaxed);
}

void L3DRenderer::renderExternal(const L3DBackendScene &scene,
                                 std::shared_ptr<LRhiCommandBuffer> commandBuffer)
{
    if (!m_offscreen || !targetAvailable() || commandBuffer == nullptr
            || m_renderTarget == nullptr) {
        return;
    }
    L3DFrameData frame = prepareFrame(scene);
    uploadFrameBuffers(frame);
    // LRhiWidget::paintEvent 只发起了 beginOffscreenFrame，没有 beginPass；
    // 离屏渲染通道由这里自己开启/结束。
    commandBuffer->beginPass(m_renderTarget, frame.clearColor, LRhiDepthStencilClearValue());
    recordFrame(frame, commandBuffer, m_targetSize);
    commandBuffer->endPass();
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
    m_defaultUniformBuffer.reset();
    m_sampler.reset();
    m_texture.reset();
    m_indexBuffer.reset();
    m_vertexBuffer.reset();
    m_batchCache.clear();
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
