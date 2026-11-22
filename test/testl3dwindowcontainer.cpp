// L3DWindow + LWindowContainer 正确嵌入示例。
//
// 关键点：
// 1. 先等顶层窗口的 native handle 可用；
// 2. 再 show LWindowContainer，触发内嵌 L3DWindow 的 reparent；
// 3. 等 L3DWindow 真正 expose；
// 4. 最后 initialize() 创建 swapchain 并开始 renderFrame。
#include <chrono>
#include <cmath>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/time/ltimer.h"
#include "lkgui/lguiapplication.h"
#include "lk3D/core/l3dlogic.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/l3dwindow.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lkwidgets/core/lapplication.h"
#include "lkwidgets/core/lboxlayout.h"
#include "lkwidgets/core/lwindowcontainer.h"
#include "lkwidgets/widget/lmainwindow.h"

#if LOOKI_NAMESPACE
using namespace lk;
#endif

namespace {

class LWindowContainerDemo : public LMainWindow
{
public:
    LWindowContainerDemo(std::shared_ptr<LWidget> parent)
        : LMainWindow(parent, 0)
    {
    }

    ~LWindowContainerDemo() override
    {
        stopTimers();
        if (m_view != nullptr) {
            m_view->shutdown();
        }
    }

protected:
    void initSpecific() override
    {
        LMainWindow::initSpecific();
        setWindowTitle(L"L3DWindow + LWindowContainer");
        resize(900, 600);

        std::shared_ptr<LVBoxLayout> layout = std::make_shared<LVBoxLayout>();
        setLayout(layout);

        m_view = makeInit<L3DWindow>();
        m_view->setTitle(L"lk3D child window");
        m_view->resize(LSize<int>(900, 560));

        m_container = makeInit<LWindowContainer>(m_view, getPtrT<LWidget>());
        m_container->move(0, 0);
        m_container->resize(size());
        layout->addWidget(m_container);
        std::cout << "[container demo] widget initialized" << std::endl;
    }

    void showEvent(std::shared_ptr<LEvent> event) override
    {
        LMainWindow::showEvent(event);
        if (m_startTimer != nullptr) {
            return;
        }

        m_startTimer = makeInit<LTimer>();
        m_startTimer->sigTimeout.connect(this, &LWindowContainerDemo::tryAttach,
                                         ConnectionType::Queued);
        m_startTimer->start(std::chrono::milliseconds(10), true);
    }

    void closeEvent(std::shared_ptr<LEvent> event) override
    {
        stopTimers();
        LMainWindow::closeEvent(event);
    }

private:
    void tryAttach()
    {
        if (m_renderStarted) {
            return;
        }
        if (!m_containerShown) {
            std::shared_ptr<LWindow> parentWindow =
                    windowHandle(LWidget::WinHandleMode::Closest);
            if (parentWindow == nullptr) {
                return;
            }
            // 这一句必须在顶层 native handle 有效之后执行。
            // LWindowContainer 的 Show 事件会把 L3DWindow reparent 到真实顶层窗口。
            m_containerShown = true;
            // 不再手动 create()/setVisible()：LWindowContainer 会在 Show 事件里
            // 完成 reparent 和 setVisible(true)。
            m_container->show();
            std::cout << "[container demo] container shown, parentWindow="
                      << (parentWindow != nullptr)
                      << " containerVisible=" << m_container->isVisible()
                      << " container=" << m_container->size().width()
                      << "x" << m_container->size().height()
                      << " view=" << m_view->size().width()
                      << "x" << m_view->size().height()
                      << " winId=" << (m_view->winId() != 0)
                      << " visible=" << m_view->visible()
                      << " topLevel=" << m_view->isTopLevel()
                      << std::endl;
            return;
        }

        // 部分后端的子窗口不会把 expose 状态回填到 isExposed()。
        // 给容器 200ms 完成挂载/几何同步，再初始化 swapchain。
        ++m_attachWait;
        if (!m_view->isExposed() && m_attachWait < 20) {
            return;
        }

        m_startTimer->stop();
        m_renderStarted = true;
        std::cout << "[container demo] view exposed, initializing RHI" << std::endl;
        if (!m_view->initialize(LRhi::D3D11)) {
            lWarn() << "[container demo] L3DWindow initialize failed";
            return;
        }
        // 方案 A：reparent 后再次下发可见性，让平台窗口执行 ShowWindow。
        m_view->setVisible(true);
        setupScene();

        m_renderTimer = makeInit<LTimer>();
        m_renderTimer->sigTimeout.connect(this, &LWindowContainerDemo::onTick,
                                          ConnectionType::Queued);
        m_renderTimer->start(std::chrono::milliseconds(16), true);
        std::cout << "[container demo] rendering started" << std::endl;
    }

    void setupScene()
    {
        std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();

        m_triangleTransform = makeInit<L3DTransform>();
        std::shared_ptr<L3DEntity> triangle = makeInit<L3DEntity>();
        triangle->addComponent(L3DMesh::triangle());
        triangle->addComponent(makeInit<L3DMaterial>());
        triangle->addComponent(m_triangleTransform);

        m_spin = makeInit<L3DFrameAction>();
        m_spin->callback = [this](float dt) {
            m_angle += dt * 60.0f;
            m_triangleTransform->setRotation(LVector3D(0.0f, m_angle, 0.0f));
        };
        triangle->addComponent(m_spin);
        root->pushChild(triangle);

        std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
        cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 2.2f));
        std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
        cameraComponent->setPerspective(60.0f, 0.1f, 100.0f);
        cameraComponent->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
        camera->addComponent(cameraTransform);
        camera->addComponent(cameraComponent);
        root->pushChild(camera);

        m_view->engine()->setRootEntity(root);
        m_view->engine()->registerAspect(makeInit<L3DLogicAspect>());

        std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
        surface->setWindow(m_view);
        std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
        cameraSelector->setCamera(camera);
        std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
        clear->setClearColor(LColor(24, 38, 64));
        surface->pushChild(cameraSelector);
        cameraSelector->pushChild(clear);
        m_view->renderAspect()->setFrameGraphRoot(surface);
    }

    void onTick()
    {
        if (m_view == nullptr) {
            return;
        }
        m_view->renderFrame(1.0f / 60.0f);
        ++m_frame;
        if (m_frame <= 3 || m_frame % 60 == 0) {
            std::cout << "[container demo] frame=" << m_frame
                      << " angle=" << m_angle
                      << " submitted=" << m_view->renderer()->submittedFrames()
                      << " view=" << m_view->size().width()
                      << "x" << m_view->size().height() << std::endl;
        }
    }

    void stopTimers()
    {
        if (m_startTimer != nullptr) {
            m_startTimer->stop();
        }
        if (m_renderTimer != nullptr) {
            m_renderTimer->stop();
        }
    }

    std::shared_ptr<L3DWindow> m_view;
    std::shared_ptr<LWindowContainer> m_container;
    std::shared_ptr<LTimer> m_startTimer;
    std::shared_ptr<LTimer> m_renderTimer;
    std::shared_ptr<L3DTransform> m_triangleTransform;
    std::shared_ptr<L3DFrameAction> m_spin;
    bool m_containerShown{false};
    bool m_renderStarted{false};
    int m_attachWait{0};
    float m_angle{0.0f};
    uint32_t m_frame{0};
};

} // namespace

int main(int argc, char **argv)
{
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif

    std::shared_ptr<LApplication> app = makeInit<LApplication>(argc, argv);
    std::shared_ptr<LWindowContainerDemo> window =
            makeInit<LWindowContainerDemo>(nullptr);
    window->show();
    return app->exec();
}
