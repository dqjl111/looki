// lk3D 纹理渲染测试：用一个程序生成的棋盘格纹理贴到四边形上，
// 以可视化验证 L3DTexture -> 后端镜像 -> RHI 上传 -> 采样的完整链路。
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/livar.h"
#include "lkgui/lguiapplication.h"
#include "lk3D/l3dwindow.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dtextures.h"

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
    window->setTitle(L"Looki lk3d Texture Test");
    window->resize(LSize<int>(640, 480));
    window->create();
    window->setVisible(true);
    if (!window->initialize(LRhi::D3D11)) {
        lWarn() << "[lk3d texture] initialize failed";
        return 1;
    }

    std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();

    std::shared_ptr<L3DTexture> texture = makeInit<L3DTexture>();
    std::vector<uint8_t> pixels(4 * 4 * 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const bool red = ((x / 2) + (y / 2)) % 2 == 0;
            const uint8_t *color = red
                    ? reinterpret_cast<const uint8_t *>("\xff\x10\x10\xff")
                    : reinterpret_cast<const uint8_t *>("\x10\x40\xff\xff");
            for (int c = 0; c < 4; ++c) {
                pixels[(y * 4 + x) * 4 + c] = color[c];
            }
        }
    }
    texture->setPixels(pixels, 4, 4);

    std::shared_ptr<L3DMaterial> material = makeInit<L3DMaterial>();
    material->setTint(1.0f, 1.0f, 1.0f, 1.0f);
    material->setTexture(texture);

    std::shared_ptr<L3DEntity> quadEntity = makeInit<L3DEntity>();
    quadEntity->addComponent(L3DMesh::quad(0.75f));
    quadEntity->addComponent(material);
    quadEntity->addComponent(texture);
    root->pushChild(quadEntity);

    std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
    std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
    cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 2.0f));
    camera->addComponent(cameraTransform);
    std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
    cameraComponent->setPerspective(60.0f, 0.1f, 100.0f);
    cameraComponent->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
    camera->addComponent(cameraComponent);
    root->pushChild(camera);

    window->engine()->setRootEntity(root);

    std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
    surface->setWindow(window);
    std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
    cameraSelector->setCamera(camera);
    surface->pushChild(cameraSelector);
    std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
    clear->setClearColor(LColor(20, 30, 50));
    cameraSelector->pushChild(clear);
    window->renderAspect()->setFrameGraphRoot(surface);

    lWarn() << "[lk3d texture] entering frame loop";

#ifdef _WIN32
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(window->winId()));
#endif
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
        if (quitRequested || !IsWindow(hwnd) || (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            break;
        }
#endif
        window->renderFrame(0.016f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    window->shutdown();
    return 0;
}
