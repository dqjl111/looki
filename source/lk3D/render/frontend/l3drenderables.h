#ifndef L3DRENDERABLES_H
#define L3DRENDERABLES_H

#include "lk3D/core/l3dnode.h"
#include "lkgui/math/lmatrix4x4.h"
#include "lkgui/paint/lcolor.h"
#include <vector>

LK_NAMESPACE_BEGIN

class L3DTexture;

// 相机组件：保存投影参数，并提供 view / projection 矩阵。
// 对应 Qt3D 的 QCamera 子类。
class LK3DDEF L3DCamera : public L3DComponent
{
public:
    L3DCamera();

    float fieldOfView() const { return m_fieldOfView; }
    float nearPlane() const { return m_nearPlane; }
    float farPlane() const { return m_farPlane; }

    void setPerspective(float fieldOfView, float nearPlane, float farPlane);
    LMatrix4x4 projectionMatrix(float aspectRatio) const;
    LMatrix4x4 viewMatrix() const;

    void setLookAt(const LVector3D &target);
    void clearLookAt();
    bool hasLookAt() const { return m_hasLookAt; }
    const LVector3D &lookAtTarget() const { return m_lookAtTarget; }

private:
    float m_fieldOfView{45.0f};
    float m_nearPlane{0.1f};
    float m_farPlane{1000.0f};
    LVector3D m_lookAtTarget;
    bool m_hasLookAt{false};
};

// 网格组件：CPU 端顶点数据。
// GPU 提交布局仍为 position4 + color4 + uv2 + normal3 = 13 floats；
// CPU 端额外保留 4 组关节索引/权重，用于 CPU 蒙皮后写回位置与法线。
// 对应 Qt3D 的 QGeometry / QMesh 的简化形态。
class LK3DDEF L3DMesh : public L3DComponent
{
public:
    struct Vertex {
        // 位置：px/py/pz 是模型局部坐标系中的 X/Y/Z 坐标；
        // pw 是齐次坐标分量，通常为 1。
        float px, py, pz, pw;
        // 顶点颜色：RGBA。
        float r, g, b, a;
        // 纹理坐标：UV。
        float u, v;
        // 法线：nx/ny/nz 表示表面朝向，通常是单位向量；
        // 用于光照、背面剔除和反射等计算。模型发生非均匀缩放时，
        // 法线应使用模型矩阵的逆转置矩阵变换。
        float nx, ny, nz;
        // 蒙皮数据：每个顶点最多受 4 个关节影响，权重之和应为 1。
        // 非蒙皮网格保持 jointIndices 全 0、jointWeights 为 {1,0,0,0}。
        uint16_t jointIndices[4];
        float jointWeights[4];
    };

    L3DMesh();

    void setVertices(const std::vector<Vertex> &vertices);
    void setIndices(const std::vector<uint16_t> &indices);
    const std::vector<Vertex> &vertices() const { return m_vertices; }
    const std::vector<uint16_t> &indices() const { return m_indices; }

    // 内置图元，便于框架测试、示例与 glTF 加载失败时的回退。
    static std::shared_ptr<L3DMesh> triangle();
    static std::shared_ptr<L3DMesh> quad(float size = 1.0f);
    static std::shared_ptr<L3DMesh> cube(float size = 1.0f);
    static std::shared_ptr<L3DMesh> sphere(float radius = 0.5f, int rings = 12, int segments = 16);
    static std::shared_ptr<L3DMesh> cylinder(float radius = 0.5f, float height = 1.0f,
                                             int segments = 16);
    static std::shared_ptr<L3DMesh> plane(float width = 1.0f, float depth = 1.0f,
                                          int subdivisions = 1);
    // 环面：主半径 radius（圆环中心到管中心），管半径 minorRadius。
    static std::shared_ptr<L3DMesh> torus(float radius = 1.0f, float minorRadius = 0.4f,
                                          int rings = 48, int slices = 20);
    // 圆锥/圆台：topRadius / bottomRadius，沿 Y 轴长度 length。
    static std::shared_ptr<L3DMesh> cone(float topRadius, float bottomRadius, float length,
                                         int slices = 20, int rings = 1);

private:
    std::vector<Vertex> m_vertices;
    std::vector<uint16_t> m_indices;
};

// 材质组件：颜色调制 + 纹理 + 基础渲染状态（深度/混合/剔除）。
// 对应 Qt3D 的 QMaterial 子类。
// 默认 Unlit（用 tint 直接调制顶点颜色/纹理）；ShadingModel::Phong 时启用
// 法线光照，由 diffuse / ambient / specular / shininess 控制。
class LK3DDEF L3DMaterial : public L3DComponent
{
public:
    enum class BlendMode { None, Alpha, Additive };
    enum class CullMode { None, Front, Back };
    enum class ShadingModel { Unlit, Phong };

    L3DMaterial();

    const LVector4D &tint() const { return m_tint; }
    void setTint(const LVector4D &value);
    void setTint(float r, float g, float b, float a = 1.0f);

    ShadingModel shadingModel() const { return m_shadingModel; }
    void setShadingModel(ShadingModel model);

    const LVector4D &diffuse() const { return m_diffuse; }
    const LVector4D &ambient() const { return m_ambient; }
    const LVector4D &specular() const { return m_specular; }
    float shininess() const { return m_shininess; }
    void setDiffuse(const LVector4D &value);
    void setDiffuse(float r, float g, float b, float a = 1.0f);
    void setDiffuse(const LColor &color);
    void setAmbient(const LVector4D &value);
    void setAmbient(float r, float g, float b, float a = 1.0f);
    void setAmbient(const LColor &color);
    void setSpecular(const LVector4D &value);
    void setSpecular(float r, float g, float b, float a = 1.0f);
    void setSpecular(const LColor &color);
    void setShininess(float value);

    bool depthTest() const { return m_depthTest; }
    bool depthWrite() const { return m_depthWrite; }
    BlendMode blendMode() const { return m_blendMode; }
    CullMode cullMode() const { return m_cullMode; }
    void setDepthTest(bool value);
    void setDepthWrite(bool value);
    void setBlendMode(BlendMode mode);
    void setCullMode(CullMode mode);

    void setTexture(const std::shared_ptr<L3DTexture> &texture);
    std::shared_ptr<L3DTexture> texture() const { return m_texture; }

private:
    LVector4D m_tint{1.0f, 1.0f, 1.0f, 1.0f};
    ShadingModel m_shadingModel{ShadingModel::Unlit};
    LVector4D m_diffuse{1.0f, 1.0f, 1.0f, 1.0f};
    LVector4D m_ambient{0.15f, 0.15f, 0.15f, 1.0f};
    LVector4D m_specular{1.0f, 1.0f, 1.0f, 1.0f};
    float m_shininess{150.0f};
    bool m_depthTest{true};
    bool m_depthWrite{true};
    BlendMode m_blendMode{BlendMode::None};
    CullMode m_cullMode{CullMode::None};
    std::shared_ptr<L3DTexture> m_texture;
};

// Phong 材质：对应 Qt3D 的 QPhongMaterial，默认启用 Phong 光照。
// 典型用法：setDiffuse(LColor(0xbe, 0xb3, 0x2b))。
class LK3DDEF L3DPhongMaterial : public L3DMaterial
{
public:
    L3DPhongMaterial();
};

// 点光源组件：颜色 * 强度，世界坐标由所属实体的变换决定。
// 对应 Qt3D 的 QPointLight。场景中取第一个启用的点光源。
class LK3DDEF L3DPointLight : public L3DComponent
{
public:
    L3DPointLight();

    const LVector3D &color() const { return m_color; }
    float intensity() const { return m_intensity; }
    void setColor(const LVector3D &color);
    void setColor(float r, float g, float b);
    void setIntensity(float intensity);

private:
    LVector3D m_color{1.0f, 1.0f, 1.0f};
    float m_intensity{1.0f};
};

// 层组件：给实体打层标记，配合 L3DLayerFilter 使用。
// 对应 Qt3D 的 QLayer。
class LK3DDEF L3DLayer : public L3DComponent
{
public:
    L3DLayer();
    void setLayer(const std::wstring &layer);
    const std::wstring &layer() const { return m_layer; }
    bool hasLayer(const std::wstring &layer) const { return m_layer == layer; }

private:
    std::wstring m_layer;
};

LK_NAMESPACE_END
#endif
