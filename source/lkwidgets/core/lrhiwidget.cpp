#include "lkwidgets/core/lrhiwidget.h"
#include "lkcore/ldebug.h"
#include "lkgui/paint/lpainter.h"
#include <algorithm>

LK_NAMESPACE_BEGIN

LRhiWidget::LRhiWidget(std::shared_ptr<LWidget> parent, LFlags<LWindowType> f)
    : LWidget(parent, f)
{
    setAutoFillBackground(false);
}

LRhiWidget::~LRhiWidget()
{
    shutdown();
}

bool LRhiWidget::initialize(LRhi::Implementation backend)
{
    return initialize(LRhi::create(backend));
}

bool LRhiWidget::initialize(const std::shared_ptr<LRhi> &rhi)
{
    if (m_initialized) {
        return true;
    }
    if (rhi == nullptr) {
        lWarn() << "[lrhiwidget] RHI is null";
        return false;
    }
    m_rhi = rhi;
    if (!ensureTarget()) {
        m_rhi.reset();
        return false;
    }
    if (!initializeRhi()) {
        lWarn() << "[lrhiwidget] subclass RHI initialization failed";
        shutdown();
        return false;
    }
    m_initialized = true;
    return true;
}

void LRhiWidget::shutdown()
{
    if (m_initialized) {
        releaseRhi();
        m_initialized = false;
    }
    destroyTarget();
    m_image.reset();
    m_pixels.clear();
    m_rhi.reset();
}

bool LRhiWidget::ensureTarget()
{
    if (m_rhi == nullptr) {
        return false;
    }
    const LSize<int> size(std::max(1, width()), std::max(1, height()));
    if (m_target != nullptr && m_targetSize == size) {
        return true;
    }

    destroyTarget();
    m_targetSize = size;

    m_color = m_rhi->newTexture(LRhiTexture::RGBA8, size, 1, 1, 1,
                                LRhiTexture::Flags(LRhiTextureFlag::RenderTarget));
    m_depth = m_rhi->newRenderBuffer(LRhiRenderBuffer::DepthStencil, size, 1);
    if (m_color == nullptr || m_depth == nullptr
            || !m_color->create() || !m_depth->create()) {
        lWarn() << "[lrhiwidget] failed to create offscreen textures";
        destroyTarget();
        return false;
    }

    LRhiColorAttachment colorAttachment(m_color);
    LRhiTextureRenderTargetDescription description(colorAttachment, m_depth);
    m_target = m_rhi->newTextureRenderTarget(
            description, LRhiTextureRenderTargetFlag::PreserveColorContents);
    if (m_target == nullptr || !m_target->create()) {
        lWarn() << "[lrhiwidget] failed to create texture render target";
        destroyTarget();
        return false;
    }
    m_renderPass = m_target->newCompatibleRenderPassDescriptor();
    return m_renderPass != nullptr;
}

void LRhiWidget::destroyTarget()
{
    m_renderPass.reset();
    m_target.reset();
    m_depth.reset();
    m_color.reset();
    m_image.reset();
}

bool LRhiWidget::renderOnce()
{
    if (!m_initialized || !ensureTarget()) {
        return false;
    }

    std::shared_ptr<LRhiCommandBuffer> commandBuffer;
    if (m_rhi->beginOffscreenFrame(&commandBuffer) != LRhi::FrameOpSuccess
            || commandBuffer == nullptr) {
        lWarn() << "[lrhiwidget] beginOffscreenFrame failed";
        return false;
    }

    commandBuffer->beginPass(m_target, m_clearColor, LRhiDepthStencilClearValue());
    render(commandBuffer.get());
    commandBuffer->endPass();
    m_rhi->endOffscreenFrame();
    m_rhi->finish();

    std::vector<uint8_t> readback;
    std::shared_ptr<LRhiReadbackResult> result = std::make_shared<LRhiReadbackResult>();
    LRhiReadbackResult *rawResult = result.get();
    result->m_completed = [&readback, rawResult]() {
        readback = rawResult->m_data;
    };

    LRhiReadbackDescription description;
    description.m_texture = m_color;
    description.m_rect = LRect<int>(0, 0, m_targetSize.width(), m_targetSize.height(), false);
    std::shared_ptr<LRhiResourceUpdateBatch> updates = m_rhi->newResourceUpdateBatch();
    updates->readBackTexture(description, result);
    commandBuffer->resourceUpdate(updates);
    m_rhi->finish();

    if (!readback.empty()) {
        m_pixels.swap(readback);
        m_image = std::make_shared<LImage>(
                m_pixels.data(), m_targetSize.width(), m_targetSize.height(),
                m_targetSize.width() * 4, LImage::Format::ABGR32, false);
        update();
    }
    return true;
}

void LRhiWidget::paintEvent(std::shared_ptr<LPaintEvent> event)
{
    (void)event;
    LPainter painter(paintDevice());
    if (m_image != nullptr) {
        painter.drawImage(LRect<double>(0.0, 0.0, double(width()), double(height()), false),
                          m_image,
                          LRect<double>(0.0, 0.0,
                                        double(m_image->width()),
                                        double(m_image->height()),
                                        false));
    } else {
        painter.fillRect(LRect<double>(0.0, 0.0, double(width()), double(height()), false),
                         m_clearColor);
    }
}

void LRhiWidget::resizeEvent(std::shared_ptr<LResizeEvent> event)
{
    LWidget::resizeEvent(event);
    if (!m_initialized) {
        return;
    }
    destroyTarget();
    if (ensureTarget()) {
        resizeRhi(m_targetSize);
    }
    update();
}

LK_NAMESPACE_END
