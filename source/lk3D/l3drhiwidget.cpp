#include "lk3D/l3drhiwidget.h"
#include "lk3D/core/l3danimation.h"
#include "lk3D/core/l3dlogic.h"
#include "lk3D/render/frontend/l3drenderaspect.h"
#include "lkcore/ldebug.h"

LK_NAMESPACE_BEGIN

L3DRhiWidget::L3DRhiWidget(std::shared_ptr<LWidget> parent, LFlags<LWindowType> f)
    : LRhiWidget(parent, f)
{
}

L3DRhiWidget::~L3DRhiWidget()
{
    shutdown();
}

bool L3DRhiWidget::initialize(std::shared_ptr<LRhiCommandBuffer> cb)
{
    (void)cb;
    std::shared_ptr<LRhi> currentRhi = rhi();
    if (currentRhi == nullptr || renderTarget() == nullptr) {
        lWarn() << "[lk3d] L3DRhiWidget initialize failed: rhi or render target is null";
        return false;
    }
    const LSize<int> pixelSize = renderTarget()->pixelSize();

    if (m_renderer == nullptr) {
        m_renderer = makeInit<L3DRenderer>();
        if (!m_renderer->initializeOffscreen(currentRhi, renderTarget(), pixelSize)) {
            lWarn() << "[lk3d] failed to initialize offscreen renderer";
            m_renderer.reset();
            return false;
        }
    } else if (!m_renderer->setOffscreenTarget(renderTarget(), pixelSize)) {
        // 尺寸变化后 LRhiWidget 会重建渲染目标，这里把新目标同步给渲染器。
        lWarn() << "[lk3d] failed to update offscreen render target";
        return false;
    }

    if (m_engine == nullptr) {
        m_engine = makeInit<L3DAspectEngine>();
        m_renderAspect = makeInit<L3DRenderAspect>();
        m_renderAspect->setRenderer(m_renderer);
        m_renderAspect->setFrameGraphRoot(m_frameGraphRoot);
        m_engine->registerAspect(makeInit<L3DAnimationAspect>());
        m_engine->registerAspect(makeInit<L3DLogicAspect>());
        m_engine->registerAspect(m_renderAspect);
        if (m_rootEntity != nullptr) {
            m_engine->setRootEntity(m_rootEntity);
        }
        // 离屏路径直接复用渲染 Aspect 维护的后端场景，避免重复同步。
        m_backendScene = m_renderAspect->backendScene();
        m_sceneReady = false;
    } else {
        // 尺寸变化后 LRhiWidget 会重建纹理/渲染目标并重新调用 initialize：
        // 此时只同步离屏目标与 frame graph，不能重置 m_sceneReady，
        // 否则同一次 paintEvent 里的 render() 会被跳过，新纹理显示未初始化的
        // 内容（D3D12 花点、D3D11 黑屏），直到下一次 tick 才恢复。
        m_renderAspect->setRenderer(m_renderer);
        m_renderAspect->setFrameGraphRoot(m_frameGraphRoot);
    }
    return true;
}

void L3DRhiWidget::releaseRhi()
{
    if (m_engine != nullptr) {
        m_engine->setRootEntity(nullptr);
    }
    if (m_renderer != nullptr) {
        m_renderer->shutdown();
        m_renderer.reset();
    }
    m_renderAspect.reset();
    m_engine.reset();
    m_backendScene.reset();
    m_changes.clear();
    m_sceneReady = false;
}

void L3DRhiWidget::setRootEntity(const std::shared_ptr<L3DEntity> &root)
{
    m_rootEntity = root;
    if (m_engine != nullptr) {
        m_engine->setRootEntity(root);
    }
    m_sceneReady = false;
}

void L3DRhiWidget::setFrameGraphRoot(const std::shared_ptr<L3DFrameGraphNode> &root)
{
    m_frameGraphRoot = root;
    if (m_renderAspect != nullptr) {
        m_renderAspect->setFrameGraphRoot(root);
    }
}

bool L3DRhiWidget::renderFrame(float dt)
{
    if (m_engine == nullptr || m_renderer == nullptr || m_backendScene == nullptr) {
        return false;
    }
    if (m_engine->rootEntity() == nullptr || m_frameGraphRoot == nullptr) {
        return false;
    }
    // 驱动 Aspect 引擎：同步 job 会把前端 ECS 对账到后端场景（m_backendScene）。
    m_engine->processFrame(dt);
    m_sceneReady = true;
    update();
    return true;
}

void L3DRhiWidget::resizeRhi(const LSize<int> &pixelSize)
{
    if (m_renderer != nullptr && renderTarget() != nullptr) {
        m_renderer->setOffscreenTarget(renderTarget(), pixelSize);
    }
}

void L3DRhiWidget::render(std::shared_ptr<LRhiCommandBuffer> cb)
{
    // 即使场景还没完成第一次同步（m_sceneReady == false），也要执行离屏渲染：
    // 空场景至少会把新纹理清成背景色，避免窗口缩放重建纹理时把未初始化的
    // 内容合成到画面上（D3D12 花点 / D3D11 黑屏）。
    if (m_renderer != nullptr && m_backendScene != nullptr) {
        m_renderer->renderExternal(*m_backendScene, cb);
    }
}

LK_NAMESPACE_END
