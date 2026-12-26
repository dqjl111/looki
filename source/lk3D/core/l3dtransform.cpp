#include "lk3D/core/l3dtransform.h"

LK_NAMESPACE_BEGIN

L3DTransform::L3DTransform()
    : L3DComponent(NodeType::Transform)
{
}

void L3DTransform::setPosition(const LVector3D &value)
{
    m_position = value;
    markDirty("position");
}

void L3DTransform::setRotation(const LVector3D &degrees)
{
    m_rotation = degrees;
    markDirty("rotation");
}

void L3DTransform::setScale(const LVector3D &value)
{
    m_scale = value;
    markDirty("scale");
}

LMatrix4x4 L3DTransform::localMatrix() const
{
    // LMatrix4x4 的就地变换都是右乘：依次右乘后得到
    //   T * Rx * Ry * Rz * S
    // 对列向量顶点先缩放、再依次绕 X/Y/Z 旋转、最后平移，与 QTransform 语义一致。
    LMatrix4x4 result;
    result.translate(m_position);
    result.rotate(m_rotation.x(), 1.0f, 0.0f, 0.0f);
    result.rotate(m_rotation.y(), 0.0f, 1.0f, 0.0f);
    result.rotate(m_rotation.z(), 0.0f, 0.0f, 1.0f);
    result.scale(m_scale);
    return result;
}

LMatrix4x4 L3DTransform::worldMatrix() const
{
    LMatrix4x4 result = localMatrix();
    std::shared_ptr<L3DEntity> owner = entity();
    while (owner != nullptr) {
        std::shared_ptr<L3DEntity> parent = std::dynamic_pointer_cast<L3DEntity>(owner->parent());
        if (parent == nullptr) {
            break;
        }
        std::shared_ptr<L3DTransform> parentTransform = parent->component<L3DTransform>();
        if (parentTransform != nullptr) {
            result = parentTransform->localMatrix() * result;
        }
        owner = parent;
    }
    return result;
}

LK_NAMESPACE_END
