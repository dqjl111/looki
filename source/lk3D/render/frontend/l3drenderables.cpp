#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dtextures.h"
#include "lk3D/core/l3dtransform.h"
#include <algorithm>
#include <cmath>

LK_NAMESPACE_BEGIN

namespace {
constexpr float kPi = 3.14159265358979323846f;

L3DMesh::Vertex makeVertex(float x, float y, float z,
                           float r, float g, float b, float a,
                           float u, float v,
                           float nx, float ny, float nz)
{
    return L3DMesh::Vertex{x, y, z, 1.0f, r, g, b, a, u, v, nx, ny, nz,
                           {0, 0, 0, 0}, {1.0f, 0.0f, 0.0f, 0.0f}};
}
} // namespace

L3DCamera::L3DCamera()
    : L3DComponent(NodeType::Camera)
{
}

void L3DCamera::setPerspective(float fieldOfView, float nearPlane, float farPlane)
{
    m_fieldOfView = fieldOfView;
    m_nearPlane = nearPlane;
    m_farPlane = farPlane;
    markDirty();
}

LMatrix4x4 L3DCamera::projectionMatrix(float aspectRatio) const
{
    LMatrix4x4 result;
    result.perspective(m_fieldOfView, aspectRatio, m_nearPlane, m_farPlane);
    return result;
}

void L3DCamera::setLookAt(const LVector3D &target)
{
    m_lookAtTarget = target;
    m_hasLookAt = true;
    markDirty();
}

void L3DCamera::clearLookAt()
{
    m_hasLookAt = false;
    markDirty();
}

LMatrix4x4 L3DCamera::viewMatrix() const
{
    std::shared_ptr<L3DEntity> owner = entity();
    if (owner == nullptr) {
        return LMatrix4x4();
    }
    std::shared_ptr<L3DTransform> transform = owner->component<L3DTransform>();
    if (transform == nullptr) {
        return LMatrix4x4();
    }

    // 标准列向量管线：view = inverse(world)。
    const LMatrix4x4 world = transform->worldMatrix();
    if (m_hasLookAt) {
        const LVector4D eye4 = world.column(3);
        const LVector3D eye(eye4.x(), eye4.y(), eye4.z());
        LMatrix4x4 view;
        view.lookAt(eye, m_lookAtTarget, LVector3D(0.0f, 1.0f, 0.0f));
        return view;
    }
    return world.inverted();
}

L3DMesh::L3DMesh()
    : L3DComponent(NodeType::Mesh)
{
}

void L3DMesh::setVertices(const std::vector<Vertex> &vertices)
{
    m_vertices = vertices;
    markDirty("vertices");
}

void L3DMesh::setIndices(const std::vector<uint16_t> &indices)
{
    m_indices = indices;
    markDirty("indices");
}

std::shared_ptr<L3DMesh> L3DMesh::triangle()
{
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices(3);
    vertices[0] = makeVertex( 0.0f,  0.55f, 0.0f, 1.0f, 0.35f, 0.20f, 1.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f);
    vertices[1] = makeVertex(-0.50f, -0.45f, 0.0f, 0.30f, 1.0f, 0.45f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
    vertices[2] = makeVertex( 0.50f, -0.45f, 0.0f, 0.20f, 0.45f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
    mesh->setVertices(vertices);
    mesh->setIndices({0, 1, 2});
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::quad(float size)
{
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    const float s = size;
    std::vector<Vertex> vertices;
    vertices.push_back(makeVertex(-s, -s, 0.0f, 1,1,1,1, 0,0, 0,0,1));
    vertices.push_back(makeVertex( s, -s, 0.0f, 1,1,1,1, 1,0, 0,0,1));
    vertices.push_back(makeVertex( s,  s, 0.0f, 1,1,1,1, 1,1, 0,0,1));
    vertices.push_back(makeVertex(-s,  s, 0.0f, 1,1,1,1, 0,1, 0,0,1));
    mesh->setVertices(vertices);
    mesh->setIndices({0, 1, 2, 0, 2, 3});
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::cube(float size)
{
    struct Face {
        float nx, ny, nz;
        float corners[4][3];
    };
    const float s = size;
    const Face faces[6] = {
        { 1, 0, 0, {{ s,-s,-s}, { s,-s, s}, { s, s, s}, { s, s,-s}}},
        {-1, 0, 0, {{-s,-s, s}, {-s,-s,-s}, {-s, s,-s}, {-s, s, s}}},
        { 0, 1, 0, {{-s, s,-s}, { s, s,-s}, { s, s, s}, {-s, s, s}}},
        { 0,-1, 0, {{-s,-s, s}, { s,-s, s}, { s,-s,-s}, {-s,-s,-s}}},
        { 0, 0, 1, {{-s,-s, s}, { s,-s, s}, { s, s, s}, {-s, s, s}}},
        { 0, 0,-1, {{ s,-s,-s}, {-s,-s,-s}, {-s, s,-s}, { s, s,-s}}},
    };
    const float uvs[4][2] = {{0,0}, {1,0}, {1,1}, {0,1}};

    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    vertices.reserve(24);
    indices.reserve(36);
    for (const Face &face : faces) {
        const uint16_t base = uint16_t(vertices.size());
        for (int i = 0; i < 4; ++i) {
            vertices.push_back(makeVertex(face.corners[i][0], face.corners[i][1], face.corners[i][2],
                                          1,1,1,1, uvs[i][0], uvs[i][1],
                                          face.nx, face.ny, face.nz));
        }
        indices.push_back(base);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::sphere(float radius, int rings, int segments)
{
    if (rings < 2) rings = 2;
    if (segments < 3) segments = 3;
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    for (int r = 0; r <= rings; ++r) {
        const float v = float(r) / float(rings);
        const float phi = v * kPi;
        for (int s = 0; s <= segments; ++s) {
            const float u = float(s) / float(segments);
            const float theta = u * 2.0f * kPi;
            const float nx = std::sin(phi) * std::cos(theta);
            const float ny = std::cos(phi);
            const float nz = std::sin(phi) * std::sin(theta);
            vertices.push_back(makeVertex(radius * nx, radius * ny, radius * nz,
                                          1,1,1,1, u, v, nx, ny, nz));
        }
    }
    const uint16_t stride = uint16_t(segments + 1);
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const uint16_t a = uint16_t(r) * stride + uint16_t(s);
            const uint16_t b = a + 1;
            const uint16_t c = a + stride;
            const uint16_t d = c + 1;
            indices.push_back(a); indices.push_back(c); indices.push_back(b);
            indices.push_back(b); indices.push_back(c); indices.push_back(d);
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::cylinder(float radius, float height, int segments)
{
    if (segments < 3) segments = 3;
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    const float half = height * 0.5f;

    for (int s = 0; s <= segments; ++s) {
        const float u = float(s) / float(segments);
        const float theta = u * 2.0f * kPi;
        const float nx = std::cos(theta);
        const float nz = std::sin(theta);
        vertices.push_back(makeVertex(radius * nx, -half, radius * nz,
                                      1,1,1,1, u, 0, nx, 0, nz));
        vertices.push_back(makeVertex(radius * nx,  half, radius * nz,
                                      1,1,1,1, u, 1, nx, 0, nz));
    }
    for (int s = 0; s < segments; ++s) {
        const uint16_t a = uint16_t(s) * 2;
        indices.push_back(a); indices.push_back(a + 1); indices.push_back(a + 2);
        indices.push_back(a + 1); indices.push_back(a + 3); indices.push_back(a + 2);
    }

    for (int cap = 0; cap < 2; ++cap) {
        const float y = cap == 0 ? half : -half;
        const float ny = cap == 0 ? 1.0f : -1.0f;
        const uint16_t center = uint16_t(vertices.size());
        vertices.push_back(makeVertex(0, y, 0, 1,1,1,1, 0.5f, 0.5f, 0, ny, 0));
        for (int s = 0; s <= segments; ++s) {
            const float theta = float(s) / float(segments) * 2.0f * kPi;
            const float x = std::cos(theta);
            const float z = std::sin(theta);
            vertices.push_back(makeVertex(radius * x, y, radius * z,
                                          1,1,1,1, 0.5f + 0.5f * x, 0.5f + 0.5f * z, 0, ny, 0));
        }
        for (int s = 0; s < segments; ++s) {
            if (cap == 0) {
                indices.push_back(center);
                indices.push_back(center + uint16_t(s) + 1);
                indices.push_back(center + uint16_t(s) + 2);
            } else {
                indices.push_back(center);
                indices.push_back(center + uint16_t(s) + 2);
                indices.push_back(center + uint16_t(s) + 1);
            }
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::torus(float radius, float minorRadius, int rings, int slices)
{
    if (rings < 3) rings = 3;
    if (slices < 3) slices = 3;
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    const uint32_t expected = uint32_t(rings + 1) * uint32_t(slices + 1);
    if (expected > 65535) {
        // uint16 索引上限，必要时降低细分。
        const double scale = std::sqrt(65535.0 / double(expected));
        rings = (std::max)(3, int(rings * scale));
        slices = (std::max)(3, int(slices * scale));
    }
    vertices.reserve(size_t(rings + 1) * size_t(slices + 1));
    indices.reserve(size_t(rings) * size_t(slices) * 6);

    for (int r = 0; r <= rings; ++r) {
        const float u = float(r) / float(rings) * 2.0f * kPi;
        const float cu = std::cos(u);
        const float su = std::sin(u);
        for (int s = 0; s <= slices; ++s) {
            const float v = float(s) / float(slices) * 2.0f * kPi;
            const float cv = std::cos(v);
            const float sv = std::sin(v);
            const float nx = cv * cu;
            const float ny = sv;
            const float nz = cv * su;
            const float ringRadius = radius + minorRadius * cv;
            vertices.push_back(makeVertex(ringRadius * cu, minorRadius * sv, ringRadius * su,
                                          1, 1, 1, 1,
                                          float(r) / float(rings), float(s) / float(slices),
                                          nx, ny, nz));
        }
    }
    const uint16_t stride = uint16_t(slices + 1);
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < slices; ++s) {
            const uint16_t a = uint16_t(r) * stride + uint16_t(s);
            const uint16_t b = a + 1;
            const uint16_t c = a + stride;
            const uint16_t d = c + 1;
            indices.push_back(a); indices.push_back(c); indices.push_back(b);
            indices.push_back(b); indices.push_back(c); indices.push_back(d);
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::cone(float topRadius, float bottomRadius, float length,
                                       int slices, int rings)
{
    if (slices < 3) slices = 3;
    if (rings < 1) rings = 1;
    if (topRadius < 0.0f) topRadius = 0.0f;
    if (bottomRadius < 0.0f) bottomRadius = 0.0f;
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    const float half = length * 0.5f;
    const uint32_t expected = uint32_t(rings + 1) * uint32_t(slices + 1)
            + uint32_t(slices + 1) * 2 + 2;
    if (expected > 65535) {
        const double scale = std::sqrt(65535.0 / double(expected));
        rings = (std::max)(1, int(rings * scale));
        slices = (std::max)(3, int(slices * scale));
    }
    vertices.reserve(size_t(rings + 1) * size_t(slices + 1) + size_t(slices + 1) * 2 + 2);
    indices.reserve(size_t(rings) * size_t(slices) * 6 + size_t(slices) * 12);

    // 侧面：法线由母线斜率决定（(cos*x, bottom-top, sin*x) 归一化）。
    for (int r = 0; r <= rings; ++r) {
        const float t = float(r) / float(rings);
        const float y = -half + length * t;
        const float ringRadius = bottomRadius + (topRadius - bottomRadius) * t;
        for (int s = 0; s <= slices; ++s) {
            const float u = float(s) / float(slices);
            const float theta = u * 2.0f * kPi;
            const float cx = std::cos(theta);
            const float sz = std::sin(theta);
            float nx = cx * length;
            float ny = bottomRadius - topRadius;
            float nz = sz * length;
            const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 1e-6f) {
                nx /= len;
                ny /= len;
                nz /= len;
            }
            vertices.push_back(makeVertex(ringRadius * cx, y, ringRadius * sz,
                                          1, 1, 1, 1, u, t, nx, ny, nz));
        }
    }
    const uint16_t stride = uint16_t(slices + 1);
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < slices; ++s) {
            const uint16_t a = uint16_t(r) * stride + uint16_t(s);
            const uint16_t b = a + 1;
            const uint16_t c = a + stride;
            const uint16_t d = c + 1;
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }

    // 顶盖 / 底盖（半径大于 0 时才生成）。
    struct Cap {
        float y;
        float ny;
        float capRadius;
        bool flip;
    };
    const Cap caps[2] = {
        { half, 1.0f, topRadius, false },
        { -half, -1.0f, bottomRadius, true },
    };
    for (const Cap &cap : caps) {
        if (cap.capRadius <= 1e-6f) {
            continue;
        }
        const uint16_t center = uint16_t(vertices.size());
        vertices.push_back(makeVertex(0.0f, cap.y, 0.0f, 1,1,1,1, 0.5f, 0.5f,
                                      0.0f, cap.ny, 0.0f));
        for (int s = 0; s <= slices; ++s) {
            const float theta = float(s) / float(slices) * 2.0f * kPi;
            const float x = std::cos(theta);
            const float z = std::sin(theta);
            vertices.push_back(makeVertex(cap.capRadius * x, cap.y, cap.capRadius * z,
                                          1,1,1,1, 0.5f + 0.5f * x, 0.5f + 0.5f * z,
                                          0.0f, cap.ny, 0.0f));
        }
        for (int s = 0; s < slices; ++s) {
            if (!cap.flip) {
                indices.push_back(center);
                indices.push_back(center + uint16_t(s) + 1);
                indices.push_back(center + uint16_t(s) + 2);
            } else {
                indices.push_back(center);
                indices.push_back(center + uint16_t(s) + 2);
                indices.push_back(center + uint16_t(s) + 1);
            }
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

std::shared_ptr<L3DMesh> L3DMesh::plane(float width, float depth, int subdivisions)
{
    if (subdivisions < 1) subdivisions = 1;
    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    const int n = subdivisions;

    for (int z = 0; z <= n; ++z) {
        const float v = float(z) / float(n);
        for (int x = 0; x <= n; ++x) {
            const float u = float(x) / float(n);
            vertices.push_back(makeVertex((u - 0.5f) * width, 0.0f, (v - 0.5f) * depth,
                                          1,1,1,1, u, v, 0, 1, 0));
        }
    }
    const uint16_t stride = uint16_t(n + 1);
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            const uint16_t a = uint16_t(z) * stride + uint16_t(x);
            const uint16_t b = a + 1;
            const uint16_t c = a + stride;
            const uint16_t d = c + 1;
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

L3DMaterial::L3DMaterial()
    : L3DComponent(NodeType::Material)
{
}

void L3DMaterial::setTint(const LVector4D &value)
{
    m_tint = value;
    markDirty("tint");
}

void L3DMaterial::setTint(float r, float g, float b, float a)
{
    setTint(LVector4D(r, g, b, a));
}

void L3DMaterial::setShadingModel(ShadingModel model)
{
    if (m_shadingModel != model) {
        m_shadingModel = model;
        markDirty("shadingModel");
    }
}

void L3DMaterial::setDiffuse(const LVector4D &value)
{
    m_diffuse = value;
    markDirty("diffuse");
}

void L3DMaterial::setDiffuse(float r, float g, float b, float a)
{
    setDiffuse(LVector4D(r, g, b, a));
}

void L3DMaterial::setDiffuse(const LColor &color)
{
    setDiffuse(LVector4D(color.m_red / 255.0f, color.m_green / 255.0f,
                         color.m_blue / 255.0f, color.m_alpha / 255.0f));
}

void L3DMaterial::setAmbient(const LVector4D &value)
{
    m_ambient = value;
    markDirty("ambient");
}

void L3DMaterial::setAmbient(float r, float g, float b, float a)
{
    setAmbient(LVector4D(r, g, b, a));
}

void L3DMaterial::setAmbient(const LColor &color)
{
    setAmbient(LVector4D(color.m_red / 255.0f, color.m_green / 255.0f,
                         color.m_blue / 255.0f, color.m_alpha / 255.0f));
}

void L3DMaterial::setSpecular(const LVector4D &value)
{
    m_specular = value;
    markDirty("specular");
}

void L3DMaterial::setSpecular(float r, float g, float b, float a)
{
    setSpecular(LVector4D(r, g, b, a));
}

void L3DMaterial::setSpecular(const LColor &color)
{
    setSpecular(LVector4D(color.m_red / 255.0f, color.m_green / 255.0f,
                          color.m_blue / 255.0f, color.m_alpha / 255.0f));
}

void L3DMaterial::setShininess(float value)
{
    m_shininess = value;
    markDirty("shininess");
}

L3DPhongMaterial::L3DPhongMaterial()
    : L3DMaterial()
{
    setShadingModel(L3DMaterial::ShadingModel::Phong);
}

L3DPointLight::L3DPointLight()
    : L3DComponent(NodeType::Component)
{
}

void L3DPointLight::setColor(const LVector3D &color)
{
    m_color = color;
    markDirty("color");
}

void L3DPointLight::setColor(float r, float g, float b)
{
    setColor(LVector3D(r, g, b));
}

void L3DPointLight::setIntensity(float intensity)
{
    m_intensity = intensity;
    markDirty("intensity");
}

void L3DMaterial::setDepthTest(bool value)
{
    if (m_depthTest != value) {
        m_depthTest = value;
        markDirty();
    }
}

void L3DMaterial::setDepthWrite(bool value)
{
    if (m_depthWrite != value) {
        m_depthWrite = value;
        markDirty();
    }
}

void L3DMaterial::setBlendMode(BlendMode mode)
{
    if (m_blendMode != mode) {
        m_blendMode = mode;
        markDirty();
    }
}

void L3DMaterial::setCullMode(CullMode mode)
{
    if (m_cullMode != mode) {
        m_cullMode = mode;
        markDirty();
    }
}

void L3DMaterial::setTexture(const std::shared_ptr<L3DTexture> &texture)
{
    if (m_texture != texture) {
        m_texture = texture;
        markDirty("texture");
    }
}

L3DLayer::L3DLayer()
    : L3DComponent(NodeType::Component)
{
}

void L3DLayer::setLayer(const std::wstring &layer)
{
    m_layer = layer;
    markDirty();
}

LK_NAMESPACE_END
