// lk3d Input Aspect 测试：WASD 移动三角形，空格切换颜色，鼠标左右键缩放。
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
#include "lk3D/input/l3dinputaspect.h"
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
    window->setTitle(L"Looki lk3d Input Test  [WASD=move  Space=color  L/R=scale]");
    window->resize(LSize<int>(800, 600));
    window->create();
    window->setVisible(true);

    if (!window->initialize(LRhi::D3D11)) {
        lWarn() << "[lk3d input test] window initialize failed";
        return 1;
    }

    // ---- 场景：一个可移动的三角形 ----
    std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();
    std::shared_ptr<L3DEntity> triangle = makeInit<L3DEntity>();
    std::shared_ptr<L3DMesh> mesh = L3DMesh::triangle();
    std::shared_ptr<L3DMaterial> material = makeInit<L3DMaterial>();
    std::shared_ptr<L3DTransform> transform = makeInit<L3DTransform>();
    triangle->addComponent(mesh);
    triangle->addComponent(material);
    triangle->addComponent(transform);
    root->pushChild(triangle);

    // ---- 固定相机（正视原点）----
    std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
    std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
    cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 2.0f));
    std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
    cameraComponent->setPerspective(60.0f, 0.1f, 100.0f);
    cameraComponent->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
    camera->addComponent(cameraTransform);
    camera->addComponent(cameraComponent);
    root->pushChild(camera);

    // ---- 输入绑定：Action + Axis ----
    std::shared_ptr<L3DAction> colorAction = makeInit<L3DAction>();
    colorAction->addKey(LKey::Space);
    triangle->addComponent(colorAction);
    bool redTint = false;
    int colorToggleCount = 0;

    std::shared_ptr<L3DAxis> axisX = makeInit<L3DAxis>();
    axisX->setKeys(LKey::A, LKey::D);
    std::shared_ptr<L3DAxis> axisY = makeInit<L3DAxis>();
    axisY->setKeys(LKey::S, LKey::W);
    std::shared_ptr<L3DAction> growAction = makeInit<L3DAction>();
    growAction->addMouseButton(LMouseButton::Left);
    std::shared_ptr<L3DAction> shrinkAction = makeInit<L3DAction>();
    shrinkAction->addMouseButton(LMouseButton::Right);
    root->addComponent(axisX);
    root->addComponent(axisY);
    root->addComponent(growAction);
    root->addComponent(shrinkAction);

    // ---- 逻辑：每帧读取输入组件，驱动三角形 ----
    std::shared_ptr<L3DFrameAction> logic = makeInit<L3DFrameAction>();
    logic->callback = [=, &colorToggleCount](float dt) mutable {
        LVector3D p = transform->position();
        p.setX(p.x() + axisX->value() * dt * 0.8f);
        p.setY(p.y() + axisY->value() * dt * 0.8f);
        transform->setPosition(p);

        LVector3D s = transform->scale3D();
        const float scaleDelta = (growAction->isActive() ? 1.0f : 0.0f)
                - (shrinkAction->isActive() ? 1.0f : 0.0f);
        float scale = s.x() + scaleDelta * dt;
        scale = scale < 0.2f ? 0.2f : (scale > 3.0f ? 3.0f : scale);
        transform->setScale(LVector3D(scale, scale, scale));

        if (colorAction->justTriggered()) {
            ++colorToggleCount;
            redTint = !redTint;
            material->setTint(redTint ? LVector4D(1.0f, 0.3f, 0.3f, 1.0f)
                                      : LVector4D(1.0f, 1.0f, 1.0f, 1.0f));
        }
    };
    triangle->addComponent(logic);

    window->engine()->setRootEntity(root);
    window->engine()->registerAspect(makeInit<L3DLogicAspect>());
    std::shared_ptr<L3DInputAspect> input = makeInit<L3DInputAspect>(window);
    window->engine()->registerAspect(input);

    // ---- FrameGraph ----
    std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
    surface->setWindow(window);
    std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
    cameraSelector->setCamera(camera);
    std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
    clear->setClearColor(LColor(24, 38, 64));
    surface->pushChild(cameraSelector);
    cameraSelector->pushChild(clear);
    window->renderAspect()->setFrameGraphRoot(surface);

    lWarn() << "[lk3d input test] entering frame loop";

#ifdef _WIN32
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(window->winId()));
#endif
    auto lastTime = std::chrono::steady_clock::now();
    auto lastReport = lastTime;
    for (;;) {
#ifdef _WIN32
        MSG msg{};
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!IsWindow(hwnd) || (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            break;
        }
#endif
        const auto now = std::chrono::steady_clock::now();
        const float dt = float(std::chrono::duration<double>(now - lastTime).count());
        lastTime = now;
        window->renderFrame(dt);

        if (std::chrono::duration<double>(now - lastReport).count() >= 1.0) {
            const LVector3D &p = transform->position();
            lWarn() << "[lk3d input] axisX =" << axisX->value()
                    << " axisY =" << axisY->value()
                    << " pos =" << p.x() << p.y() << p.z()
                    << " scale =" << transform->scale3D().x()
                    << " colorToggles =" << colorToggleCount;
            lastReport = now;
        }
    }

    window->shutdown();
    lWarn() << "[lk3d input test] stopped";
    return 0;
}
