#pragma once
// Plays the animation clips of a skinned model on an entity.
//
//   ModelRef hero = renderer.loadModel("models/hero.glb");
//   Entity e = world().create("Hero");
//   world().add<ModelRenderer>(e, ModelRenderer{hero});
//   world().add<Animator>(e, hero, "idle");               // start looping "idle"
//   ...
//   world().get<Animator>(e).play("wave", 0.25f, false);  // cross-fade over 0.25 s, play once
//
// The Application advances every Animator once per rendered frame (before Scene::update),
// and World::render draws the ModelRenderer with the resulting pose. To attach something
// to a joint, read jointWorldMatrix(world(), e, "hand.R") in Scene::update.
#include "animation/Skeleton.h"
#include "render/Model.h"
#include "scene/World.h"
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct Animator {
    // The skinned model whose clips are played. Left empty, the Animator takes the model
    // of the entity's ModelRenderer on its first update.
    ModelRef model;
    float speed = 1.0f;   // playback rate; negative plays backwards
    bool paused = false;  // freezes the clip and any cross-fade

    Animator() = default;
    // Starts the clip at once (no fade) if the model has it.
    explicit Animator(ModelRef skinnedModel, std::string_view clipName = {}, bool loop = true);

    // Switch to a clip by name, cross-fading from whatever is showing over `fadeSeconds`
    // (0 = cut). The outgoing clip keeps playing during the fade. Returns false and changes
    // nothing if the model has no such clip (with no model yet, the name is kept and looked
    // up once there is one). Playing the current clip again restarts it.
    bool play(std::string_view clipName, float fadeSeconds = 0.2f, bool loop = true);
    // Fade back to the rest pose.
    void stop(float fadeSeconds = 0.2f);

    const std::string& clip() const { return m_current.name; } // empty = rest pose
    bool looping() const { return m_current.loop; }
    float time() const { return m_current.time; }              // seconds into the current clip
    void setTime(float seconds);
    float duration() const;                                    // of the current clip; 0 if none
    // A non-looping clip has reached its end (its start, when playing backwards).
    bool finished() const;
    bool fading() const { return m_fadeDuration > 0.0f; }
    // Weight of the current clip in the blend: rises from 0 to 1 during a cross-fade.
    float fadeWeight() const;
    std::vector<std::string> clipNames() const;

    // Playback state for save games: the clip, where it is, and a cross-fade in
    // progress. A fade that started from a blend (fading while already fading) is
    // restored as a fade from the rest pose.
    struct State {
        std::string clip;      // empty = rest pose
        float time = 0.0f;
        bool loop = true;
        std::string fromClip;  // the clip being faded out, while fading
        float fromTime = 0.0f;
        bool fromLoop = true;
        float fadeTime = 0.0f;
        float fadeDuration = 0.0f; // 0 = not fading
    };
    State state() const;
    // Clips are looked up by name, now or once the model is known.
    void setState(const State& state);

    // Advance by dt seconds (scaled by `speed`) and recompute the pose and matrices.
    // The Application calls this through updateAnimators(); call it yourself only for
    // an Animator that is not in a World.
    void update(float dt);
    // Recompute the pose and matrices without advancing time (after setTime, say).
    void evaluate();

    // Results of the last update / evaluate, one entry per skeleton joint. Empty before
    // the first one, or when there is no skinned model.
    const Pose& pose() const { return m_pose; }
    std::span<const mat4> jointMatrices() const { return m_jointMatrices; } // joint -> model space
    std::span<const mat4> skinMatrices() const { return m_skinMatrices; }   // for Renderer::drawSkinnedMesh

    int findJoint(std::string_view name) const; // -1 if there is none
    // Model-space transform of a joint in the current pose (identity if unknown).
    mat4 jointMatrix(int joint) const;
    mat4 jointMatrix(std::string_view name) const { return jointMatrix(findJoint(name)); }

private:
    struct Layer {
        std::string name; // clip name; what survives a hot reload
        int clip = -1;    // index into model->animations, or -1 for the rest pose
        float time = 0.0f;
        bool loop = true;
    };

    void sync();
    void resolve(Layer& layer) const;
    void advance(Layer& layer, float dt) const;
    void sampleLayer(const Layer& layer, Pose& out) const;
    void beginFade(float fadeSeconds);

    Layer m_current;
    Layer m_previous;              // what the fade comes from, while fading
    bool m_previousFrozen = false; // fade from m_frozen (a snapshot) instead of m_previous
    float m_fadeTime = 0.0f;
    float m_fadeDuration = 0.0f;   // 0 = not fading

    const Model* m_boundModel = nullptr; // what the clip indices were resolved against
    u32 m_boundRevision = 0;

    Pose m_pose, m_scratch, m_frozen;
    std::vector<mat4> m_jointMatrices;
    std::vector<mat4> m_skinMatrices;
};

// Advance every Animator in the world. The Application does this once per rendered
// frame with the real frame time, after the fixed steps and before Scene::update.
void updateAnimators(World& world, float dt);

// World transform of a joint of an animated entity: the entity's world matrix times the
// joint's model-space transform. alpha < 1 uses the entity transform interpolated between
// the last two fixed steps, like rendering does. Without an Animator the rest pose of the
// entity's ModelRenderer is used; an unknown joint gives the entity's own matrix.
mat4 jointWorldMatrix(const World& world, Entity e, std::string_view joint, float alpha = 1.0f);

} // namespace sd
