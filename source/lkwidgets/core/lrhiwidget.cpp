#include "lkwidgets/core/lrhiwidget.h"
#include "lkcore/ldebug.h"
#include "lkgui/paint/lpainter.h"
#include <algorithm>

LK_NAMESPACE_BEGIN

LRhiWidget::LRhiWidget(std::shared_ptr<LWidget> parent, LFlags<LWindowType> f)
    : LWidget(parent, f)
{
    config.m_enable  = true;
#if defined(_WIN32)
    config.m_api = LRhiApi::D3D11;
#else
    config.m_api = LRhiApi::Vulkan;
#endif
    setRenderToTexture();
    setAutoFillBackground(false);
}

LRhiWidget::LRhiWidget(LRhiApi api, bool isDebug, std::shared_ptr<LWidget> parent, LFlags<LWindowType> f) : LWidget(parent, f)
{
    config.m_enable  = true;
    config.m_api = api;
    config.m_debugLayer = isDebug;
    setRenderToTexture();
    setAutoFillBackground(false);
}

void LRhiWidget::shutdown()
{
    releaseResources();
    m_rhi = nullptr;
}

std::shared_ptr<LRhi> LRhiWidget::rhi() const
{
    std::shared_ptr<LBackingStore> store = backingStore();
    if (store != nullptr ) {
        std::shared_ptr<LWindow> window = windowHandle(WinHandleMode::Closest);
        return store->handle()->rhi(window);
    } else {
        return m_rhi;
    }
}

bool LRhiWidget::ensureRhi()
{
    std::shared_ptr<LRhi> currentRhi = LRhiWidget::rhi();
    if (currentRhi && currentRhi->backend() != config.m_api){
        lWarn() << "The top-level window is already using another graphics API for composition, "
                << currentRhi->backendName() << " is not compatible with this widget";
        return true;
    }
    // NB the rhi member may be an invalid object, the pointer can be used, but no deref
    if (currentRhi !=nullptr && m_rhi != currentRhi) {
        if (m_rhi) {
            releaseResources();
        }
    }
    m_rhi = currentRhi;
    return m_rhi != nullptr;
}

void LRhiWidget::resetColorBufferObjects()
{
    m_colorTexture = nullptr;
}

void LRhiWidget::resetRenderTargetObjects()
{
    m_renderTarget = nullptr;
    m_renderPassDescriptor = nullptr;
    m_depthStencilBuffer = nullptr;
}

void LRhiWidget::releaseResources()
{
    releaseRhi();
    resetRenderTargetObjects();
    resetColorBufferObjects();
}

bool LRhiWidget::ensureTexture(bool *changed)
{
    if (m_rhi == nullptr) {
        return false;
    }
    LSize<int> newSize = m_fixedSize;

    if (newSize.isEmpty()){
        newSize = size() * devicePixelRatio();
    }

    const int minTexSize = m_rhi->resourceLimit(LRhi::TextureSizeMin);
    const int maxTexSize = m_rhi->resourceLimit(LRhi::TextureSizeMax);
    newSize.setWidth(std::min<int>(maxTexSize, std::max<int>(minTexSize, newSize.width())));
    newSize.setHeight(std::min<int>(maxTexSize, std::max<int>(minTexSize, newSize.height())));

    if(m_colorTexture == nullptr){
        m_colorTexture = m_rhi->newTexture(LRhiTexture::RGBA8, newSize, 1, 1, 1,
                                           LRhiTexture::Flags(LRhiTextureFlag::RenderTarget));
        if(m_colorTexture == nullptr){
            return false;
        }
        *changed = true;
        if (!m_colorTexture->create()){
            lWarn() << "Failed to build texture for LRhiWidget init";
        }
    }else{
        if (m_colorTexture->m_pixelSize != newSize) {
            if (changed){
                *changed = true;
            }
            m_colorTexture->m_pixelSize = newSize;
            if (!m_colorTexture->create()){
                lWarn() << "Failed to rebuild texture for LRhiWidget after resizing";
            }
            // 纹理重建后旧的 RTV/DSV 仍指向旧尺寸资源，必须重建 render target
            resetRenderTargetObjects();
        }
    }
    return true;
}

bool LRhiWidget::invokeInitialize(std::shared_ptr<LRhiCommandBuffer> cb)
{
    if (m_rhi == nullptr  || m_colorTexture == nullptr ){
        return false;
    }

    const LSize<int> pixelSize = m_colorTexture->m_pixelSize;
    if (!m_depthStencilBuffer) {
        m_depthStencilBuffer = m_rhi->newRenderBuffer(LRhiRenderBuffer::DepthStencil, pixelSize, 1);
        if (!m_depthStencilBuffer->create()) {
            lWarn() << "Failed to create depth-stencil buffer for LRhiWidget";
            resetRenderTargetObjects();
            return false;
        }
    } else if (m_depthStencilBuffer->m_pixelSize != pixelSize) {
        m_depthStencilBuffer->m_pixelSize = pixelSize;
        if (!m_depthStencilBuffer->create()) {
            lWarn() << "Failed to rebuild depth-stencil buffer for LRhiWidget with new size";
            return false;
        }
    }

    if (m_renderTarget == nullptr) {
        LRhiColorAttachment color0;
        color0.m_texture = m_colorTexture;
        LRhiTextureRenderTargetDescription rtDesc(color0, m_depthStencilBuffer);
        m_renderTarget = m_rhi->newTextureRenderTarget(rtDesc);
        m_renderTarget->m_renderPassDesc = m_renderTarget->newCompatibleRenderPassDescriptor();
        if (!m_renderTarget->create()) {
            lWarn() << "Failed to create render target for LRhiWidget";
            return false;
        }
    }

    return initialize(cb);
}


bool LRhiWidget::handleEvent(std::shared_ptr<LEvent> e)
{
    switch (e->type()) {
    case LEvent::WindowAboutToChangeInternal:{
        if (m_rhi != nullptr) {
            releaseResources();
        }
        break;
    }
    case LEvent::Show:
        if (isVisible()){
            sendPaintEvent(LRect<int>(0, 0, size()));
        }
        break;
    default:
        break;
    }
    return LWidget::handleEvent(e);
}

std::shared_ptr<LRhiTexture> LRhiWidget::rhiTextureLeft() const
{
    return m_colorTexture;
}

std::shared_ptr<LImage> LRhiWidget::grabFramebuffer()
{
    if (m_noSize){
        return nullptr;
    }

    ensureRhi();
    if (m_rhi == nullptr) {
        return nullptr;
    }

    std::shared_ptr<LRhiCommandBuffer> cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != LRhi::FrameOpSuccess){
        return nullptr;
    }

    std::shared_ptr<LRhiReadbackResult> readResult = std::make_shared<LRhiReadbackResult>();
    bool readCompleted = false;
    bool needsInit = false;
    ensureTexture(&needsInit);

    if (m_colorTexture != nullptr) {
        bool canRender = true;
        if (needsInit){
            canRender = invokeInitialize(cb);
        }
        if (canRender){
            render(cb);
        }

        std::shared_ptr<LRhiResourceUpdateBatch> readbackBatch = m_rhi->newResourceUpdateBatch();
        readResult->m_completed = [&readCompleted] { readCompleted = true; };
        readbackBatch->readBackTexture(m_colorTexture, readResult);
        cb->resourceUpdate(readbackBatch);
    }

    m_rhi->endOffscreenFrame();

    if (readCompleted) {
        std::shared_ptr<LImage>  result = std::make_shared<LImage>(readResult->m_data,
                                                                  readResult->m_pixelSize.width(),
                                                                  readResult->m_pixelSize.height(),
                                                                  LImage::Format::ABGR32);
        if (m_rhi->isYUpInFramebuffer()){
            result = result->mirrored(false, true);
        }
        result->setDevicePixelRatio(devicePixelRatio());
        return result;
    }
    return nullptr;
}

void LRhiWidget::paintEvent(std::shared_ptr<LPaintEvent> event)
{
    if (!updatesEnabled() || m_noSize)
        return;

    ensureRhi();
    if (m_rhi == nullptr) {
        lWarn() << "LRhiWidget: No LRhi";
        return;
    }

    std::shared_ptr<LRhiCommandBuffer> cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != LRhi::FrameOpSuccess){
        return;
    }

    bool needsInit = false;
    ensureTexture(&needsInit);
    if (m_colorTexture != nullptr ) {
        bool canRender = true;
        if (needsInit){
            canRender = invokeInitialize(cb);
        }
        if (canRender){
            render(cb);
        }
    }

    m_rhi->endOffscreenFrame();
}

void LRhiWidget::resizeEvent(std::shared_ptr<LResizeEvent> event)
{
    if (event->size().isEmpty()) {
        m_noSize = true;
        return;
    }
    m_noSize = false;
    sendPaintEvent(LRect<int>(LPoint<int>(0, 0), size()));
}

LK_NAMESPACE_END
