#include "animation/Animator.h"
#include "core/Profile.h"
#include <algorithm>
#include <cmath>

namespace sd {

Animator::Animator(ModelRef skinnedModel, std::string_view clipName, bool loop) : model(std::move(skinnedModel)) {
    if (!clipName.empty()) play(clipName, 0.0f, loop);
}

// Clip indices point into model->animations, which a hot reload replaces (and the model
// itself can be swapped): look the clips up by name again whenever either changed.
void Animator::sync() {
    const Model* current = model.get();
    const u32 revision = current ? current->revision : 0;
    if (current == m_boundModel && revision == m_boundRevision) return;
    m_boundModel = current;
    m_boundRevision = revision;
    resolve(m_current);
    resolve(m_previous);
    const size_t joints = current ? current->skeleton.joints.size() : 0;
    // A snapshot of a different skeleton can't be blended; drop the fade.
    if (m_previousFrozen && m_frozen.joints.size() != joints) {
        m_fadeDuration = m_fadeTime = 0.0f;
        m_previousFrozen = false;
    }
    if (m_pose.joints.size() != joints) {
        m_pose.joints.clear();
        m_jointMatrices.clear();
        m_skinMatrices.clear();
    }
}

void Animator::resolve(Layer& layer) const {
    layer.clip = -1;
    if (!model || layer.name.empty()) return;
    for (size_t i = 0; i < model->animations.size(); ++i) {
        if (model->animations[i].name == layer.name) {
            layer.clip = static_cast<int>(i);
            break;
        }
    }
    if (layer.clip >= 0)
        layer.time = wrapClipTime(layer.time, model->animations[static_cast<size_t>(layer.clip)].duration, layer.loop);
}

void Animator::beginFade(float fadeSeconds) {
    if (fadeSeconds <= 0.0f || m_pose.joints.empty()) {
        // Nothing on screen to fade from (or a cut was asked for).
        m_fadeDuration = m_fadeTime = 0.0f;
        m_previousFrozen = false;
        return;
    }
    if (fading()) {
        // Already between two clips: fade from the blend as it looks right now.
        m_frozen = m_pose;
        m_previousFrozen = true;
    } else {
        m_previous = m_current;
        m_previousFrozen = false;
    }
    m_fadeDuration = fadeSeconds;
    m_fadeTime = 0.0f;
}

bool Animator::play(std::string_view clipName, float fadeSeconds, bool loop) {
    sync();
    if (model && !model->findAnimation(clipName)) return false;
    beginFade(fadeSeconds);
    m_current.name = std::string(clipName);
    m_current.loop = loop;
    m_current.time = 0.0f;
    resolve(m_current);
    // Playing backwards starts a one-shot clip from its end.
    if (speed < 0.0f && !loop) m_current.time = duration();
    return true;
}

void Animator::stop(float fadeSeconds) {
    sync();
    beginFade(fadeSeconds);
    m_current = Layer{};
}

float Animator::duration() const {
    if (!model || m_current.name.empty()) return 0.0f;
    if (model.get() == m_boundModel && model->revision == m_boundRevision && m_current.clip >= 0 &&
        static_cast<size_t>(m_current.clip) < model->animations.size())
        return model->animations[static_cast<size_t>(m_current.clip)].duration;
    const AnimationClip* found = model->findAnimation(m_current.name);
    return found ? found->duration : 0.0f;
}

void Animator::setTime(float seconds) { m_current.time = wrapClipTime(seconds, duration(), m_current.loop); }

bool Animator::finished() const {
    if (m_current.name.empty() || m_current.loop) return false;
    return speed < 0.0f ? m_current.time <= 0.0f : m_current.time >= duration();
}

float Animator::fadeWeight() const {
    return fading() ? std::clamp(m_fadeTime / m_fadeDuration, 0.0f, 1.0f) : 1.0f;
}

std::vector<std::string> Animator::clipNames() const {
    std::vector<std::string> names;
    if (model)
        for (const AnimationClip& c : model->animations) names.push_back(c.name);
    return names;
}

Animator::State Animator::state() const {
    State s;
    s.clip = m_current.name;
    s.time = m_current.time;
    s.loop = m_current.loop;
    if (fading()) {
        if (!m_previousFrozen) {
            s.fromClip = m_previous.name;
            s.fromTime = m_previous.time;
            s.fromLoop = m_previous.loop;
        }
        s.fadeTime = m_fadeTime;
        s.fadeDuration = m_fadeDuration;
    }
    return s;
}

void Animator::setState(const State& s) {
    m_current = Layer{s.clip, -1, s.time, s.loop};
    m_previous = Layer{};
    m_previousFrozen = false;
    m_fadeTime = m_fadeDuration = 0.0f;
    if (s.fadeDuration > 0.0f && s.fadeTime < s.fadeDuration) {
        m_previous = Layer{s.fromClip, -1, s.fromTime, s.fromLoop};
        m_fadeTime = std::max(0.0f, s.fadeTime);
        m_fadeDuration = s.fadeDuration;
    }
    // Resolve the clip names again at the next sync (against whatever model is bound).
    m_boundModel = nullptr;
    m_boundRevision = ~0u;
    if (model) sync();
}

void Animator::advance(Layer& layer, float dt) const {
    if (layer.clip < 0 || !model || static_cast<size_t>(layer.clip) >= model->animations.size()) return;
    layer.time = wrapClipTime(layer.time + dt, model->animations[static_cast<size_t>(layer.clip)].duration, layer.loop);
}

void Animator::sampleLayer(const Layer& layer, Pose& out) const {
    const Skeleton& skeleton = model->skeleton;
    out.joints.resize(skeleton.joints.size());
    for (size_t i = 0; i < skeleton.joints.size(); ++i) out.joints[i] = skeleton.joints[i].rest;
    if (layer.clip >= 0 && static_cast<size_t>(layer.clip) < model->animations.size())
        model->animations[static_cast<size_t>(layer.clip)].sample(layer.time, out);
}

void Animator::update(float dt) {
    sync();
    if (!paused && model) {
        advance(m_current, dt * speed);
        if (fading()) {
            if (!m_previousFrozen) advance(m_previous, dt * speed);
            m_fadeTime += std::abs(dt);
            if (m_fadeTime >= m_fadeDuration) {
                m_fadeDuration = m_fadeTime = 0.0f;
                m_previousFrozen = false;
                m_previous = Layer{};
            }
        }
    }
    evaluate();
}

void Animator::evaluate() {
    sync();
    if (!model || !model->skinned()) {
        m_pose.joints.clear();
        m_jointMatrices.clear();
        m_skinMatrices.clear();
        return;
    }
    sampleLayer(m_current, m_pose);
    if (fading()) {
        const float w = fadeWeight();
        if (m_previousFrozen) {
            blendPoses(m_frozen, m_pose, w, m_pose);
        } else {
            sampleLayer(m_previous, m_scratch);
            blendPoses(m_scratch, m_pose, w, m_pose);
        }
    }
    computeJointMatrices(model->skeleton, m_pose, m_jointMatrices);
    computeSkinMatrices(model->skeleton, m_jointMatrices, m_skinMatrices);
}

int Animator::findJoint(std::string_view name) const { return model ? model->skeleton.find(name) : -1; }

mat4 Animator::jointMatrix(int joint) const {
    if (joint < 0) return mat4(1.0f);
    const size_t index = static_cast<size_t>(joint);
    if (index < m_jointMatrices.size()) return m_jointMatrices[index];
    // Not evaluated yet: the rest pose.
    if (model && index < model->restJointMatrices.size()) return model->restJointMatrices[index];
    return mat4(1.0f);
}

void updateAnimators(World& world, float dt) {
    SD_PROFILE_SCOPE("Animation");
    for (auto [e, animator] : world.view<Animator>().each()) {
        if (!animator.model) {
            if (const ModelRenderer* mr = world.tryGet<ModelRenderer>(e)) animator.model = mr->model;
        }
        animator.update(dt);
    }
}

mat4 jointWorldMatrix(const World& world, Entity e, std::string_view joint, float alpha) {
    if (!world.valid(e)) return mat4(1.0f);
    const mat4 entity = alpha < 1.0f ? world.interpolatedWorldMatrix(e, alpha) : world.worldMatrix(e);
    if (const Animator* animator = world.registry().try_get<Animator>(e); animator && animator->model)
        return entity * animator->jointMatrix(joint);
    // No Animator (or one that hasn't met its model yet): the model's rest pose.
    if (const ModelRenderer* mr = world.registry().try_get<ModelRenderer>(e); mr && mr->model) {
        const int index = mr->model->skeleton.find(joint);
        if (index >= 0 && static_cast<size_t>(index) < mr->model->restJointMatrices.size())
            return entity * mr->model->restJointMatrices[static_cast<size_t>(index)];
    }
    return entity;
}

} // namespace sd
