#pragma once
// What happens to the picture itself for a moment: being hit, close to death, under water, a blast nearby,
// looking down the sight. For the eye only. It must never hide a target: the middle of the picture stays clear,
// colours stay apart, and no tint is red or yellow.
#include "Graphics.h"
#include "Sim.h"

namespace wl {

struct ScreenState {
    float health = 1.0f;     // 0..1
    bool alive = true;
    float underWater = 0.0f; // metres the camera is below the surface; 0: above it
    float aim = 0.0f;        // 0 from the hip .. 1 down the sight
    bool shoulder = false;   // the camera follows the player, rather than watching from elsewhere
    float aimDistance = 0.0f; // metres from the camera, zero when the aim ray missed
    bool playing = true;     // false behind a menu: only the lens itself, and time stands still
};

class ScreenFx {
public:
    void build(Scene& scene);
    void setGraphics(const GraphicsSettings& g);
    void play(const FxEvent& e, const vec3& eye);   // hits and blasts
    void update(Scene& scene, const ScreenState& s, float dt); // each frame, after Weather::update
    // The same without a scene. Whatever it changed is put back first, so it doesn't matter if the picture's
    // values are written afresh each frame or only once.
    void apply(PostProcess& p, const quat& look, const ScreenState& s, float dt);
    void clear();
    // --screen: one of them held at its strongest, for pictures. False if there is none of that name.
    bool hold(const std::string& name); // "hit", "low", "down", "under", "wet", "blast"

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
