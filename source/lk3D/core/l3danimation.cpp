#include "lk3D/core/l3danimation.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3dskinning.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

LK_NAMESPACE_BEGIN

namespace {

constexpr float kPi = 3.14159265358979323846f;

LVector4D interpolateValue(const LVector4D &a, const LVector4D &b, float t)
{
    return LVector4D(a.x() + (b.x() - a.x()) * t,
                     a.y() + (b.y() - a.y()) * t,
                     a.z() + (b.z() - a.z()) * t,
                     a.w() + (b.w() - a.w()) * t);
}

// 找到 time 所在的区间左端；返回 -1 表示早于首帧。
int keyIndexAtTime(const std::vector<L3DAnimationClip::Keyframe> &keys, float time)
{
    if (keys.empty() || time < keys.front().time) {
        return -1;
    }
    for (int i = int(keys.size()) - 1; i >= 0; --i) {
        if (time >= keys[size_t(i)].time) {
            return i;
        }
    }
    return -1;
}

LQuaternion quaternionFromValue(const LVector4D &value)
{
    // glTF 的 rotation VEC4 顺序为 (x, y, z, w)。
    return LQuaternion(value.w(), value.x(), value.y(), value.z()).normalized();
}

LVector3D quaternionToEulerDegrees(const LQuaternion &rotation)
{
    const float x = rotation.x();
    const float y = rotation.y();
    const float z = rotation.z();
    const float w = rotation.scalar();
    const float sinRollCosPitch = 2.0f * (w * x + y * z);
    const float cosRollCosPitch = 1.0f - 2.0f * (x * x + y * y);
    const float roll = std::atan2(sinRollCosPitch, cosRollCosPitch);
    const float sinPitch = 2.0f * (w * y - z * x);
    const float pitch = std::fabs(sinPitch) >= 1.0f
            ? std::copysign(kPi * 0.5f, sinPitch) : std::asin(sinPitch);
    const float sinYawCosPitch = 2.0f * (w * z + x * y);
    const float cosYawCosPitch = 1.0f - 2.0f * (y * y + z * z);
    const float yaw = std::atan2(sinYawCosPitch, cosYawCosPitch);
    const float degrees = 180.0f / kPi;
    return LVector3D(roll * degrees, pitch * degrees, yaw * degrees);
}

LVector3D lerpVector3(const LVector3D &a, const LVector3D &b, float t)
{
    return LVector3D(a.x() + (b.x() - a.x()) * t,
                     a.y() + (b.y() - a.y()) * t,
                     a.z() + (b.z() - a.z()) * t);
}

LVector3D vector3FromValue(const LVector4D &value)
{
    return LVector3D(value.x(), value.y(), value.z());
}

LVector4D quaternionValue(const LQuaternion &rotation)
{
    return LVector4D(rotation.x(), rotation.y(), rotation.z(), rotation.scalar());
}

struct BlendAccumulator {
    LVector4D sum{0.0f, 0.0f, 0.0f, 0.0f};
    LQuaternion rotationSum;
    float totalWeight{0.0f};
    bool hasRotation{false};
};

struct JointBlendState {
    LVector3D baseTranslation;
    LQuaternion baseRotation;
    LVector3D baseScale{1.0f, 1.0f, 1.0f};
    BlendAccumulator translation;
    BlendAccumulator rotation;
    BlendAccumulator scale;
    LVector4D additiveTranslation{0.0f, 0.0f, 0.0f, 0.0f};
    LVector4D additiveScale{0.0f, 0.0f, 0.0f, 0.0f};
    LQuaternion additiveRotation;
};

void accumulateVector(BlendAccumulator &accumulator, const LVector4D &value, float weight)
{
    accumulator.sum = LVector4D(accumulator.sum.x() + value.x() * weight,
                                accumulator.sum.y() + value.y() * weight,
                                accumulator.sum.z() + value.z() * weight,
                                accumulator.sum.w() + value.w() * weight);
    accumulator.totalWeight += weight;
}

void accumulateRotation(BlendAccumulator &accumulator, const LQuaternion &value, float weight)
{
    if (!accumulator.hasRotation) {
        accumulator.rotationSum = value * weight;
        accumulator.hasRotation = true;
    } else {
        LQuaternion reference = accumulator.rotationSum.normalized();
        LQuaternion aligned = value;
        if (LQuaternion::dotProduct(reference, aligned) < 0.0f) {
            aligned = -aligned;
        }
        accumulator.rotationSum = accumulator.rotationSum + aligned * weight;
    }
    accumulator.totalWeight += weight;
}

LVector3D finalizeVector(const LVector3D &base, const BlendAccumulator &accumulator)
{
    if (accumulator.totalWeight <= 1e-6f) {
        return base;
    }
    const LVector3D average(
            accumulator.sum.x() / accumulator.totalWeight,
            accumulator.sum.y() / accumulator.totalWeight,
            accumulator.sum.z() / accumulator.totalWeight);
    const float factor = std::clamp(accumulator.totalWeight, 0.0f, 1.0f);
    return lerpVector3(base, average, factor);
}

LQuaternion finalizeRotation(const LQuaternion &base, const BlendAccumulator &accumulator)
{
    if (!accumulator.hasRotation || accumulator.totalWeight <= 1e-6f) {
        return base;
    }
    const LQuaternion average = accumulator.rotationSum.normalized();
    const float factor = std::clamp(accumulator.totalWeight, 0.0f, 1.0f);
    return LQuaternion::slerp(base, average, factor).normalized();
}

void applyWorldMatrixToTransform(const LMatrix4x4 &world,
                                 const std::shared_ptr<L3DTransform> &transform)
{
    const LVector4D translation = world.column(3);
    transform->setPosition(LVector3D(translation.x(), translation.y(), translation.z()));

    float scaleValues[3];
    for (int c = 0; c < 3; ++c) {
        const LVector4D column = world.column(c);
        scaleValues[c] = std::sqrt(column.x() * column.x()
                                   + column.y() * column.y()
                                   + column.z() * column.z());
        if (scaleValues[c] < 1e-6f) {
            scaleValues[c] = 1.0f;
        }
    }
    transform->setScale(LVector3D(scaleValues[0], scaleValues[1], scaleValues[2]));

    LMatrix3x3 rotation;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            rotation(row, col) = world(row, col) / scaleValues[col];
        }
    }
    transform->setRotation(quaternionToEulerDegrees(
            LQuaternion::fromRotationMatrix(rotation).normalized()));
}

void applyJointBlend(const std::shared_ptr<L3DTransform> &transform,
                     const JointBlendState &blend)
{
    LVector3D translation = finalizeVector(blend.baseTranslation, blend.translation);
    LVector3D scale = finalizeVector(blend.baseScale, blend.scale);
    LQuaternion rotation = finalizeRotation(blend.baseRotation, blend.rotation);

    translation = translation + vector3FromValue(blend.additiveTranslation);
    scale = scale + vector3FromValue(blend.additiveScale);
    rotation = (rotation * blend.additiveRotation).normalized();

    transform->setPosition(translation);
    transform->setRotation(quaternionToEulerDegrees(rotation));
    transform->setScale(scale);
}

class L3DAnimationJob : public L3DJob
{
public:
    L3DAnimationJob(std::shared_ptr<L3DEntity> root, float deltaSeconds)
        : m_root(std::move(root))
        , m_deltaSeconds(deltaSeconds)
    {
        setJobName("animation");
    }

    void run() override
    {
        if (m_root == nullptr) {
            return;
        }

        std::unordered_map<uint64_t, std::shared_ptr<L3DTransform> > jointTransforms;
        std::unordered_map<uint64_t, JointBlendState> blends;

        L3DAspectEngine::traverse(m_root, [this, &jointTransforms, &blends]
                (const std::shared_ptr<L3DEntity> &entity) {
            for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
                std::shared_ptr<L3DAnimator> animator =
                        std::dynamic_pointer_cast<L3DAnimator>(component);
                if (animator != nullptr) {
                    collectAnimator(animator, jointTransforms, blends);
                }
            }
        });

        for (const auto &entry : blends) {
            auto transformIt = jointTransforms.find(entry.first);
            if (transformIt != jointTransforms.end() && transformIt->second != nullptr) {
                applyJointBlend(transformIt->second, entry.second);
            }
        }

        // 骨骼挂点跟随关节世界变换。
        L3DAspectEngine::traverse(m_root, [](const std::shared_ptr<L3DEntity> &entity) {
            for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
                std::shared_ptr<L3DJointAttachment> attachment =
                        std::dynamic_pointer_cast<L3DJointAttachment>(component);
                if (attachment == nullptr || attachment->skeleton() == nullptr) {
                    continue;
                }
                const std::vector<std::shared_ptr<L3DEntity> > &joints =
                        attachment->skeleton()->joints();
                const int index = attachment->jointIndex();
                if (index < 0 || size_t(index) >= joints.size() || joints[size_t(index)] == nullptr) {
                    continue;
                }
                std::shared_ptr<L3DTransform> jointTransform =
                        joints[size_t(index)]->component<L3DTransform>();
                std::shared_ptr<L3DTransform> ownerTransform =
                        entity->component<L3DTransform>();
                if (jointTransform != nullptr && ownerTransform != nullptr) {
                    applyWorldMatrixToTransform(jointTransform->worldMatrix(), ownerTransform);
                }
            }
        });

        // 所有关节更新完毕后再统一求值 skin matrix 调色板。
        L3DAspectEngine::traverse(m_root, [](const std::shared_ptr<L3DEntity> &entity) {
            for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
                std::shared_ptr<L3DSkin> skin = std::dynamic_pointer_cast<L3DSkin>(component);
                if (skin != nullptr) {
                    skin->evaluateMatrices();
                }
            }
        });
    }

private:
    void collectAnimator(const std::shared_ptr<L3DAnimator> &animator,
                         std::unordered_map<uint64_t, std::shared_ptr<L3DTransform> > &transforms,
                         std::unordered_map<uint64_t, JointBlendState> &blends)
    {
        animator->advance(m_deltaSeconds);
        std::shared_ptr<L3DAnimationClip> clip = animator->clip();
        std::shared_ptr<L3DSkeleton> skeleton = animator->skeleton();
        if (!animator->isPlaying() || animator->weight() <= 1e-6f
                || clip == nullptr || skeleton == nullptr) {
            return;
        }

        const std::vector<std::shared_ptr<L3DEntity> > &joints = skeleton->joints();
        const float weight = animator->weight();
        for (const L3DAnimationClip::Channel &channel : clip->channels()) {
            if (channel.jointIndex < 0 || size_t(channel.jointIndex) >= joints.size()) {
                continue;
            }
            const std::shared_ptr<L3DEntity> &joint = joints[size_t(channel.jointIndex)];
            if (joint == nullptr) {
                continue;
            }
            std::shared_ptr<L3DTransform> transform = joint->component<L3DTransform>();
            if (transform == nullptr) {
                continue;
            }
            const uint64_t jointId = joint->id();
            if (transforms.find(jointId) == transforms.end()) {
                transforms[jointId] = transform;
                JointBlendState &state = blends[jointId];
                std::shared_ptr<L3DJoint> jointComponent = joint->component<L3DJoint>();
                if (jointComponent != nullptr) {
                    state.baseTranslation = jointComponent->bindPosition();
                    state.baseRotation = jointComponent->bindRotation();
                    state.baseScale = jointComponent->bindScale();
                } else {
                    state.baseTranslation = transform->position();
                    state.baseRotation =
                            LQuaternion::fromEulerAngles(transform->rotation()).normalized();
                    state.baseScale = transform->scale3D();
                }
            }
            JointBlendState &state = blends[jointId];

            LVector4D value;
            if (channel.path == "rotation") {
                value = quaternionValue(L3DAnimationClip::sampleRotation(channel, animator->time()));
            } else {
                value = L3DAnimationClip::sampleValue(channel, animator->time());
            }

            if (animator->blendMode() == L3DAnimator::BlendMode::Additive) {
                if (channel.path == "translation") {
                    state.additiveTranslation = LVector4D(
                            state.additiveTranslation.x() + value.x() * weight,
                            state.additiveTranslation.y() + value.y() * weight,
                            state.additiveTranslation.z() + value.z() * weight, 0.0f);
                } else if (channel.path == "scale") {
                    state.additiveScale = LVector4D(
                            state.additiveScale.x() + (value.x() - 1.0f) * weight,
                            state.additiveScale.y() + (value.y() - 1.0f) * weight,
                            state.additiveScale.z() + (value.z() - 1.0f) * weight, 0.0f);
                } else if (channel.path == "rotation") {
                    const LQuaternion delta = LQuaternion::nlerp(
                            LQuaternion(), quaternionFromValue(value),
                            std::clamp(weight, 0.0f, 1.0f));
                    state.additiveRotation = (state.additiveRotation * delta).normalized();
                }
                continue;
            }

            if (channel.path == "rotation") {
                accumulateRotation(state.rotation, quaternionFromValue(value), weight);
            } else if (channel.path == "translation") {
                accumulateVector(state.translation, value, weight);
            } else if (channel.path == "scale") {
                accumulateVector(state.scale, value, weight);
            }
        }
    }

    std::shared_ptr<L3DEntity> m_root;
    float m_deltaSeconds{0.0f};
};

} // namespace

L3DAnimationClip::L3DAnimationClip()
    : L3DComponent(NodeType::Component)
{
}

void L3DAnimationClip::setChannels(const std::vector<Channel> &channels)
{
    m_channels = channels;
    markDirty("channels");
}

void L3DAnimationClip::setDuration(float duration)
{
    m_duration = duration;
    markDirty("duration");
}

LVector4D L3DAnimationClip::sampleValue(const Channel &channel, float time)
{
    if (channel.keys.empty()) {
        return LVector4D(0.0f, 0.0f, 0.0f, 0.0f);
    }
    const int index = keyIndexAtTime(channel.keys, time);
    if (index < 0) {
        return channel.keys.front().value;
    }
    if (size_t(index) + 1 >= channel.keys.size()
            || channel.interpolation == Interpolation::Step) {
        return channel.keys[size_t(index)].value;
    }
    const Keyframe &a = channel.keys[size_t(index)];
    const Keyframe &b = channel.keys[size_t(index) + 1];
    const float span = b.time - a.time;
    const float t = span > 1e-6f ? std::clamp((time - a.time) / span, 0.0f, 1.0f) : 0.0f;
    return interpolateValue(a.value, b.value, t);
}

LQuaternion L3DAnimationClip::sampleRotation(const Channel &channel, float time)
{
    if (channel.keys.empty()) {
        return LQuaternion();
    }
    const int index = keyIndexAtTime(channel.keys, time);
    if (index < 0) {
        return quaternionFromValue(channel.keys.front().value);
    }
    if (size_t(index) + 1 >= channel.keys.size()
            || channel.interpolation == Interpolation::Step) {
        return quaternionFromValue(channel.keys[size_t(index)].value);
    }

    const Keyframe &a = channel.keys[size_t(index)];
    const Keyframe &b = channel.keys[size_t(index) + 1];
    LQuaternion qa = quaternionFromValue(a.value);
    LQuaternion qb = quaternionFromValue(b.value);
    if (LQuaternion::dotProduct(qa, qb) < 0.0f) {
        qb = -qb;
    }
    const float span = b.time - a.time;
    const float t = span > 1e-6f ? std::clamp((time - a.time) / span, 0.0f, 1.0f) : 0.0f;
    return LQuaternion::slerp(qa, qb, t).normalized();
}

L3DAnimator::L3DAnimator()
    : L3DComponent(NodeType::Component)
{
}

void L3DAnimator::setClip(const std::shared_ptr<L3DAnimationClip> &clip)
{
    m_clip = clip;
    m_time = 0.0f;
    markDirty("clip");
}

void L3DAnimator::setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton)
{
    m_skeleton = skeleton;
    markDirty("skeleton");
}

void L3DAnimator::setTime(float time)
{
    m_time = time;
    markDirty();
}

void L3DAnimator::setSpeed(float speed)
{
    m_speed = speed;
    markDirty();
}

void L3DAnimator::setPlaying(bool playing)
{
    m_playing = playing;
    markDirty();
}

void L3DAnimator::setLooping(bool looping)
{
    m_looping = looping;
    markDirty();
}

void L3DAnimator::setWeight(float weight)
{
    m_weight = std::max(0.0f, weight);
    markDirty();
}

void L3DAnimator::setBlendMode(BlendMode mode)
{
    m_blendMode = mode;
    markDirty();
}

void L3DAnimator::advance(float deltaSeconds)
{
    if (!m_playing || m_clip == nullptr) {
        return;
    }
    m_time += deltaSeconds * m_speed;
    const float duration = m_clip->duration();
    if (duration <= 0.0f) {
        return;
    }
    if (m_looping) {
        while (m_time >= duration) {
            m_time -= duration;
        }
    } else if (m_time >= duration) {
        m_time = duration;
        m_playing = false;
    }
    if (m_time < 0.0f) {
        m_time = 0.0f;
    }
    markDirty();
}

std::vector<std::shared_ptr<L3DJob> > L3DAnimationAspect::collectJobs(float dt)
{
    std::vector<std::shared_ptr<L3DJob> > result;
    std::shared_ptr<L3DAspectEngine> engine = m_engine.lock();
    if (engine == nullptr || engine->rootEntity() == nullptr) {
        return result;
    }
    result.push_back(std::make_shared<L3DAnimationJob>(engine->rootEntity(), dt));
    return result;
}

LK_NAMESPACE_END
