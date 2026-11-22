#include "lk3D/render/frontend/l3dskinning.h"
#include "lk3D/core/l3dtransform.h"

LK_NAMESPACE_BEGIN

L3DJoint::L3DJoint()
    : L3DComponent(NodeType::Component)
{
}

void L3DJoint::setIndex(int index)
{
    m_index = index;
    markDirty("jointIndex");
}

void L3DJoint::setBindPose(const LVector3D &position, const LQuaternion &rotation,
                           const LVector3D &scale)
{
    m_bindPosition = position;
    m_bindRotation = rotation.normalized();
    m_bindScale = scale;
    markDirty("bindPose");
}

L3DSkeleton::L3DSkeleton()
    : L3DComponent(NodeType::Component)
{
}

void L3DSkeleton::setJoints(const std::vector<std::shared_ptr<L3DEntity> > &joints)
{
    m_joints = joints;
    markDirty("joints");
}

void L3DSkeleton::setInverseBindMatrices(const std::vector<LMatrix4x4> &matrices)
{
    m_inverseBindMatrices = matrices;
    markDirty("inverseBindMatrices");
}

LMatrix4x4 L3DSkeleton::inverseBindMatrix(int index) const
{
    if (index < 0 || size_t(index) >= m_inverseBindMatrices.size()) {
        return LMatrix4x4();
    }
    return m_inverseBindMatrices[size_t(index)];
}

L3DSkin::L3DSkin()
    : L3DComponent(NodeType::Component)
{
}

void L3DSkin::setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton)
{
    m_skeleton = skeleton;
    m_jointMatrices.clear();
    markDirty("skeleton");
}

void L3DSkin::evaluateMatrices()
{
    std::shared_ptr<L3DSkeleton> skeleton = m_skeleton;
    if (skeleton == nullptr) {
        m_jointMatrices.clear();
        return;
    }

    const std::vector<std::shared_ptr<L3DEntity> > &joints = skeleton->joints();
    m_jointMatrices.resize(joints.size());
    for (size_t i = 0; i < joints.size(); ++i) {
        LMatrix4x4 global;
        if (joints[i] != nullptr) {
            std::shared_ptr<L3DTransform> transform = joints[i]->component<L3DTransform>();
            if (transform != nullptr) {
                global = transform->worldMatrix();
            }
        }
        m_jointMatrices[i] = global * skeleton->inverseBindMatrix(int(i));
    }
}

L3DJointAttachment::L3DJointAttachment()
    : L3DComponent(NodeType::Component)
{
}

void L3DJointAttachment::setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton)
{
    m_skeleton = skeleton;
    markDirty("skeleton");
}

void L3DJointAttachment::setJointIndex(int index)
{
    m_jointIndex = index;
    markDirty("jointIndex");
}

L3DDebugSkeleton::L3DDebugSkeleton()
    : L3DComponent(NodeType::Component)
{
}

void L3DDebugSkeleton::setEnabled(bool enabled)
{
    m_enabled = enabled;
    markDirty("enabled");
}

void L3DDebugSkeleton::setMarkerSize(float size)
{
    m_markerSize = size;
    markDirty("markerSize");
}

void L3DDebugSkeleton::setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton)
{
    m_skeleton = skeleton;
    markDirty("skeleton");
}

LK_NAMESPACE_END
