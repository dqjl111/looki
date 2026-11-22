#include "lk3D/l3dwindow.h"
#include "lk3D/core/l3danimation.h"
#include "lkcore/ldebug.h"

LK_NAMESPACE_BEGIN

L3DWindow::L3DWindow()
{
}

L3DWindow::~L3DWindow()
{
    shutdown();
}

bool L3DWindow::initialize(LRhi::Implementation backend)
{
    if (m_engine != nullptr) {
        return true;
    }
    std::shared_ptr<LRhi> rhi = LRhi::create(backend);
    if (rhi == nullptr) {
        lWarn() << "[lk3d] failed to create RHI backend" << int(backend);
        return false;
    }

    m_renderer = makeInit<L3DRenderer>();
    if (!m_renderer->initialize(rhi, getPtrT<LWindow>())) {
        lWarn() << "[lk3d] failed to initialize renderer";
        m_renderer.reset();
        return false;
    }

    m_animationAspect = makeInit<L3DAnimationAspect>();

    m_renderAspect = makeInit<L3DRenderAspect>();
    m_renderAspect->setRenderer(m_renderer);

    m_engine = makeInit<L3DAspectEngine>();
    m_engine->registerAspect(m_animationAspect);
    m_engine->registerAspect(m_renderAspect);
    return true;
}

void L3DWindow::renderFrame(float dt)
{
    if (m_engine != nullptr) {
        m_engine->processFrame(dt);
    }
}

void L3DWindow::shutdown()
{
    if (m_engine != nullptr) {
        m_engine->setRootEntity(nullptr);
    }
    if (m_renderer != nullptr) {
        m_renderer->shutdown();
    }
    // 不在此处 reset 成员指针：调用方在 shutdown() 后仍可能查询
    // renderer()->isRenderThreadRunning() 等状态。对象由 ~L3DWindow()
    // 随 shared_ptr 成员自动释放；重复调用 shutdown() 是幂等的。
}

LK_NAMESPACE_END
