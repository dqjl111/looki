#include "lk3D/l3drhiwidget.h"
#include "lk3D/core/l3danimation.h"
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

bool L3DRhiWidget::initialize(LRhi::Implementation backend)
{
    return LRhiWidget::initialize(backend);
}

bool L3DRhiWidget::initializeRhi()
{
    m_renderer = makeInit<L3DRenderer>();
    if (!m_renderer->initializeOffscreen(rhi(), renderTarget(), targetSize())) {
        lWarn() << "[lk3d] failed to initialize offscreen renderer";
        m_renderer.reset();
        return false;
    }

    m_engine = makeInit<L3DAspectEngine>();
    m_engine->registerAspect(makeInit<L3DAnimationAspect>());
    m_backendScene = makeInit<L3DBackendScene>();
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
    m_backendScene.reset();
    m_frameGraphRoot.reset();
    m_changes.clear();
    m_sceneReady = false;
}

void L3DRhiWidget::setRootEntity(const std::shared_ptr<L3DEntity> &root)
{
    if (m_engine != nullptr) {
        m_engine->setRootEntity(root);
    }
    m_sceneReady = false;
}

void L3DRhiWidget::setFrameGraphRoot(const std::shared_ptr<L3DFrameGraphNode> &root)
{
    m_frameGraphRoot = root;
}

bool L3DRhiWidget::renderFrame(float dt)
{
    if (m_engine == nullptr || m_renderer == nullptr || m_backendScene == nullptr) {
        return false;
    }
    m_engine->processFrame(dt);

    std::shared_ptr<L3DEntity> root = m_engine->rootEntity();
    if (root == nullptr) {
        return false;
    }
    m_changes.clear();
    m_backendScene->sync(root, m_frameGraphRoot, m_changes);
    m_sceneReady = true;
    return renderOnce();
}

void L3DRhiWidget::resizeRhi(const LSize<int> &pixelSize)
{
    if (m_renderer != nullptr) {
        m_renderer->setOffscreenTarget(renderTarget(), pixelSize);
    }
}

void L3DRhiWidget::render(LRhiCommandBuffer *cb)
{
    if (m_sceneReady && m_renderer != nullptr && m_backendScene != nullptr) {
        m_renderer->renderExternal(*m_backendScene, cb);
    }
}

LK_NAMESPACE_END
