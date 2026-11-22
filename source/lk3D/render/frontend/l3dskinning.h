#ifndef L3DSKINNING_H
#define L3DSKINNING_H

#include "lk3D/core/l3dnode.h"
#include "lkgui/math/lmatrix4x4.h"
#include "lkgui/math/lquaternion.h"
#include <memory>
#include <vector>

LK_NAMESPACE_BEGIN

// 关节组件：记录该实体在骨架中的索引。对应 Qt3D 的 QJoint。
class LK3DDEF L3DJoint : public L3DComponent
{
public:
    L3DJoint();

    int index() const { return m_index; }
    void setIndex(int index);

    void setBindPose(const LVector3D &position, const LQuaternion &rotation,
                     const LVector3D &scale);
    const LVector3D &bindPosition() const { return m_bindPosition; }
    const LQuaternion &bindRotation() const { return m_bindRotation; }
    const LVector3D &bindScale() const { return m_bindScale; }

private:
    int m_index{-1};
    LVector3D m_bindPosition;
    LQuaternion m_bindRotation;
    LVector3D m_bindScale{1.0f, 1.0f, 1.0f};
};

// 骨架组件：保存关节实体与逆绑定矩阵。对应 Qt3D 的 QSkeleton。
class LK3DDEF L3DSkeleton : public L3DComponent
{
public:
    L3DSkeleton();

    const std::vector<std::shared_ptr<L3DEntity> > &joints() const { return m_joints; }
    const std::vector<LMatrix4x4> &inverseBindMatrices() const { return m_inverseBindMatrices; }

    void setJoints(const std::vector<std::shared_ptr<L3DEntity> > &joints);
    void setInverseBindMatrices(const std::vector<LMatrix4x4> &matrices);

    int jointCount() const { return int(m_joints.size()); }
    LMatrix4x4 inverseBindMatrix(int index) const;

private:
    std::vector<std::shared_ptr<L3DEntity> > m_joints;
    std::vector<LMatrix4x4> m_inverseBindMatrices;
};

// 蒙皮组件：保存骨架引用，并缓存每帧计算出的 skin matrix 调色板。
// 对应 Qt3D 的 QSkinning / QSkinnedMesh 组合。
class LK3DDEF L3DSkin : public L3DComponent
{
public:
    L3DSkin();

    std::shared_ptr<L3DSkeleton> skeleton() const { return m_skeleton; }
    void setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton);

    const std::vector<LMatrix4x4> &jointMatrices() const { return m_jointMatrices; }

    // skinMatrix = globalJointMatrix * inverseBindMatrix。
    // 动画 job 更新关节变换后调用，渲染同步阶段只读取结果。
    void evaluateMatrices();

private:
    std::shared_ptr<L3DSkeleton> m_skeleton;
    std::vector<LMatrix4x4> m_jointMatrices;
};

// 骨骼挂点组件：把宿主实体的局部变换跟随指定关节的世界变换。
// 适合武器、特效等需要绑定到骨骼的对象。
class LK3DDEF L3DJointAttachment : public L3DComponent
{
public:
    L3DJointAttachment();

    std::shared_ptr<L3DSkeleton> skeleton() const { return m_skeleton; }
    void setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton);
    int jointIndex() const { return m_jointIndex; }
    void setJointIndex(int index);

private:
    std::shared_ptr<L3DSkeleton> m_skeleton;
    int m_jointIndex{-1};
};

// 骨骼调试组件：启用后渲染器会为骨架的每个关节绘制三轴标记。
class LK3DDEF L3DDebugSkeleton : public L3DComponent
{
public:
    L3DDebugSkeleton();

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    float markerSize() const { return m_markerSize; }
    void setMarkerSize(float size);
    std::shared_ptr<L3DSkeleton> skeleton() const { return m_skeleton; }
    void setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton);

private:
    bool m_enabled{true};
    float m_markerSize{0.12f};
    std::shared_ptr<L3DSkeleton> m_skeleton;
};

LK_NAMESPACE_END
#endif
