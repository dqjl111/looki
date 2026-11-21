#include "lk3D/render/frontend/l3dframegraph.h"

LK_NAMESPACE_BEGIN

L3DFrameGraphNode::L3DFrameGraphNode(Kind kind)
    : L3DNode(NodeType::FrameGraph)
    , m_kind(kind)
{
}

L3DSurfaceSelector::L3DSurfaceSelector()
    : L3DFrameGraphNode(Kind::SurfaceSelector)
{
}

void L3DSurfaceSelector::setWindow(const std::shared_ptr<LWindow> &window)
{
    m_window = window;
    markDirty();
}

L3DCameraSelector::L3DCameraSelector()
    : L3DFrameGraphNode(Kind::CameraSelector)
{
}

void L3DCameraSelector::setCamera(const std::shared_ptr<L3DEntity> &camera)
{
    m_camera = camera;
    markDirty();
}

L3DClearBuffers::L3DClearBuffers()
    : L3DFrameGraphNode(Kind::ClearBuffers)
    , m_clearColor(24, 38, 64)
{
}

void L3DClearBuffers::setClearColor(const LColor &color)
{
    m_clearColor = color;
    markDirty();
}

L3DViewport::L3DViewport()
    : L3DFrameGraphNode(Kind::Viewport)
{
}

void L3DViewport::setRect(double x, double y, double width, double height)
{
    m_x = x;
    m_y = y;
    m_width = width;
    m_height = height;
    markDirty();
}

L3DRenderTargetSelector::L3DRenderTargetSelector()
    : L3DFrameGraphNode(Kind::RenderTargetSelector)
{
}

void L3DRenderTargetSelector::setName(const std::wstring &name)
{
    m_name = name;
    markDirty();
}

void L3DRenderTargetSelector::setSize(const LSize<int> &size)
{
    m_size = size;
    markDirty();
}

L3DLayerFilter::L3DLayerFilter()
    : L3DFrameGraphNode(Kind::LayerFilter)
{
}

void L3DLayerFilter::setLayer(const std::wstring &layer)
{
    m_layer = layer;
    markDirty();
}

LK_NAMESPACE_END
