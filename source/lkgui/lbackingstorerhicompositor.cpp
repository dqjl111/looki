#include "lkgui/lbackingstorerhicompositor.h"
#include "lkcore/io/lcbor.h"

LK_NAMESPACE_BEGIN
static const int UBUF_SIZE = 120;

enum class SourceTransformOrigin {
    BottomLeft,
    TopLeft
};

static LMatrix3x3 sourceTransform(const LRect<double> &subTexture,
                                  const LSize<int> &textureSize,
                                  SourceTransformOrigin origin)
{
    double x_scale = subTexture.m_width / textureSize.width();
    double y_scale = subTexture.m_height / textureSize.height();

    const LPoint<double> topLeft = subTexture.topLeft();
    double x_translate = topLeft.m_x / textureSize.width();
    double y_translate = topLeft.m_y / textureSize.height();

    if (origin == SourceTransformOrigin::TopLeft) {
        y_scale = -y_scale;
        y_translate = 1 - y_translate;
    }

    LMatrix3x3 matrix;
    matrix(0,2) = x_translate;
    matrix(1,2) = y_translate;

    matrix(0,0) = x_scale;
    matrix(1,1) = y_scale;

    return matrix;
}

static LMatrix4x4 targetTransform(const LRect<double> &target, const LRect<int> &viewport, bool invertY)
{
    double x_scale = target.width() / viewport.width();
    double y_scale = target.height() / viewport.height();

    const LPoint<double> relative_to_viewport(target.m_x-viewport.m_x, target.m_y-viewport.m_y);
    double x_translate = x_scale - 1 + ((relative_to_viewport.m_x / viewport.width()) * 2);
    double y_translate;
    if (invertY)
        y_translate = y_scale - 1 + ((relative_to_viewport.m_y / viewport.height()) * 2);
    else
        y_translate = -y_scale + 1 - ((relative_to_viewport.m_y / viewport.height()) * 2);

    LMatrix4x4 matrix;
    matrix(0,3) = x_translate;
    matrix(1,3) = y_translate;

    matrix(0,0) = x_scale;
    matrix(1,1) = (invertY ? -1.0 : 1.0) * y_scale;

    return matrix;
}


static inline LRect<int> toBottomLeftRect(const LRect<int> &topLeftRect, int windowHeight)
{
    return LRect<int>(topLeftRect.m_x, windowHeight - topLeftRect.m_y - topLeftRect.m_height,
                 topLeftRect.width(), topLeftRect.height(), false);
}


static inline LRect<int> scaledRect(const LRect<int> &rect, double factor)
{
    return LRect<int>(rect.topLeft() * factor, rect.size() * factor);
}

static inline LPoint<int> scaledOffset(const LPoint<int> &pt, double factor)
{
    return pt * factor;
}

static std::shared_ptr<LRegion> scaledDirtyRegion(const std::shared_ptr<LRegion> region, double factor, const LPoint<int> &offset)
{
    if (region==nullptr || (offset.isNull() && factor <= 1)){
        return region;
    }

    std::shared_ptr<LRegion> deviceRegion = std::make_shared<LRegion>();
    std::vector<LRect<int>> rects;
    rects.reserve(region->rectCount());
    // Add 1x1 to the size since this is specifically for dirty regions for
    // toTexture(), so a slightly bigger size is not an issue in any case. This
    // fixes not uploading the last line/column in with non-integer high dpi
    // scale factors such as 1.25.
    for (const LRect<int> &rect : *region){
        rects.push_back(scaledRect(rect.translated(offset), factor).adjusted(0, 0, 1, 1));
    }
    deviceRegion->setRects(rects.data(), rects.size());
    return deviceRegion;
}

static void updateMatrix3x3(std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates, std::shared_ptr<LRhiBuffer> ubuf, const LMatrix3x3 &m)
{
    // mat3 is still 4 floats per column in the uniform buffer (but there is no
    // 4th column), so 48 bytes altogether, not 36 or 64.

    float f[12];
    const float *src = static_cast<const float *>(m.constData());
    float *dst = f;
    memcpy(dst, src, 3 * sizeof(float));
    memcpy(dst + 4, src + 3, 3 * sizeof(float));
    memcpy(dst + 8, src + 6, 3 * sizeof(float));

    resourceUpdates->updateDynamicBuffer(ubuf, 64, 48, f);
}



enum class PipelineBlend {
    None,
    Alpha,
    PremulAlpha
};

static const std::string vertexHlsl =
    "struct VSIn { float4 pos : POSITION; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
    "struct VSOut { float4 pos : SV_Position; float4 color : COLOR; float2 uv : TEXCOORD0; };\n"
    "VSOut main(VSIn i) { VSOut o; o.pos = i.pos; o.color = i.color; o.uv = i.uv; return o; }\n";

static LShader backstoreVertexShader(){
    static LShader vertexShader;
    if(!vertexShader.isValid()){
        vertexShader.m_stage = LShader::VertexStage;
    }
    return vertexShader;
}



static LShader backstoreFragmentShader(){
    static LShader fragShader;
    if(!fragShader.isValid()){
        fragShader.m_stage = LShader::FragmentStage;

        auto shaderCode = std::make_shared<LShaderCode>();
        // const uint8_t *begin = static_cast<const uint8_t *>(code->GetBufferPointer());
        // shaderCode->m_shader.assign(begin, begin + code->GetBufferSize());
        // const char *entry = "main";
        // shaderCode->m_entryPoint.assign(entry, entry + 4);
        // code->Release();

        LShaderKey key;
        key.m_source = LShader::DxbcShader;
        key.m_variant = LShader::StandardShader;
        fragShader.m_shaders[key] = shaderCode;
    }
    return fragShader;
}


static std::shared_ptr<LRhiGraphicsPipeline> createGraphicsPipeline(std::shared_ptr<LRhi> rhi,
                                                    std::shared_ptr<LRhiShaderResourceBindings> srb,
                                                    std::shared_ptr<LRhiRenderPassDescriptor> rpDesc,
                                                    PipelineBlend blend)
{
    std::shared_ptr<LRhiGraphicsPipeline> ps = rhi->newGraphicsPipeline();

    switch (blend) {
    case PipelineBlend::Alpha:
    {
        LRhiGraphicsPipeline::TargetBlend blend;
        blend.enable = true;
        blend.srcColor = LRhiGraphicsPipeline::SrcAlpha;
        blend.dstColor = LRhiGraphicsPipeline::OneMinusSrcAlpha;
        blend.srcAlpha = LRhiGraphicsPipeline::One;
        blend.dstAlpha = LRhiGraphicsPipeline::One;
        ps->m_targetBlends = {blend};
    }
    break;
    case PipelineBlend::PremulAlpha:
    {
        LRhiGraphicsPipeline::TargetBlend blend;
        blend.enable = true;
        blend.srcColor = LRhiGraphicsPipeline::One;
        blend.dstColor = LRhiGraphicsPipeline::OneMinusSrcAlpha;
        blend.srcAlpha = LRhiGraphicsPipeline::One;
        blend.dstAlpha = LRhiGraphicsPipeline::One;
        ps->m_targetBlends = { blend };
    }
    break;
    default:
        break;
    }

    ps->m_shaderStages = {
        { LRhiShaderStage::Vertex, rhi->guiVertexShader() },
        { LRhiShaderStage::Fragment, rhi->guiFragmentShader() }
    };
    LRhiVertexInputLayout inputLayout;
    inputLayout.m_bindings = { { 5 * sizeof(float) } };
    inputLayout.m_attributes = {
        { 0, 0, LRhiVertexInputAttribute::Float3, 0 },
        { 0, 1, LRhiVertexInputAttribute::Float2, uint32_t(3 * sizeof(float)) }
    };
    ps->m_vertexInputLayout = inputLayout;
    ps->m_shaderResourceBindings = srb;
    ps->m_renderPassDesc  = rpDesc;

    if (!ps->create()) {
        lWarn() << "LBackingStoreDefaultCompositor: Failed to build graphics pipeline";
        return nullptr;
    }
    return ps;
}

static bool prepareDrawForRenderToTextureWidget(const LRhiBackingStoreInfo& info,
                                                std::shared_ptr<LWindow> window,
                                                const LRect<int> &deviceWindowRect,
                                                const LPoint<int> &offset,
                                                bool invertTargetY,
                                                bool invertSource,
                                                LMatrix4x4 *target,
                                                LMatrix3x3 *source)
{
    if (info.clipRect.isEmpty()){
        return false;
    }

    LRect<int> rectInWindow = info.rect;
    // relative to the TLW, not necessarily our window (if the flush is for a native child widget), have to adjust
    rectInWindow.translate(-offset);

    const LRect<int> clippedRectInWindow = rectInWindow & info.clipRect.translated(rectInWindow.topLeft());
    const LRect<int> srcRect = toBottomLeftRect(info.clipRect, rectInWindow.height());

    *target = targetTransform(scaledRect(clippedRectInWindow, window->devicePixelRatio()).toRectF(),
                              deviceWindowRect,
                              invertTargetY);

    *source = sourceTransform(scaledRect(srcRect, window->devicePixelRatio()).toRectF(),
                              scaledRect(rectInWindow, window->devicePixelRatio()).size(),
                              invertSource ? SourceTransformOrigin::TopLeft : SourceTransformOrigin::BottomLeft);

    return true;
}


LBackingStoreRhiCompositor::LBackingStoreRhiCompositor() {
    m_textureQuadData.reserve(8);
}

void LBackingStoreRhiCompositor::reset()
{

}

std::shared_ptr<LRhiTexture> LBackingStoreRhiCompositor::toTexture(const std::shared_ptr<LPlatformBackingStore> backingStore,
                                                                   std::shared_ptr<LRhi> rhi,
                                                                   std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                                                                   const std::shared_ptr<LRegion> dirtyRegion,
                                                                   LPlatformBackingStore::TextureFlags *flags) const
{
    return toTexture(backingStore->toImage(), rhi, resourceUpdates, dirtyRegion, flags);
}

std::shared_ptr<LRhiTexture> LBackingStoreRhiCompositor::toTexture(const std::shared_ptr<LImage> sourceImage,
                                                                   std::shared_ptr<LRhi> rhi,
                                                                   std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                                                                   const std::shared_ptr<LRegion> dirtyRegion,
                                                                   LPlatformBackingStore::TextureFlags *flags) const
{
    if (!m_rhi) {
        m_rhi = rhi;
    } else if (m_rhi != rhi) {
        lWarn() << "LBackingStoreRhiCompositor: the LRhi has changed unexpectedly, this should not happen";
        return nullptr;
    }

    std::shared_ptr<LImage> image = sourceImage;
    bool needsConversion = false;
    if(image != nullptr){
        *flags = 0;
        switch (image->format()) {
        case LImage::Format::ARGB32Premultiplied:
            *flags |= LPlatformTextureFlag::TexturePremultiplied;
            _FALLTHROUGH;
        case LImage::Format::RGB32:
        case LImage::Format::ARGB32:
            *flags |= LPlatformTextureFlag::TextureSwizzle;
            break;
        case LImage::Format::ABGR32Premultiplied:
            *flags |= LPlatformTextureFlag::TexturePremultiplied;
            _FALLTHROUGH;
        case LImage::Format::XBGR32:
        case LImage::Format::ABGR32:
            break;
        case LImage::Format::BGR30:
        case LImage::Format::A2BGR30Premultiplied:
            // no fast path atm
            needsConversion = true;
            break;
        case LImage::Format::RGB30:
        case LImage::Format::A2RGB30Premultiplied:
            // no fast path atm
            needsConversion = true;
            break;
        default:
            needsConversion = true;
            break;
        }

        if (image->size().isEmpty()){
            return nullptr;
        }
    }else{
        return nullptr;
    }


    const bool resized = (m_texture== nullptr) || m_texture->m_pixelSize != image->size();
    if ((dirtyRegion==nullptr || dirtyRegion->isEmpty()) && !resized){
        return m_texture;
    }

    if (needsConversion){
        image = image->convertToFormat(LImage::Format::ABGR32);
    }else{
        image->toOwnData();
    }

    if (resized) {
        if (m_texture == nullptr){
            m_texture = rhi->newTexture(LRhiTexture::RGBA8, image->size());
        }else{
            m_texture->m_pixelSize = image->size();
        }
        m_texture->create();
        resourceUpdates->uploadTexture(m_texture, image);
    } else {
        LRect<int> imageRect = image->rect();
        LRect<int> rect = dirtyRegion->boundingRect() & imageRect;
        LRhiTextureSubresourceUploadDescription subresDesc(image);
        subresDesc.m_sourceTopLeft = rect.topLeft();
        subresDesc.m_sourceSize = rect.size();
        subresDesc.m_destinationTopLeft = rect.topLeft();
        LRhiTextureUploadDescription uploadDesc(LRhiTextureUploadEntry(0, 0, subresDesc));
        resourceUpdates->uploadTexture(m_texture, uploadDesc);
    }
    return m_texture;
}

LBackingStoreRhiCompositor::PerQuadData LBackingStoreRhiCompositor::createPerQuadData(std::shared_ptr<LRhiTexture> texture, std::shared_ptr<LRhiTexture> textureExtra)
{
    PerQuadData d;

    d.ubuf = m_rhi->newBuffer(LRhiBuffer::Dynamic, LRhiBufferUsage::Uniform, UBUF_SIZE);
    if (!d.ubuf->create()){
        lWarn() << "LBackingStoreRhiCompositor: Failed to create uniform buffer";
    }

    d.srb = m_rhi->newShaderResourceBindings();
    d.srb->m_bindings = {
        LRhiShaderResourceBinding::uniformBuffer(0, LRhiShaderResourceBindingStage::Vertex | LRhiShaderResourceBindingStage::Fragment, d.ubuf, 0, UBUF_SIZE),
        LRhiShaderResourceBinding::sampledTexture(1, LRhiShaderResourceBindingStage::Fragment, texture, m_samplerNearest)
    };
    if (!d.srb->create()){
        lWarn() << "LBackingStoreRhiCompositor: Failed to create srb";
    }
    d.lastUsedTexture = texture;
    d.lastUsedTextureVersion = texture ? texture->m_resourceVersion : 0;

    if (textureExtra) {
        d.srbExtra = m_rhi->newShaderResourceBindings();
        d.srbExtra->m_bindings = {
            LRhiShaderResourceBinding::uniformBuffer(0, LRhiShaderResourceBindingStage::Vertex | LRhiShaderResourceBindingStage::Fragment, d.ubuf, 0, UBUF_SIZE),
            LRhiShaderResourceBinding::sampledTexture(1, LRhiShaderResourceBindingStage::Fragment, textureExtra, m_samplerNearest)
        };
        if (!d.srbExtra->create())
            lWarn() << "LBackingStoreRhiCompositor: Failed to create srb";
    }

    d.lastUsedTextureExtra = textureExtra;
    d.lastUsedTextureExtraVersion = textureExtra ? textureExtra->m_resourceVersion : 0;

    return d;
}

void LBackingStoreRhiCompositor::updatePerQuadData(PerQuadData *d,
                                                   std::shared_ptr<LRhiTexture> texture,
                                                   std::shared_ptr<LRhiTexture> textureExtra,
                                                   bool useLinearFilter)
{
    const LRhiSampler::Filter filter = useLinearFilter ? LRhiSampler::Linear : LRhiSampler::Nearest;
    const uint64_t texVersion = texture ? texture->m_resourceVersion : 0;
    const uint64_t texExtraVersion = textureExtra ? textureExtra->m_resourceVersion : 0;
    if ((d->lastUsedTexture == texture
         && d->lastUsedTextureVersion == texVersion
         && d->lastUsedTextureExtra == textureExtra
         && d->lastUsedTextureExtraVersion == texExtraVersion
         && d->lastUsedFilter == filter) || !d->srb)
        return;

    std::shared_ptr<LRhiSampler> sampler = filter == LRhiSampler::Linear ? m_samplerLinear : m_samplerNearest;
    d->srb->m_bindings = {
        LRhiShaderResourceBinding::uniformBuffer(0, LRhiShaderResourceBindingStage::Vertex | LRhiShaderResourceBindingStage::Fragment, d->ubuf, 0, UBUF_SIZE),
        LRhiShaderResourceBinding::sampledTexture(1, LRhiShaderResourceBindingStage::Fragment, texture, sampler)
    };

    d->srb->updateResources(true);
    d->lastUsedTexture = texture;
    d->lastUsedTextureVersion = texVersion;
    d->lastUsedFilter = filter;

    if (textureExtra) {
        d->srbExtra->m_bindings = {
            LRhiShaderResourceBinding::uniformBuffer(0, LRhiShaderResourceBindingStage::Vertex | LRhiShaderResourceBindingStage::Fragment, d->ubuf, 0, UBUF_SIZE),
            LRhiShaderResourceBinding::sampledTexture(1, LRhiShaderResourceBindingStage::Fragment, textureExtra, sampler)
        };
        d->srbExtra->updateResources(true);
        d->lastUsedTextureExtra = textureExtra;
        d->lastUsedTextureExtraVersion = texExtraVersion;
    }
}

void LBackingStoreRhiCompositor::updateUniforms(PerQuadData *d,
                                                std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                                                const LMatrix4x4 &target,
                                                const LMatrix3x3 &source,
                                                uint32_t textureSwizzle)
{
    resourceUpdates->updateDynamicBuffer(d->ubuf, 0, 64, target.constData());
    updateMatrix3x3(resourceUpdates, d->ubuf, source);
    float opacity = 1.0f;
    resourceUpdates->updateDynamicBuffer(d->ubuf, 112, 4, &opacity);
    resourceUpdates->updateDynamicBuffer(d->ubuf, 116, 4, &textureSwizzle);
}


LPlatformBackingStore::FlushResult LBackingStoreRhiCompositor::flush(std::shared_ptr<LPlatformBackingStore> backingStore,
                                                                     std::shared_ptr<LRhi> rhi,
                                                                     std::shared_ptr<LRhiSwapChain> swapchain,
                                                                     std::shared_ptr<LWindow> window,
                                                                     double sourceDevicePixelRatio,
                                                                     const std::shared_ptr<LRegion> region,
                                                                     const LPoint<int> &offset,
                                                                     std::shared_ptr<LRhiBackingStoreInfoList> textures,
                                                                     bool translucentBackground,
                                                                     double sourceTransformFactor)
{
    if (!rhi || !swapchain){
        return LPlatformBackingStore::FlushFailed;
    }

    // Note, the sourceTransformFactor is different from the sourceDevicePixelRatio,
    // as the former may reflect the fact that the region and offset is pre-transformed,
    // in which case we don't need to do a full transform here based on the source DPR.
    // In the default case where no explicit source transform has been passed, we fall
    // back to the source device pixel ratio.
    if (!sourceTransformFactor){
        sourceTransformFactor = sourceDevicePixelRatio;
    }

    assert(textures); // may be empty if there are no render-to-texture widgets at all, but null it cannot be

    if (!m_rhi) {
        m_rhi = rhi;
    } else if (m_rhi != rhi) {
        lWarn() << "LBackingStoreRhiCompositor: the LRhi has changed unexpectedly, this should not happen";
        return LPlatformBackingStore::FlushFailed;
    }

    if (!window->m_receivedExpose){
        return LPlatformBackingStore::FlushSuccess;
    }

    window->m_lastComposeTime.start();

    if (swapchain->currentPixelSize() != swapchain->surfacePixelSize()){
        swapchain->createOrResize();
    }

    // Start recording a new frame.
    LRhi::FrameOpResult frameResult = rhi->beginFrame(swapchain);
    if (frameResult == LRhi::FrameOpSwapChainOutOfDate) {
        if (!swapchain->createOrResize()){
            return LPlatformBackingStore::FlushFailed;
        }
        frameResult = rhi->beginFrame(swapchain);
    }
    if (frameResult == LRhi::FrameOpDeviceLost){
        return LPlatformBackingStore::FlushFailedDueToLostDevice;
    }
    if (frameResult != LRhi::FrameOpSuccess){
        return LPlatformBackingStore::FlushFailed;
    }

    // Prepare resource updates.
    std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates = rhi->newResourceUpdateBatch();
    LPlatformBackingStore::TextureFlags flags;

    const std::shared_ptr<LRegion> dirtyRegion = scaledDirtyRegion(region, sourceTransformFactor, offset);
    toTexture(backingStore, rhi, resourceUpdates, dirtyRegion, &flags);
    ensureResources(resourceUpdates, swapchain->m_renderPassDesc);

    uint32_t textureSwizzle = 0;
#if LOOKI_LITTLE_ENDIAN
    if (flags & LPlatformTextureFlag::TextureSwizzle){
        textureSwizzle |= 1;
    }
#else
    if (flags & LPlatformTextureFlag::TextureSwizzle){
        textureSwizzle |= 2;
    }
#endif
    const bool premultiplied = (flags & LPlatformTextureFlag::TexturePremultiplied) != 0;
    SourceTransformOrigin origin = SourceTransformOrigin::TopLeft;
    if (flags & LPlatformTextureFlag::TextureFlip){
        origin = SourceTransformOrigin::BottomLeft;
    }

    const double dpr = window->devicePixelRatio();
    const LRect<int> deviceWindowRect = scaledRect(LRect<int>(LPoint<int>(), window->size()), dpr);
    const LRect<int> sourceWindowRect = scaledRect(LRect<int>(LPoint<int>(), window->size()), sourceDevicePixelRatio);
    // If sourceWindowRect is larger than deviceWindowRect, we are doing high
    // DPI downscaling. In that case Linear filtering is a must, whereas for the
    // 1:1 case Nearest must be used for Qt 5 visual compatibility.
    const bool needsLinearSampler = sourceWindowRect.width() > deviceWindowRect.width()
                                    && sourceWindowRect.height() > deviceWindowRect.height();

    const bool invertTargetY = !rhi->isYUpInNDC();
    const bool invertSource = !rhi->isYUpInFramebuffer();

    if (m_texture) {
        // The backingstore is for the entire tlw. In case of native children, offset tells the position
        // relative to the tlw. The window rect is scaled by the source device pixel ratio to get
        // the source rect.
        const LPoint<int> sourceWindowOffset = scaledOffset(offset, sourceTransformFactor);
        const LRect<int> srcRect = toBottomLeftRect(sourceWindowRect.translated(sourceWindowOffset), m_texture->m_pixelSize.height());
        const LMatrix3x3 source = sourceTransform(srcRect.toRectF(), m_texture->m_pixelSize, origin);
        LMatrix4x4 target; // identity
        if (invertTargetY){
            target.data()[5] = -1.0f;
        }
        updateUniforms(&m_widgetQuadData, resourceUpdates, target, source, textureSwizzle);
        // 每帧都要按纹理版本刷新 SRB：缩放时 m_texture 会被重建（m_resourceVersion 递增），
        // 若仍沿用旧 SRB，D3D11 会持续采样旧的（已销毁/旧尺寸）后备存储纹理，合成出黑块。
        updatePerQuadData(&m_widgetQuadData, m_texture, nullptr, needsLinearSampler);
    }

    const int textureWidgetCount = textures->count();
    const int oldTextureQuadDataCount = m_textureQuadData.size();
    if (oldTextureQuadDataCount != textureWidgetCount) {
        for (int i = textureWidgetCount; i < oldTextureQuadDataCount; ++i){
            m_textureQuadData[i].reset();
        }
        m_textureQuadData.resize(textureWidgetCount);
    }

    int i=0;
    for (const LRhiBackingStoreInfo& info : textures->infos) {
        const bool invertSourceForTextureWidget = info.flags.testFlag(LRhiBackingStoreFlag::MirrorVertically)
        ? !invertSource : invertSource;
        LMatrix4x4 target;
        LMatrix3x3 source;
        if (prepareDrawForRenderToTextureWidget(info, window, deviceWindowRect,
                                                 offset, invertTargetY, invertSourceForTextureWidget,
                                                 &target, &source))
        {
            std::shared_ptr<LRhiTexture> t = info.texture.lock();
            std::shared_ptr<LRhiTexture> tExtra = info.textureExtra.lock();
            if (t != nullptr) {
                if (!m_textureQuadData[i].isValid()){
                    m_textureQuadData[i] = createPerQuadData(t, tExtra);
                }else{
                    updatePerQuadData(&m_textureQuadData[i], t, tExtra);
                }
                updateUniforms(&m_textureQuadData[i], resourceUpdates, target, source, 0);
                // 同样按纹理版本刷新：离屏 RhiWidget 缩放时会重建颜色纹理，
                // D3D11 的 SRB 缓存了创建时的 SRV，必须重建才能采样到新纹理。
                updatePerQuadData(&m_textureQuadData[i], t, tExtra, needsLinearSampler);
            } else {
                m_textureQuadData[i].reset();
            }
        }else{
            m_textureQuadData[i].reset();
        }
        ++i;
    }

    // Record the render pass (with committing the resource updates).
    std::shared_ptr<LRhiCommandBuffer> cb = swapchain->currentFrameCommandBuffer();
    const LSize<int> outputSizeInPixels = swapchain->currentPixelSize();
    LColor clearColor = translucentBackground ? LColorID::Transparent : LColorID::Black;

    cb->resourceUpdate(resourceUpdates);


    std::shared_ptr<LWindow> win = swapchain->m_window.lock();
    if(win != nullptr){

        auto render = [&](std::optional<LRhiSwapChain::StereoTargetBuffer> buffer = std::nullopt) {
            std::shared_ptr<LRhiRenderTarget> target = nullptr;
            if (buffer.has_value()){
                target = swapchain->currentFrameRenderTarget(buffer.value());
            }else{
                target = swapchain->currentFrameRenderTarget();
            }

            cb->beginPass(target, clearColor, { 1.0f, 0 });

            cb->setGraphicsPipeline(m_psNoBlend);
            cb->setViewport({ 0, 0, float(outputSizeInPixels.width()), float(outputSizeInPixels.height()) });
            LRhiCommandBuffer::VertexInput vbufBinding(m_vbuf, 0);
            cb->setVertexInput(0, 1, &vbufBinding);

            // Textures for renderToTexture widgets.
            int i=0;
            for (const LRhiBackingStoreInfo& info : textures->infos) {
                if (!info.flags.testFlag(LRhiBackingStoreFlag::StacksOnTop)) {
                    if (m_textureQuadData[i].isValid()) {

                        std::shared_ptr<LRhiShaderResourceBindings>  srb = m_textureQuadData[i].srb;
                        if (buffer == LRhiSwapChain::RightBuffer && m_textureQuadData[i].srbExtra){
                            srb = m_textureQuadData[i].srbExtra;
                        }
                        cb->setShaderResources(srb);
                        cb->draw(6);
                    }
                }
                ++i;
            }

            cb->setGraphicsPipeline(premultiplied ? m_psPremulBlend: m_psBlend);

            // Backingstore texture with the normal widgets.
            if (m_texture) {
                cb->setShaderResources(m_widgetQuadData.srb);
                cb->draw(6);
            }

            // Textures for renderToTexture widgets that have WA_AlwaysStackOnTop set.
            i=0;
            for (const LRhiBackingStoreInfo& info : textures->infos) {
                if (info.flags.testFlag(LRhiBackingStoreFlag::StacksOnTop)) {
                    if (m_textureQuadData[i].isValid()) {
                        if (info.flags.testFlag(LRhiBackingStoreFlag::NeedsPremultipliedAlphaBlending))
                            cb->setGraphicsPipeline(m_psPremulBlend);
                        else
                            cb->setGraphicsPipeline(m_psBlend);

                        std::shared_ptr<LRhiShaderResourceBindings> srb = m_textureQuadData[i].srb;
                        if (buffer == LRhiSwapChain::RightBuffer && m_textureQuadData[i].srbExtra){
                            srb = m_textureQuadData[i].srbExtra;
                        }
                        cb->setShaderResources(srb);
                        cb->draw(6);
                    }
                }
                ++i;
            }
            cb->endPass();
        };


        if (win->format().m_opts & LSurfaceFmtOpt::StereoBuffers) {
            render(LRhiSwapChain::LeftBuffer);
            render(LRhiSwapChain::RightBuffer);
        } else{
            render();
        }
    }
    rhi->endFrame(swapchain);

    return LPlatformBackingStore::FlushSuccess;
}

void LBackingStoreRhiCompositor::ensureResources(std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates, std::shared_ptr<LRhiRenderPassDescriptor> rpDesc)
{
    static const float vertexData[] = {
        -1, -1, 0,   0, 0,
        -1,  1, 0,   0, 1,
        1, -1, 0,   1, 0,
        -1,  1, 0,   0, 1,
        1, -1, 0,   1, 0,
        1,  1, 0,   1, 1
    };

    if (m_vbuf == nullptr) {
        m_vbuf = m_rhi->newBuffer(LRhiBuffer::Immutable, LRhiBufferUsage::Vertex, sizeof(vertexData));
        if (m_vbuf->create()){
            resourceUpdates->uploadStaticBuffer(m_vbuf, vertexData);
        }else{
            lWarn() << "LBackingStoreDefaultCompositor: Failed to create vertex buffer";
        }
    }

    if (m_samplerNearest == nullptr) {
        m_samplerNearest = m_rhi->newSampler(LRhiSampler::Nearest, LRhiSampler::Nearest, LRhiSampler::None,
                                                 LRhiSampler::ClampToEdge, LRhiSampler::ClampToEdge);
        if (!m_samplerNearest->create()){
            lWarn() << "LBackingStoreDefaultCompositor: Failed to create sampler (Nearest filtering)";
        }
    }

    if (m_samplerLinear == nullptr) {
        m_samplerLinear = m_rhi->newSampler(LRhiSampler::Linear, LRhiSampler::Linear, LRhiSampler::None,
                                                LRhiSampler::ClampToEdge, LRhiSampler::ClampToEdge);
        if (!m_samplerLinear->create()){
            lWarn() << "LBackingStoreDefaultCompositor: Failed to create sampler (Linear filtering)";
        }
    }

    if (!m_widgetQuadData.isValid()){
        m_widgetQuadData = createPerQuadData(m_texture);
    }


    if (m_psNoBlend  == nullptr){
        m_psNoBlend = createGraphicsPipeline(m_rhi, m_widgetQuadData.srb, rpDesc, PipelineBlend::None);
    }
    if (m_psBlend == nullptr){
        m_psBlend = createGraphicsPipeline(m_rhi, m_widgetQuadData.srb, rpDesc, PipelineBlend::Alpha);
    }
    if (m_psPremulBlend == nullptr){
        m_psPremulBlend = createGraphicsPipeline(m_rhi, m_widgetQuadData.srb, rpDesc, PipelineBlend::PremulAlpha);
    }
}



LK_NAMESPACE_END