// lk3d FrameGraph 补全测试：Viewport + LayerFilter + 混合/深度状态。
// 命令参数：无=默认  layer=层过滤  viewport=半屏视口  blend=半透明
#include <chrono>
#include <iostream>
#include <string>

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
    std::string mode = argc > 1 ? argv[1] : "default";

    std::shared_ptr<LGuiApplication> app = makeInit<LGuiApplication>(argc, argv);
    std::shared_ptr<L3DWindow> window = makeInit<L3DWindow>();
    window->setTitle(L"Looki lk3d FrameGraph Test");
    window->resize(LSize<int>(800, 600));
    window->create();
    window->setVisible(true);
    if (!window->initialize(LRhi::D3D11)) {
        lWarn() << "[lk3d fg test] init failed";
        return 1;
    }

    std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();

    // 两个三角形，分别属于层 A / 层 B。
    std::shared_ptr<L3DEntity> triA = makeInit<L3DEntity>();
    triA->addComponent(L3DMesh::triangle());
    std::shared_ptr<L3DMaterial> matA = makeInit<L3DMaterial>();
    matA->setTint(1.0f, 0.3f, 0.3f, 1.0f);
    triA->addComponent(matA);
    std::shared_ptr<L3DTransform> trA = makeInit<L3DTransform>();
    trA->setPosition(LVector3D(-0.9f, 0.0f, 0.0f));
    triA->addComponent(trA);
    std::shared_ptr<L3DLayer> layerA = makeInit<L3DLayer>();
    layerA->setLayer(L"A");
    triA->addComponent(layerA);
    root->pushChild(triA);

    std::shared_ptr<L3DEntity> triB = makeInit<L3DEntity>();
    triB->addComponent(L3DMesh::triangle());
    std::shared_ptr<L3DMaterial> matB = makeInit<L3DMaterial>();
    matB->setTint(0.3f, 0.6f, 1.0f, 1.0f);
    if (mode == "blend") {
        matB->setBlendMode(L3DMaterial::BlendMode::Alpha);
        matB->setTint(0.3f, 0.6f, 1.0f, 0.5f);
    }
    triB->addComponent(matB);
    std::shared_ptr<L3DTransform> trB = makeInit<L3DTransform>();
    trB->setPosition(LVector3D(0.9f, 0.0f, 0.0f));
    triB->addComponent(trB);
    std::shared_ptr<L3DLayer> layerB = makeInit<L3DLayer>();
    layerB->setLayer(L"B");
    triB->addComponent(layerB);
    root->pushChild(triB);

    // 相机：正视原点。
    std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
    std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
    cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 2.2f));
    std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
    cameraComponent->setPerspective(60.0f, 0.1f, 100.0f);
    cameraComponent->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
    camera->addComponent(cameraTransform);
    camera->addComponent(cameraComponent);
    root->pushChild(camera);

    window->engine()->setRootEntity(root);

    // FrameGraph：Surface -> Camera -> (Viewport?) -> (LayerFilter?) -> ClearBuffers
    std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
    surface->setWindow(window);
    std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
    cameraSelector->setCamera(camera);
    surface->pushChild(cameraSelector);

    std::shared_ptr<L3DFrameGraphNode> tail = cameraSelector;
    if (mode == "viewport") {
        std::shared_ptr<L3DViewport> viewport = makeInit<L3DViewport>();
        viewport->setRect(0.0, 0.0, 0.5, 1.0);   // 左半屏
        tail->pushChild(viewport);
        tail = viewport;
    }
    if (mode == "layer") {
        std::shared_ptr<L3DLayerFilter> filter = makeInit<L3DLayerFilter>();
        filter->setLayer(L"A");                 // 只显示红色三角形
        tail->pushChild(filter);
        tail = filter;
    }
    std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
    clear->setClearColor(LColor(24, 38, 64));
    tail->pushChild(clear);
    window->renderAspect()->setFrameGraphRoot(surface);

    lWarn() << "[lk3d fg test] mode =" << mode.c_str() << " entering loop";

#ifdef _WIN32
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(window->winId()));
#endif
    auto lastTime = std::chrono::steady_clock::now();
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
        auto now = std::chrono::steady_clock::now();
        float dt = float(std::chrono::duration<double>(now - lastTime).count());
        lastTime = now;
        window->renderFrame(dt);
    }
    window->shutdown();
    lWarn() << "[lk3d fg test] stopped";
    return 0;
}
