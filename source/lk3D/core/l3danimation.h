#ifndef L3DANIMATION_H
#define L3DANIMATION_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dnode.h"
#include "lkgui/math/lquaternion.h"
#include "lkgui/math/lvectornd.h"
#include <memory>
#include <string>
#include <vector>

LK_NAMESPACE_BEGIN

class L3DSkeleton;

// 动画剪辑组件：保存按关节索引分组的关键帧通道。
// 对应 Qt3D 的 QAnimationClip。
class LK3DDEF L3DAnimationClip : public L3DComponent
{
public:
    enum class Interpolation { Step, Linear };

    struct Keyframe {
        float time{0.0f};
        LVector4D value;
    };

    struct Channel {
        int jointIndex{-1};
        std::string path;
        Interpolation interpolation{Interpolation::Linear};
        std::vector<Keyframe> keys;
    };

    L3DAnimationClip();

    const std::vector<Channel> &channels() const { return m_channels; }
    void setChannels(const std::vector<Channel> &channels);

    float duration() const { return m_duration; }
    void setDuration(float duration);

    // 线性/阶梯采样；旋转通道应使用 sampleRotation 做球面插值。
    static LVector4D sampleValue(const Channel &channel, float time);
    static LQuaternion sampleRotation(const Channel &channel, float time);

private:
    std::vector<Channel> m_channels;
    float m_duration{0.0f};
};

// 动画播放器组件：绑定剪辑与骨架，维护播放时间。
// 对应 Qt3D 的 QAnimator。
class LK3DDEF L3DAnimator : public L3DComponent
{
public:
    enum class BlendMode { Override, Additive };

    L3DAnimator();

    std::shared_ptr<L3DAnimationClip> clip() const { return m_clip; }
    std::shared_ptr<L3DSkeleton> skeleton() const { return m_skeleton; }

    void setClip(const std::shared_ptr<L3DAnimationClip> &clip);
    void setSkeleton(const std::shared_ptr<L3DSkeleton> &skeleton);

    float time() const { return m_time; }
    void setTime(float time);
    float speed() const { return m_speed; }
    void setSpeed(float speed);
    bool isPlaying() const { return m_playing; }
    void setPlaying(bool playing);
    bool isLooping() const { return m_looping; }
    void setLooping(bool looping);
    float weight() const { return m_weight; }
    void setWeight(float weight);
    BlendMode blendMode() const { return m_blendMode; }
    void setBlendMode(BlendMode mode);

    void advance(float deltaSeconds);

private:
    std::shared_ptr<L3DAnimationClip> m_clip;
    std::shared_ptr<L3DSkeleton> m_skeleton;
    float m_time{0.0f};
    float m_speed{1.0f};
    float m_weight{1.0f};
    BlendMode m_blendMode{BlendMode::Override};
    bool m_playing{false};
    bool m_looping{true};
};

// 动画 Aspect：每帧采样动画、更新关节变换并求值所有蒙皮矩阵。
class LK3DDEF L3DAnimationAspect : public L3DAspect
{
public:
    std::vector<std::shared_ptr<L3DJob> > collectJobs(float dt) override;

    std::string aspectType() const override { return "animation"; }
    std::vector<std::string> aspectDependencies() const override
    {
        return {"input"};
    }
};

LK_NAMESPACE_END
#endif
