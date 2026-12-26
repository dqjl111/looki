// lk3D Basic Shapes 示例：仿照 Qt3D 的 basic shapes 示例
// （https://doc.qt.io/qt-6/zh/qt3d-basicshapes-cpp-example.html）。
//
// 场景：环面 / 圆锥 / 圆柱 / 长方体 / 平面 / 球体，各自带 Phong 材质与 Qt 示例一致的
// 变换、颜色；点光源位于相机处并随相机移动；相机 45° 透视，初始 (0,0,20) 看向原点。
// 交互：右侧复选框控制各几何体显隐（L3DEntity::setEnabled），鼠标左键拖动环绕相机，
// 滚轮拉近/拉远。渲染走 L3DRhiWidget 离屏路径（Windows 下为 D3D12 RHI）。
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/time/ltimer.h"
#include "lkgui/image/limage.h"
#include "lkgui/lguiapplication.h"
#include "lkgui/paint/lcolor.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/l3drhiwidget.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lkwidgets/core/lapplication.h"
#include "lkwidgets/core/lboxlayout.h"
#include "lkwidgets/widget/lbutton.h"
#include "lkwidgets/widget/llabel.h"
#include "lkwidgets/widget/lmainwindow.h"

#if LOOKI_NAMESPACE
using namespace lk;
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;

LColor rgb(uint32_t value)
{
    return LColor(uint8_t((value >> 16) & 0xffu),
                  uint8_t((value >> 8) & 0xffu),
                  uint8_t(value & 0xffu));
}

// 仿 Qt3DWindow：离屏 RHI 控件 + 第一人称风格相机交互。
class BasicShapesView : public L3DRhiWidget
{
public:
    BasicShapesView(std::shared_ptr<LWidget> parent = nullptr, LFlags<LWindowType> f = 0)
        : L3DRhiWidget(parent, f)
    {
#if defined(_WIN32)
        // 验证 RHI 改造后的 D3D12 离屏路径（HLSL 统一编译、描述符表绑定等）。
        // 可用环境变量 LK3D_API=D3D11 切换回 D3D11 后端做对比。
        const char *api = "D3D11";//std::getenv("LK3D_API");
        config.m_api = (api != nullptr && std::string(api) == "D3D11")
                ? LRhiApi::D3D11 : LRhiApi::D3D12;
#else
        config.m_api = LRhiApi::Vulkan;
#endif
        setMouseTracking(true);
        setFocusPolicy(LFocusPolicy::Strong);
    }

    // 自检用：读回当前离屏渲染结果。
    std::shared_ptr<LImage> captureFrame()
    {
        return grabFramebuffer();
    }

    void setCameraEntity(const std::shared_ptr<L3DEntity> &cameraEntity,
                         const std::shared_ptr<L3DTransform> &cameraTransform,
                         const std::shared_ptr<L3DEntity> &lightEntity,
                         const std::shared_ptr<L3DTransform> &lightTransform)
    {
        m_cameraTransform = cameraTransform;
        m_lightTransform = lightTransform;
        (void)cameraEntity;
        (void)lightEntity;
        updateCamera();
    }

protected:
    void mousePressEvent(std::shared_ptr<LMouseEvent> event) override
    {
        if (event != nullptr && event->button() == LMouseButton::Left) {
            m_dragging = true;
            m_lastPos = event->localPos();
        }
        L3DRhiWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(std::shared_ptr<LMouseEvent> event) override
    {
        if (event != nullptr && event->button() == LMouseButton::Left) {
            m_dragging = false;
        }
        L3DRhiWidget::mouseReleaseEvent(event);
    }

    void mouseMoveEvent(std::shared_ptr<LMouseEvent> event) override
    {
        if (event != nullptr && m_dragging) {
            const LPoint<double> &pos = event->localPos();
            const double dx = pos.m_x - m_lastPos.m_x;
            const double dy = pos.m_y - m_lastPos.m_y;
            m_lastPos = pos;
            // 鼠标水平移动绕 Y 轴旋转，垂直移动改变俯仰角。
            m_yaw -= dx * 0.35;
            m_pitch += dy * 0.35;
            if (m_pitch > 85.0) m_pitch = 85.0;
            if (m_pitch < -85.0) m_pitch = -85.0;
            updateCamera();
        }
        L3DRhiWidget::mouseMoveEvent(event);
    }

    void wheelEvent(std::shared_ptr<LWheelEvent> event) override
    {
        if (event != nullptr) {
            const int delta = event->angleDelta().m_y;
            m_distance -= double(delta) / double(LWheelEvent::DefaultDeltasPerStep) * 1.5;
            if (m_distance < 4.0) m_distance = 4.0;
            if (m_distance > 120.0) m_distance = 120.0;
            updateCamera();
        }
        L3DRhiWidget::wheelEvent(event);
    }

private:
    void updateCamera()
    {
        const double yawRad = m_yaw * kPi / 180.0;
        const double pitchRad = m_pitch * kPi / 180.0;
        const double cp = std::cos(pitchRad);
        const LVector3D eye(float(m_distance * cp * std::sin(yawRad)),
                            float(m_distance * std::sin(pitchRad)),
                            float(m_distance * cp * std::cos(yawRad)));
        if (m_cameraTransform != nullptr) {
            m_cameraTransform->setPosition(eye);
        }
        // 与 Qt 示例一致：点光源得变换跟随相机位置。
        if (m_lightTransform != nullptr) {
            m_lightTransform->setPosition(eye);
        }
    }

    std::shared_ptr<L3DTransform> m_cameraTransform;
    std::shared_ptr<L3DTransform> m_lightTransform;
    bool m_dragging{false};
    LPoint<double> m_lastPos;
    double m_yaw{0.0};
    double m_pitch{0.0};
    double m_distance{20.0};
};

class BasicShapesWindow : public LMainWindow
{
public:
    BasicShapesWindow(std::shared_ptr<LWidget> parent = nullptr)
        : LMainWindow(parent, 0)
    {
    }

    ~BasicShapesWindow() override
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
        setWindowTitle(L"lk3D Basic Shapes");
        resize(1200, 800);

        const LSizePolicy preferred(LSizePolicy::Preferred, LSizePolicy::Preferred);
        const LSizePolicy fixed(LSizePolicy::Preferred, LSizePolicy::Fixed);

        std::shared_ptr<LHBoxLayout> rootLayout = std::make_shared<LHBoxLayout>();
        rootLayout->setSpacing(10);
        rootLayout->setContentsMargins(10, 10, 10, 10);
        setLayout(rootLayout);

        // 左侧：3D 视口
        m_view = makeInit<BasicShapesView>();
        m_view->setSizePolicy(LSizePolicy(LSizePolicy::Expanding, LSizePolicy::Expanding));
        rootLayout->addWidget(m_view);

        // 右侧：说明 + 形状显隐复选框（对应 Qt 示例的 QCommandLinkButton + 6 个 QCheckBox）
        std::shared_ptr<LWidget> sidePanel = makeInit<LWidget>();
        sidePanel->setFixedWidth(300);
        std::shared_ptr<LVBoxLayout> panelLayout = std::make_shared<LVBoxLayout>();
        panelLayout->setContentsMargins(12, 12, 12, 12);
        panelLayout->setSpacing(8);
        sidePanel->setLayout(panelLayout);
        rootLayout->addWidget(sidePanel);

        std::shared_ptr<LLabel> title = makeInit<LLabel>(L"Basic Shapes");
        title->setMinimumHeight(32);
        title->setSizePolicy(fixed);
        panelLayout->addWidget(title);

        std::shared_ptr<LLabel> description = makeInit<LLabel>(
                L"使用右侧复选框切换各几何体的显示。鼠标左键拖动可环绕相机，滚轮缩放。");
        description->setTextAlign(LAlignment::Left | LAlignment::Top | LAlignment::WordWrap);
        description->setMinimumHeight(72);
        description->setSizePolicy(fixed);
        panelLayout->addWidget(description);

        m_torusCheck = addShapeCheck(panelLayout, L"Torus（环面）", preferred);
        m_coneCheck = addShapeCheck(panelLayout, L"Cone（圆锥）", preferred);
        m_cylinderCheck = addShapeCheck(panelLayout, L"Cylinder（圆柱）", preferred);
        m_cuboidCheck = addShapeCheck(panelLayout, L"Cuboid（长方体）", preferred);
        m_planeCheck = addShapeCheck(panelLayout, L"Plane（平面）", preferred);
        m_sphereCheck = addShapeCheck(panelLayout, L"Sphere（球体）", preferred);

        // 复选框默认全部勾选（与 Qt 示例一致），连接信号前已完成初值设置。
        m_torusCheck->sigToggled.connect(this, &BasicShapesWindow::onTorusToggled);
        m_coneCheck->sigToggled.connect(this, &BasicShapesWindow::onConeToggled);
        m_cylinderCheck->sigToggled.connect(this, &BasicShapesWindow::onCylinderToggled);
        m_cuboidCheck->sigToggled.connect(this, &BasicShapesWindow::onCuboidToggled);
        m_planeCheck->sigToggled.connect(this, &BasicShapesWindow::onPlaneToggled);
        m_sphereCheck->sigToggled.connect(this, &BasicShapesWindow::onSphereToggled);
    }

    void showEvent(std::shared_ptr<LEvent> event) override
    {
        LMainWindow::showEvent(event);
        if (m_initialized) {
            return;
        }
        m_initialized = true;
        setupScene();

        m_timer = makeInit<LTimer>();
        // L3DRhiWidget 的渲染发生在 GUI 线程 paintEvent 内，定时器回调必须 Queued 回 GUI 线程。
        m_timer->sigTimeout.connect(this, &BasicShapesWindow::onTick, ConnectionType::Queued);
        m_timer->start(std::chrono::milliseconds(16), true);
        std::cout << "[basic shapes] initialized" << std::endl;
    }

    void closeEvent(std::shared_ptr<LEvent> event) override
    {
        if (m_timer != nullptr) {
            m_timer->stop();
        }
        LMainWindow::closeEvent(event);
    }

private:
    std::shared_ptr<LCheckBox> addShapeCheck(const std::shared_ptr<LVBoxLayout> &layout,
                                             const std::wstring &text,
                                             const LSizePolicy &policy)
    {
        std::shared_ptr<LCheckBox> check = makeInit<LCheckBox>(text);
        check->setChecked(true);
        check->setMinimumHeight(30);
        check->setSizePolicy(policy);
        layout->addWidget(check);
        return check;
    }

    std::shared_ptr<L3DEntity> addShape(const std::shared_ptr<L3DEntity> &root,
                                        const std::shared_ptr<L3DMesh> &mesh,
                                        const LVector3D &scale,
                                        const LVector3D &rotationDegrees,
                                        const LVector3D &position,
                                        const LColor &diffuse)
    {
        std::shared_ptr<L3DEntity> entity = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> transform = makeInit<L3DTransform>();
        transform->setScale(scale);
        transform->setRotation(rotationDegrees);
        transform->setPosition(position);
        std::shared_ptr<L3DPhongMaterial> material = makeInit<L3DPhongMaterial>();
        material->setDiffuse(diffuse);
        entity->addComponent(transform);
        entity->addComponent(mesh);
        entity->addComponent(material);
        root->pushChild(entity);
        return entity;
    }

    void setupScene()
    {
        std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();

        // 相机：45° 透视，近 0.1 远 1000，位置 (0,0,20)，看向原点。
        std::shared_ptr<L3DEntity> cameraEntity = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
        cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 20.0f));
        std::shared_ptr<L3DCamera> camera = makeInit<L3DCamera>();
        camera->setPerspective(45.0f, 0.1f, 1000.0f);
        camera->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
        cameraEntity->addComponent(cameraTransform);
        cameraEntity->addComponent(camera);
        root->pushChild(cameraEntity);

        // 点光源（白色，强度 1），初始与相机重合，由视图类保持跟随相机。
        std::shared_ptr<L3DEntity> lightEntity = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> lightTransform = makeInit<L3DTransform>();
        lightTransform->setPosition(LVector3D(0.0f, 0.0f, 20.0f));
        std::shared_ptr<L3DPointLight> light = makeInit<L3DPointLight>();
        light->setColor(1.0f, 1.0f, 1.0f);
        light->setIntensity(1.0f);
        lightEntity->addComponent(lightTransform);
        lightEntity->addComponent(light);
        root->pushChild(lightEntity);

        // 参数、变换与颜色均取自 Qt3D basic shapes 示例。
        m_torus = addShape(root,
                L3DMesh::torus(1.0f, 0.4f, 100, 20),
                LVector3D(2.0f, 2.0f, 2.0f),
                LVector3D(0.0f, 25.0f, 0.0f),
                LVector3D(5.0f, 4.0f, 0.0f),
                rgb(0xbeb32b));
        m_cone = addShape(root,
                L3DMesh::cone(0.5f, 1.0f, 3.0f, 20, 1),
                LVector3D(1.5f, 1.5f, 1.5f),
                LVector3D(45.0f, 0.0f, 0.0f),
                LVector3D(0.0f, 4.0f, -1.5f),
                rgb(0x928327));
        m_cylinder = addShape(root,
                L3DMesh::cylinder(1.0f, 3.0f, 20),
                LVector3D(1.5f, 1.5f, 1.5f),
                LVector3D(45.0f, 0.0f, 0.0f),
                LVector3D(-5.0f, 4.0f, -1.5f),
                rgb(0x928327));
        m_cuboid = addShape(root,
                L3DMesh::cube(0.5f),
                LVector3D(4.0f, 4.0f, 4.0f),
                LVector3D(0.0f, 0.0f, 0.0f),
                LVector3D(5.0f, -4.0f, 0.0f),
                rgb(0x665423));
        m_plane = addShape(root,
                L3DMesh::plane(2.0f, 2.0f, 1),
                LVector3D(1.3f, 1.3f, 1.3f),
                LVector3D(45.0f, 0.0f, 0.0f),
                LVector3D(0.0f, -4.0f, 0.0f),
                rgb(0xa69929));
        m_sphere = addShape(root,
                L3DMesh::sphere(2.0f, 20, 20),
                LVector3D(1.3f, 1.3f, 1.3f),
                LVector3D(0.0f, 0.0f, 0.0f),
                LVector3D(-5.0f, -4.0f, 0.0f),
                rgb(0xa69929));

        m_view->setCameraEntity(cameraEntity, cameraTransform, lightEntity, lightTransform);
        m_view->setRootEntity(root);

        // FrameGraph：Surface -> CameraSelector -> ClearBuffers -> Viewport
        std::shared_ptr<L3DSurfaceSelector> surface = makeInit<L3DSurfaceSelector>();
        std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
        cameraSelector->setCamera(cameraEntity);
        std::shared_ptr<L3DClearBuffers> clear = makeInit<L3DClearBuffers>();
        clear->setClearColor(rgb(0x4d4d4f));
        std::shared_ptr<L3DViewport> viewport = makeInit<L3DViewport>();
        viewport->setRect(0.0, 0.0, 1.0, 1.0);
        surface->pushChild(cameraSelector);
        cameraSelector->pushChild(clear);
        clear->pushChild(viewport);
        m_view->setFrameGraphRoot(surface);
    }

    void onTick()
    {
        if (m_view != nullptr) {
            m_view->renderFrame(1.0f / 60.0f);
        }
        ++m_frame;
        if (m_frame == 1 || m_frame % 120 == 0) {
            std::cout << "[basic shapes] frame=" << m_frame << std::endl;
        }
        // 自检：设置 LK3D_CAPTURE=<png 路径> 时，渲染若干帧后读回离屏结果并退出。
        const char *capturePath = std::getenv("LK3D_CAPTURE");
        if (!m_captured && m_frame >= 30 && capturePath != nullptr && *capturePath != '\0') {
            m_captured = true;
            reportCapture(capturePath);
            close();
        }
    }

    void reportCapture(const char *path)
    {
        if (m_view == nullptr) {
            return;
        }
        std::shared_ptr<LImage> image = m_view->captureFrame();
        if (image == nullptr) {
            std::cout << "[basic shapes] capture failed: null image" << std::endl;
            return;
        }
        const int width = image->width();
        const int height = image->height();
        std::map<uint32_t, int> histogram;
        for (int y = 0; y < height; ++y) {
            const uint8_t *line = image->scanLine(y);
            if (line == nullptr) {
                continue;
            }
            for (int x = 0; x < width; ++x) {
                const uint8_t *p = line + x * 4;
                const uint32_t value = uint32_t(p[0]) | (uint32_t(p[1]) << 8)
                        | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
                ++histogram[value];
            }
        }
        std::vector<std::pair<int, uint32_t> > sorted;
        for (const auto &entry : histogram) {
            sorted.push_back(std::make_pair(entry.second, entry.first));
        }
        std::sort(sorted.begin(), sorted.end(),
                  [](const std::pair<int, uint32_t> &a, const std::pair<int, uint32_t> &b) {
                      return a.first > b.first;
                  });
        std::cout << "[basic shapes] capture " << width << "x" << height
                  << " uniqueColors=" << histogram.size() << std::endl;
        const size_t topCount = std::min<size_t>(sorted.size(), 10);
        for (size_t i = 0; i < topCount; ++i) {
            const uint32_t color = sorted[i].second;
            std::cout << "  color #" << std::hex << (color & 0xffffffu)
                      << std::dec << " count=" << sorted[i].first << std::endl;
        }
        if (!image->save(path)) {
            std::cout << "[basic shapes] image save failed: " << path << std::endl;
        } else {
            std::cout << "[basic shapes] image saved: " << path << std::endl;
        }
        std::cout.flush();
    }

    void setEntityEnabled(const std::shared_ptr<L3DEntity> &entity, bool enabled)
    {
        if (entity != nullptr) {
            entity->setEnabled(enabled);
        }
    }

    void onTorusToggled(bool on) { setEntityEnabled(m_torus, on); }
    void onConeToggled(bool on) { setEntityEnabled(m_cone, on); }
    void onCylinderToggled(bool on) { setEntityEnabled(m_cylinder, on); }
    void onCuboidToggled(bool on) { setEntityEnabled(m_cuboid, on); }
    void onPlaneToggled(bool on) { setEntityEnabled(m_plane, on); }
    void onSphereToggled(bool on) { setEntityEnabled(m_sphere, on); }

    std::shared_ptr<BasicShapesView> m_view;
    std::shared_ptr<LTimer> m_timer;
    std::shared_ptr<LCheckBox> m_torusCheck;
    std::shared_ptr<LCheckBox> m_coneCheck;
    std::shared_ptr<LCheckBox> m_cylinderCheck;
    std::shared_ptr<LCheckBox> m_cuboidCheck;
    std::shared_ptr<LCheckBox> m_planeCheck;
    std::shared_ptr<LCheckBox> m_sphereCheck;
    std::shared_ptr<L3DEntity> m_torus;
    std::shared_ptr<L3DEntity> m_cone;
    std::shared_ptr<L3DEntity> m_cylinder;
    std::shared_ptr<L3DEntity> m_cuboid;
    std::shared_ptr<L3DEntity> m_plane;
    std::shared_ptr<L3DEntity> m_sphere;
    bool m_initialized{false};
    bool m_captured{false};
    uint32_t m_frame{0};
};

} // namespace

int main(int argc, char **argv)
{
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif
    std::shared_ptr<LApplication> app = makeInit<LApplication>(argc, argv);
    std::shared_ptr<BasicShapesWindow> window = makeInit<BasicShapesWindow>(nullptr);
    window->show();
    return app->exec();
}
