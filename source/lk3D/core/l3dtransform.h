#ifndef L3DTRANSFORM_H
#define L3DTRANSFORM_H

#include "lk3D/core/l3dnode.h"
#include "lkgui/math/lmatrix4x4.h"
#include "lkgui/math/lvectornd.h"

LK_NAMESPACE_BEGIN

// 空间变换组件：提供局部矩阵与沿实体父链累乘的世界矩阵。
// 对应 Qt3D 的 QTransform。
class LK3DDEF L3DTransform : public L3DComponent
{
public:
    L3DTransform();

    const LVector3D &position() const { return m_position; }
    const LVector3D &rotation() const { return m_rotation; }
    const LVector3D &scale3D() const { return m_scale; }

    void setPosition(const LVector3D &value);
    void setRotation(const LVector3D &degrees);
    void setScale(const LVector3D &value);

    LMatrix4x4 localMatrix() const;
    LMatrix4x4 worldMatrix() const;

private:
    LVector3D m_position;
    LVector3D m_rotation;
    LVector3D m_scale{LVector3D(1.0f, 1.0f, 1.0f)};
};

LK_NAMESPACE_END
#endif
