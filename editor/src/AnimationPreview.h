#pragma once
// Edit-mode animation preview (AnimationPreview.cpp): play, pause, loop and scrub the
// clips of a selected skinned model without entering Play, like the particle Simulate
// preview. The preview pose lives in an editor-only Animator that is swapped in just for
// the editor's draw: the entity's own Animator (and what the scene saves) never changes.
// The preview stops when Play starts, when the entity is deselected or destroyed, and
// when its model changes. Also the Animator / ModelRenderer inspectors and the bones
// gizmo. Internal to the editor.
#include "Editor.h"
#include <string>
#include <vector>

namespace sd::editor {

struct AnimationPreviewState {
    bool active = false;
    Entity entity = kNullEntity;
    std::string clip;
    float time = 0.0f;     // seconds into the clip
    bool playing = false;  // advancing (else paused / scrubbing)
    bool loop = true;
    float speed = 1.0f;
};
const AnimationPreviewState& animationPreview();

// The skinned model whose clips `e` can preview (its ModelRenderer's), or nullptr.
const Model* animatedModel(Editor& ed, Entity e);

// Starts the preview of `clip` on `e` from the start, playing. False if the entity has no
// skinned model with that clip.
bool startAnimationPreview(Editor& ed, Entity e, const std::string& clip);
void stopAnimationPreview(Editor& ed);
void pauseAnimationPreview(bool paused);
void setAnimationPreviewLoop(bool loop);
void setAnimationPreviewSpeed(float speed);
// Scrub: jumps to `seconds` (clamped to the clip) and shows that pose.
void setAnimationPreviewTime(Editor& ed, float seconds);
float animationPreviewDuration(Editor& ed);

// Called every frame in edit mode: advances a playing preview by dt * speed and stops it
// when its entity is no longer selected (or gone, or the editor is playing).
void updateAnimationPreview(Editor& ed, float dt);
// Around the editor's world().render(): true swaps the preview pose in, false back out.
void applyAnimationPreview(Editor& ed, bool on);

// Bones of the selected skinned models (and the previewed one), as world-space segments
// from each joint's parent to the joint, in the pose being shown.
void skeletonSegments(Editor& ed, std::vector<std::pair<vec3, vec3>>& out);

// Inspectors: the Animator's clip / loop (saved) and preview transport; the ModelRenderer's
// model materials (read-only) and, when it has clips but no Animator, the preview too.
void registerAnimationInspectors();

} // namespace sd::editor
