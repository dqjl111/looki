#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dtextures.h"
#include "lk3D/core/l3dtransform.h"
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
