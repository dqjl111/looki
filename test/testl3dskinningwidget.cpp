// lk3D widget 用例：在 LMainWindow 中嵌入 L3DRhiWidget，显示 glTF 骨骼动画。
// RHI 渲染到离屏纹理后由 widget 自身合成，不依赖原生子窗口。
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/time/ltimer.h"
#include "lkgui/lguiapplication.h"
#include "lk3D/core/l3danimation.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/l3drhiwidget.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dskinning.h"
#include "lk3D/render/loaders/l3dgltfloader.h"
#include "lkwidgets/core/lapplication.h"
#include "lkwidgets/core/lboxlayout.h"
#include "lkwidgets/widget/lmainwindow.h"

#if LOOKI_NAMESPACE
using namespace lk;
#endif

namespace {

std::string base64Encode(const std::vector<uint8_t> &bytes)
{
    static const char *chars =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t part = (uint32_t(bytes[i]) << 16)
                | (i + 1 < bytes.size() ? uint32_t(bytes[i + 1]) << 8 : 0)
                | (i + 2 < bytes.size() ? uint32_t(bytes[i + 2]) : 0);
        result.push_back(chars[(part >> 18) & 63]);
        result.push_back(chars[(part >> 12) & 63]);
        result.push_back(i + 1 < bytes.size() ? chars[(part >> 6) & 63] : '=');
        result.push_back(i + 2 < bytes.size() ? chars[part & 63] : '=');
    }
    return result;
}

template<class T>
void appendBytes(std::vector<uint8_t> &out, const std::vector<T> &values)
{
    const uint8_t *begin = reinterpret_cast<const uint8_t *>(values.data());
    out.insert(out.end(), begin, begin + values.size() * sizeof(T));
}

std::vector<float> identityMatrix()
{
    std::vector<float> values(16, 0.0f);
    for (int i = 0; i < 4; ++i) {
        values[size_t(i) * 4 + size_t(i)] = 1.0f;
    }
    return values;
}

// 一个自包含的 glTF 2.0 骨骼动画：两个关节、一个蒙皮三角形，
// 动画把子关节从 y=2 移到 y=3，顶点由两个关节各占 0.5 权重驱动。
std::string buildSkinnedGltf()
{
    const std::vector<float> positions = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
    };
    const std::vector<uint8_t> joints = {
            0, 1, 0, 0,
            0, 1, 0, 0,
            0, 1, 0, 0,
    };
    const std::vector<float> weights = {
            0.5f, 0.5f, 0.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 0.0f,
    };
    const std::vector<uint16_t> indices = {0, 1, 2};
    std::vector<float> inverseBindMatrices;
    for (int i = 0; i < 2; ++i) {
        const std::vector<float> matrix = identityMatrix();
        inverseBindMatrices.insert(inverseBindMatrices.end(), matrix.begin(), matrix.end());
    }
    const std::vector<float> animationTimes = {0.0f, 1.0f};
    const std::vector<float> animationValues = {
            0.0f, 2.0f, 0.0f,
            0.0f, 3.0f, 0.0f,
    };

    std::vector<uint8_t> bytes;
    appendBytes(bytes, positions);
    appendBytes(bytes, joints);
    appendBytes(bytes, weights);
    appendBytes(bytes, indices);
    bytes.insert(bytes.end(), 2, 0);
    appendBytes(bytes, inverseBindMatrices);
    appendBytes(bytes, animationTimes);
    appendBytes(bytes, animationValues);

    std::string json =
            "{\"asset\":{\"version\":\"2.0\"},"
            "\"scene\":0,\"scenes\":[{\"nodes\":[0,2]}],"
            "\"nodes\":["
            "{\"name\":\"JointRoot\",\"translation\":[1,0,0],\"children\":[1]},"
            "{\"name\":\"JointChild\",\"translation\":[0,2,0]},"
            "{\"name\":\"SkinnedMesh\",\"mesh\":0,\"skin\":0}],"
            "\"skins\":[{\"joints\":[0,1],\"inverseBindMatrices\":4}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{"
            "\"POSITION\":0,\"JOINTS_0\":1,\"WEIGHTS_0\":2},\"indices\":3}]}],"
            "\"animations\":[{\"samplers\":[{\"input\":5,\"output\":6,"
            "\"interpolation\":\"LINEAR\"}],\"channels\":[{\"sampler\":0,"
            "\"target\":{\"node\":1,\"path\":\"translation\"}}]}],"
            "\"buffers\":[{\"byteLength\":" + std::to_string(bytes.size())
            + ",\"uri\":\"data:application/octet-stream;base64,"
            + base64Encode(bytes) + "\"}],"
            "\"bufferViews\":["
            "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
            "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":12},"
            "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":48},"
            "{\"buffer\":0,\"byteOffset\":96,\"byteLength\":6},"
            "{\"buffer\":0,\"byteOffset\":104,\"byteLength\":128},"
            "{\"buffer\":0,\"byteOffset\":232,\"byteLength\":8},"
            "{\"buffer\":0,\"byteOffset\":240,\"byteLength\":24}],"
            "\"accessors\":["
            "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
            "{\"bufferView\":1,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
            "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
            "{\"bufferView\":3,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"},"
            "{\"bufferView\":4,\"componentType\":5126,\"count\":2,\"type\":\"MAT4\"},"
            "{\"bufferView\":5,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},"
            "{\"bufferView\":6,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"}]}";
    return json;
}

std::shared_ptr<L3DEntity> findEntityByName(const std::shared_ptr<L3DEntity> &root,
                                            const std::string &name)
{
    std::shared_ptr<L3DEntity> found;
    L3DAspectEngine::traverse(root, [&found, &name](const std::shared_ptr<L3DEntity> &entity) {
        if (found == nullptr && entity->name() == name) {
            found = entity;
        }
    });
    return found;
}

class LSkinnedMeshDemoWindow : public LMainWindow
{
public:
    LSkinnedMeshDemoWindow(std::shared_ptr<LWidget> parent)
        : LMainWindow(parent, 0)
    {
    }

    ~LSkinnedMeshDemoWindow() override
    {
        if (m_timer != nullptr) {
            m_timer->stop();
        }
        if (m_view != nullptr) {
            m_view->shutdown();
        }
    }

protected:
    void initSpecific() override
    {
        LMainWindow::initSpecific();
        setWindowTitle(L"lk3D 骨骼动画示例");
        resize(900, 600);

        std::shared_ptr<LVBoxLayout> layout = std::make_shared<LVBoxLayout>();
        setLayout(layout);

        m_view = makeInit<L3DRhiWidget>();
        m_view->setClearColor(LColor(24, 38, 64));
        layout->addWidget(m_view);
        std::cout << "[skinning demo] L3DRhiWidget created" << std::endl;
    }

    void showEvent(std::shared_ptr<LEvent> event) override
    {
        LMainWindow::showEvent(event);
        if (m_initialized) {
            return;
        }
        m_initialized = true;

        if (!m_view->initialize(LRhi::D3D11)) {
            lWarn() << "[skinning demo] L3DRhiWidget initialize failed";
            return;
        }
        setupScene();

        m_timer = makeInit<LTimer>();
        // L3DRhiWidget 的 renderOnce() 会直接读写 RHI 资源和 m_pixels，
        // 必须留在 GUI 线程；交互 resize 期间的 Queued 事件由平台层泵送。
        m_timer->sigTimeout.connect(this, &LSkinnedMeshDemoWindow::onTick,
                                    ConnectionType::Queued);
        m_timer->start(std::chrono::milliseconds(16), true);
        std::cout << "[skinning demo] initialized" << std::endl;
    }

    void closeEvent(std::shared_ptr<LEvent> event) override
    {
        if (m_timer != nullptr) {
            m_timer->stop();
        }
        LMainWindow::closeEvent(event);
    }

private:
    void setupScene()
    {
        L3DGlTFLoader::Result loaded = L3DGlTFLoader::loadFromMemory(buildSkinnedGltf());
        if (!loaded.success()) {
            lWarn() << "[skinning demo] failed to load inline glTF";
            return;
        }

        m_animator = loaded.root->component<L3DAnimator>();
        m_jointChild = findEntityByName(loaded.root, "JointChild");
        std::cout << "[skinning demo] gltf loaded=" << loaded.success()
                  << " animator=" << (m_animator != nullptr)
                  << " jointChild=" << (m_jointChild != nullptr) << std::endl;

        if (m_animator != nullptr && m_animator->skeleton() != nullptr) {
            std::shared_ptr<L3DDebugSkeleton> debug = makeInit<L3DDebugSkeleton>();
            debug->setSkeleton(m_animator->skeleton());
            debug->setMarkerSize(0.18f);
            loaded.root->addComponent(debug);
            m_animator->setLooping(true);
            m_animator->setPlaying(true);
        }

        std::shared_ptr<L3DEntity> camera = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
        cameraTransform->setPosition(LVector3D(1.0f, 1.25f, 3.5f));
        std::shared_ptr<L3DCamera> cameraComponent = makeInit<L3DCamera>();
        cameraComponent->setPerspective(55.0f, 0.1f, 100.0f);
        cameraComponent->setLookAt(LVector3D(1.0f, 1.25f, 0.0f));
        camera->addComponent(cameraTransform);
        camera->addComponent(cameraComponent);
        loaded.root->pushChild(camera);

        m_view->setRootEntity(loaded.root);

        std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
        std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
        cameraSelector->setCamera(camera);
        std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
        clear->setClearColor(LColor(24, 38, 64));
        surface->pushChild(cameraSelector);
        cameraSelector->pushChild(clear);
        m_view->setFrameGraphRoot(surface);
    }

    void onTick()
    {
        if (m_view == nullptr) {
            return;
        }
        m_view->renderFrame(1.0f / 60.0f);

        ++m_frame;
        if (m_frame > 3 && m_frame % 60 != 0) {
            return;
        }
        float jointY = -1.0f;
        if (m_jointChild != nullptr) {
            std::shared_ptr<L3DTransform> transform =
                    m_jointChild->component<L3DTransform>();
            if (transform != nullptr) {
                jointY = transform->position().y();
            }
        }
        std::cout << "[skinning demo] frame=" << m_frame
                  << " animTime=" << (m_animator != nullptr ? m_animator->time() : 0.0f)
                  << " jointY=" << jointY
                  << " target=" << m_view->targetSize().width()
                  << "x" << m_view->targetSize().height() << std::endl;
    }

    std::shared_ptr<L3DRhiWidget> m_view;
    std::shared_ptr<LTimer> m_timer;
    std::shared_ptr<L3DAnimator> m_animator;
    std::shared_ptr<L3DEntity> m_jointChild;
    bool m_initialized{false};
    uint32_t m_frame{0};
};

} // namespace

int main(int argc, char **argv)
{
    std::cout << "[skinning demo] main" << std::endl;
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif

    std::shared_ptr<LApplication> app = makeInit<LApplication>(argc, argv);
    std::shared_ptr<LSkinnedMeshDemoWindow> window =
            makeInit<LSkinnedMeshDemoWindow>(nullptr);
    window->show();
    return app->exec();
}
