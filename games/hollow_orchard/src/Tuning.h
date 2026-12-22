#pragma once
// The numbers behind how walking, looking and holding a tool feel. Everything reads them from
// here every frame, so the settings panel (F1) can change them while you play; the values below
// are the game's own.
#include "scene/Reflection.h"

namespace ho {

struct MoveTuning {
    float walkSpeed = 3.0f; // m/s
    float runSpeed = 5.0f;
    float nightSpeed = 0.8f; // times the speed after dark
    float leanSpeed = 0.35f; // times the speed while leaning in to study
    float acceleration = 12.0f;
    float stepHeight = 0.4f;
    float maxSlope = 50.0f; // degrees
    float gravity = 1.0f;   // times normal
};

struct ViewTuning {
    float eyeHeight = 1.62f;
    float heightSmoothing = 0.09f; // seconds the eye takes to follow bumps in the ground
    float mouseSpeed = 0.126f;     // degrees per count
    float leanMouse = 0.59f;       // times the mouse speed while leaning in
    float lookSmoothing = 0.0f;    // seconds
    float fov = 75.0f;             // degrees, top to bottom
    float leanFov = 52.0f;
    float leanRate = 6.0f;
    float bobHeight = 0.0f; // metres
    float bobSide = 0.0f;
    float bobStride = 1.43f; // metres walked per up and down
};

struct HandTuning {
    sd::vec3 shears{0.24f, -0.22f, -0.42f}; // the wrist: right, up, back from the eye
    sd::vec3 can{0.28f, -0.24f, -0.6f};
    sd::vec3 turn{0.0f}; // degrees added to the wrist: nod, turn, roll
    float bobHeight = 0.012f;
    float bobSide = 0.006f;
    float sway = 0.12f; // how far the hand trails behind a turn of the head
    float swayReturn = 9.0f;
};

struct LightTuning { // times what the season and the hour ask for
    float exposure = 0.0f; // EV added
    float sun = 1.0f;
    float ambient = 1.0f;
    float fog = 1.0f;
    float haze = 1.0f;
    float daySpeed = 1.0f;
};

struct Tuning {
    MoveTuning move;
    ViewTuning view;
    HandTuning hand;
    LightTuning light;
};

const sd::ComponentInfo& moveTuningInfo();
const sd::ComponentInfo& viewTuningInfo();
const sd::ComponentInfo& handTuningInfo();
const sd::ComponentInfo& lightTuningInfo();

} // namespace ho
