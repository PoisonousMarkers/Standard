#pragma once
// The display by itself, over a picture of a place, to look at and to judge without playing for it:
//   wrackline --hud <situation> [--hud-back <picture>] [--size W H] --frames 60 --capture a.png --hidden
// Everything it says is made up and depends only on the situation and the time, so each picture can be taken again.
#include "Hud.h"
#include "RaidHud.h"

namespace wl {

struct HudStageOptions {
    int situation = 0;  // see kSituations in HudStage.cpp; 0: not this
    std::string back;   // a picture file; "": plain grey as the sky is
    bool bare = false;  // without the raid's part
};

class HudStage : public Scene {
public:
    explicit HudStage(HudStageOptions o) : m_how(std::move(o)) {}
    void onEnter() override;
    void render(Renderer& renderer, float alpha) override;

private:
    HudStageOptions m_how;
    Hud m_hud;
    RaidHud m_raidHud;
    float m_time = 0.0f; // counted in steps of a sixtieth, so films are even
    int m_frame = 0;
};

} // namespace wl
