// lk3d 框架冒烟测试：ECS 场景 + FrameGraph + Logic/Render Aspect + LRhi 绘制。
// 窗口内显示旋转的彩色三角形，ESC 或关闭窗口退出。
#include <chrono>
#include <cmath>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/livar.h"
#include "lkgui/lguiapplication.h"
#include "lk3D/l3dwindow.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/core/l3dlogic.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dframegraph.h"

#if LOOKI_NAMESPACE
using namespace lk;
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif

    std::shared_ptr<LGuiApplication> app = makeInit<LGuiApplication>(argc, argv);
    std::shared_ptr<L3DWindow> window = makeInit<L3DWindow>();
    window->setTitle(L"Looki lk3d Framework Test");
    window->resize(LSize<int>(800, 600));
    window->create();
    window->setVisible(true);

    if (!window->initialize(LRhi::D3D11)) {
        lWarn() << "[lk3d test] window initialize failed";
        return 1;
    }
    lWarn() << "[lk3d test] backend =" << window->renderer()->rhi()->backendName();

    // ---- 场景：一个带网格/变换/逻辑的三角形实体，外加一个相机实体 ----
    std::shared_ptr<L3DEntity> sceneRoot = makeInit<L3DEntity>();

    std::shared_ptr<L3DEntity> triangle = makeInit<L3DEntity>();
    std::shared_ptr<L3DTransform> transform = makeInit<L3DTransform>();
    triangle->addComponent(L3DMesh::triangle());
    triangle->addComponent(makeInit<L3DMaterial>());
    triangle->addComponent(transform);

    std::shared_ptr<L3DFrameAction> spin = makeInit<L3DFrameAction>();
    float angle = 0.0f;
    spin->callback = [transform, &angle](float dt) {
        angle += dt * 60.0f;
        transform->setRotation(LVector3D(0.0f, angle, 0.0f));
    };
    triangle->addComponent(spin);
    sceneRoot->pushChild(triangle);

    std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
    std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
    cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 2.2f));
    std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
    cameraComponent->setPerspective(60.0f, 0.1f, 100.0f);
    cameraComponent->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));

    // 相机绕 Y 轴公转并始终注视原点：验证 view 矩阵的旋转/平移部分均生效。
    std::shared_ptr<L3DFrameAction> orbit = makeInit<L3DFrameAction>();
    float camAngle = 0.0f;
    orbit->callback = [cameraTransform, &camAngle](float dt) {
        camAngle += dt * 35.0f;
        const float radius = 2.2f;
        const float rad = camAngle * 3.14159265f / 180.0f;
        cameraTransform->setPosition(LVector3D(
                std::sin(rad) * radius, 0.35f, std::cos(rad) * radius));
    };
    camera->addComponent(cameraTransform);
    camera->addComponent(cameraComponent);
    camera->addComponent(orbit);
    sceneRoot->pushChild(camera);

    window->engine()->setRootEntity(sceneRoot);
    window->engine()->registerAspect(makeInit<L3DLogicAspect>());

    // ---- FrameGraph：SurfaceSelector -> CameraSelector -> ClearBuffers ----
    std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
    surface->setWindow(window);
    std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
    cameraSelector->setCamera(camera);
    std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
    clear->setClearColor(LColor(24, 38, 64));
    surface->pushChild(cameraSelector);
    cameraSelector->pushChild(clear);
    window->renderAspect()->setFrameGraphRoot(surface);

    lWarn() << "[lk3d test] entering frame loop";

#ifdef _WIN32
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(window->winId()));
#endif
    auto lastTime = std::chrono::steady_clock::now();
    auto lastReport = lastTime;
    int logicFrames = 0;
    uint64_t lastSubmitted = 0;
    bool quitRequested = false;
    for (;;) {
#ifdef _WIN32
        MSG msg{};
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quitRequested = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (quitRequested || !IsWindow(hwnd)) {
            break;
        }
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
            break;
        }
#endif
        const auto now = std::chrono::steady_clock::now();
        const float dt = float(std::chrono::duration<double>(now - lastTime).count());
        lastTime = now;

        // 逻辑线程：processFrame 只投递帧数据，绘制在渲染线程异步进行。
        window->renderFrame(dt);
        ++logicFrames;

        if (std::chrono::duration<double>(now - lastReport).count() >= 1.0) {
            const uint64_t submitted = window->renderer()->submittedFrames();
            lWarn() << "[lk3d test] logic fps =" << logicFrames
                    << " render fps =" << (submitted - lastSubmitted)
                    << " queue pending =" << window->renderer()->queue()->pending()
                    << " dropped =" << window->renderer()->queue()->droppedCount();
            logicFrames = 0;
            lastSubmitted = submitted;
            lastReport = now;
        }
    }

    const bool runningBeforeShutdown = window->renderer() != nullptr
            && window->renderer()->isRenderThreadRunning();
    window->shutdown();
    lWarn() << "[lk3d test] stopped, render thread running before shutdown ="
            << runningBeforeShutdown;
    return 0;
}
