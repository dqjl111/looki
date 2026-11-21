#ifndef L3DFRAMEGRAPH_H
#define L3DFRAMEGRAPH_H

#include "lk3D/core/l3dnode.h"
#include "lkgui/lwindow.h"
#include "lkgui/paint/lcolor.h"

LK_NAMESPACE_BEGIN

// FrameGraph 节点基类：子节点按声明顺序构成一帧的渲染通道。
// 对应 Qt3D 的 QFrameGraphNode。
class LK3DDEF L3DFrameGraphNode : public L3DNode
{
public:
    enum class Kind {
        Root,
        SurfaceSelector,
        CameraSelector,
        ClearBuffers,
        Viewport,
        RenderTargetSelector,
        LayerFilter
    };

    explicit L3DFrameGraphNode(Kind kind = Kind::Root);
    Kind kind() const { return m_kind; }

private:
    Kind m_kind;
};

// 选择渲染目标窗口（或离屏表面）。
// 对应 Qt3D 的 QRenderSurfaceSelector。
class LK3DDEF L3DSurfaceSelector : public L3DFrameGraphNode
{
public:
    L3DSurfaceSelector();

    void setWindow(const std::shared_ptr<LWindow> &window);
    std::shared_ptr<LWindow> window() const { return m_window; }

private:
    std::shared_ptr<LWindow> m_window;
};

// 选择本通道使用的相机实体（实体上需挂 L3DCamera）。
// 对应 Qt3D 的 QCameraSelector。
class LK3DDEF L3DCameraSelector : public L3DFrameGraphNode
{
public:
    L3DCameraSelector();

    void setCamera(const std::shared_ptr<L3DEntity> &camera);
    std::shared_ptr<L3DEntity> camera() const { return m_camera; }

private:
    std::shared_ptr<L3DEntity> m_camera;
};

// 指定当前通道的清屏颜色。
// 对应 Qt3D 的 QClearBuffers。
class LK3DDEF L3DClearBuffers : public L3DFrameGraphNode
{
public:
    L3DClearBuffers();

    void setClearColor(const LColor &color);
    const LColor &clearColor() const { return m_clearColor; }

private:
    LColor m_clearColor;
};

// 视口节点：以归一化坐标 [0,1] 指定本通道在渲染目标上的绘制区域。
// 对应 Qt3D 的 QViewport。
class LK3DDEF L3DViewport : public L3DFrameGraphNode
{
public:
    L3DViewport();

    void setRect(double x, double y, double width, double height);
    double x() const { return m_x; }
    double y() const { return m_y; }
    double width() const { return m_width; }
    double height() const { return m_height; }

private:
    double m_x{0.0};
    double m_y{0.0};
    double m_width{1.0};
    double m_height{1.0};
};

// 离屏渲染目标选择器：指定目标纹理尺寸与名称。
// 真正的 RHI 资源由渲染后端按此描述创建；同一 name 复用同一资源。
// 对应 Qt3D 的 QRenderTargetSelector。
class LK3DDEF L3DRenderTargetSelector : public L3DFrameGraphNode
{
public:
    L3DRenderTargetSelector();

    void setName(const std::wstring &name);
    const std::wstring &name() const { return m_name; }
    void setSize(const LSize<int> &size);
    const LSize<int> &size() const { return m_size; }

private:
    std::wstring m_name;
    LSize<int> m_size{0, 0};
};

// 层过滤节点：只渲染带指定层名的实体。
// 对应 Qt3D 的 QLayerFilter。
class LK3DDEF L3DLayerFilter : public L3DFrameGraphNode
{
public:
    L3DLayerFilter();

    void setLayer(const std::wstring &layer);
    const std::wstring &layer() const { return m_layer; }

private:
    std::wstring m_layer;
};

LK_NAMESPACE_END
#endif
