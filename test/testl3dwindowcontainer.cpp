// L3DWindow + LWindowContainer 嵌入示例。
//
// 用法类似 LVideoWidget：
//   - 普通 LWidget 子类负责创建 L3DWindow 和 LWindowContainer；
//   - ensureWindow() 在 show/paint/resize 事件里延迟创建；
//   - 单次定时器负责等待顶层 native handle 和 L3DWindow 的 HWND；
//   - 初始化完成后由内部重复定时器驱动 renderFrame()。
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

// 类似 LVideoWidget：只负责布局、显隐和生命周期。
// 真正的 L3DWindow 通过 LWindowContainer 嵌入。
class L3DViewWidget : public LWidget
{
public:
    L3DViewWidget(std::shared_ptr<LWidget> parent)
        : LWidget(parent, 0)
    {
        setAutoFillBackground(false);
    }

    ~L3DViewWidget() override
    {
        stopTimers();
        if (m_container != nullptr) {
            m_container->setHidden(true);
        }
        if (m_window != nullptr) {
            m_window->setVisible(false);
            m_window->shutdown();
        }
    }

    LSize<int> sizeHint() const override
    {
        return LSize<int>(640, 480);
    }

protected:
    void paintEvent(std::shared_ptr<LPaintEvent> event) override
    {
        (void)event;
        ensureWindow();
        syncContainerGeometry();
        if (!m_started) {
            scheduleStart();
        }
    }

    void resizeEvent(std::shared_ptr<LResizeEvent> event) override
    {
        LWidget::resizeEvent(event);
        ensureWindow();
        syncContainerGeometry();
        if (!m_started) {
            scheduleStart();
        }
    }

    void showEvent(std::shared_ptr<LEvent> event) override
    {
        LWidget::showEvent(event);
        ensureWindow();
        m_container->show();
        syncContainerGeometry();
        scheduleStart();
    }

    void hideEvent(std::shared_ptr<LEvent> event) override
    {
        LWidget::hideEvent(event);
        stopTimers();
        if (m_window != nullptr) {
            m_window->setVisible(false);
        }
        if (m_container != nullptr) {
            m_container->setHidden(true);
        }
    }

private:
    void ensureWindow()
    {
        if (m_window == nullptr) {
            m_window = makeInit<L3DWindow>();
            m_window->setTitle(L"lk3D child window");
            m_window->resize(size());
        }
        if (m_container == nullptr) {
            m_container = makeInit<LWindowContainer>(m_window, getPtrT<LWidget>());
            m_container->move(0, 0);
            m_container->resize(size());
        }
    }

    void syncContainerGeometry()
    {
        if (m_container == nullptr) {
            return;
        }
        m_container->move(0, 0);
        if (m_container->size() != size()) {
            m_container->resize(size());
        }
    }

    void scheduleStart()
    {
        if (m_started) {
            return;
        }
        if (m_startTimer == nullptr) {
            m_startTimer = makeInit<LTimer>();
            m_startTimer->sigTimeout.connect(this, &L3DViewWidget::initializeWindow,
                                            ConnectionType::Queued);
            m_startTimer->setRepeated(false);
        }
        m_startTimer->start(std::chrono::milliseconds(10));
    }

    void initializeWindow()
    {
        if (m_started || m_window == nullptr || m_container == nullptr) {
            return;
        }

        // 顶层窗口的 native handle 还没准备好，稍后重试。
        std::shared_ptr<LWindow> parentWindow =
                windowHandle(LWidget::WinHandleMode::Closest);
        if (parentWindow == nullptr) {
            m_startTimer->start();
            return;
        }

        // LWindowContainer 的 Show 事件负责 reparent + setVisible。
        m_container->show();
        syncContainerGeometry();

        // reparent 后 L3DWindow 的 HWND 可能还没创建，继续等。
        if (m_window->winId() == 0) {
            m_startTimer->start();
            return;
        }

        m_started = true;
        if (!m_window->initialize(LRhi::D3D11)) {
            lWarn() << "[container demo] L3DWindow initialize failed";
            return;
        }

        // 方案 A：reparent 后再次下发可见性，让平台窗口执行 ShowWindow。
        m_window->setVisible(true);
        setupScene();

        m_renderTimer = makeInit<LTimer>();
        m_renderTimer->sigTimeout.connect(this, &L3DViewWidget::onTick,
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

        std::shared_ptr<L3DFrameAction> spin = makeInit<L3DFrameAction>();
        spin->callback = [this](float dt) {
            m_angle += dt * 60.0f;
            m_triangleTransform->setRotation(LVector3D(0.0f, m_angle, 0.0f));
        };
        triangle->addComponent(spin);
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

        m_window->engine()->setRootEntity(root);
        m_window->engine()->registerAspect(makeInit<L3DLogicAspect>());

        std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
        surface->setWindow(m_window);
        std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
        cameraSelector->setCamera(camera);
        std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
        clear->setClearColor(LColor(24, 38, 64));
        surface->pushChild(cameraSelector);
        cameraSelector->pushChild(clear);
        m_window->renderAspect()->setFrameGraphRoot(surface);
    }

    void onTick()
    {
        if (m_window == nullptr) {
            return;
        }
        m_window->renderFrame(1.0f / 60.0f);
        ++m_frame;
        if (m_frame <= 3 || m_frame % 60 == 0) {
            std::cout << "[container demo] frame=" << m_frame
                      << " angle=" << m_angle
                      << " submitted=" << m_window->renderer()->submittedFrames()
                      << " view=" << m_window->size().width()
                      << "x" << m_window->size().height() << std::endl;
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

    std::shared_ptr<L3DWindow> m_window;
    std::shared_ptr<LWindowContainer> m_container;
    std::shared_ptr<LTimer> m_startTimer;
    std::shared_ptr<LTimer> m_renderTimer;
    std::shared_ptr<L3DTransform> m_triangleTransform;
    bool m_started{false};
    float m_angle{0.0f};
    uint32_t m_frame{0};
};

class LWindowContainerDemo : public LMainWindow
{
public:
    LWindowContainerDemo(std::shared_ptr<LWidget> parent)
        : LMainWindow(parent, 0)
    {
    }

protected:
    void initSpecific() override
    {
        LMainWindow::initSpecific();
        setWindowTitle(L"L3DWindow + LWindowContainer");
        resize(900, 600);

        std::shared_ptr<LVBoxLayout> layout = std::make_shared<LVBoxLayout>();
        setLayout(layout);
        m_view = makeInit<L3DViewWidget>(getPtrT<LWidget>());
        layout->addWidget(m_view);
    }

private:
    std::shared_ptr<L3DViewWidget> m_view;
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
