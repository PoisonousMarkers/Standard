#include "Tuning.h"

namespace ho {

using sd::ComponentBuilder;
using sd::ComponentInfo;

const ComponentInfo& moveTuningInfo() {
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "MoveTuning";
        ComponentBuilder<MoveTuning>(i)
            .field("Walk Speed", &MoveTuning::walkSpeed, {.min = 0.5f, .max = 10, .tooltip = "Metres a second"})
            .field("Run Speed", &MoveTuning::runSpeed, {.min = 0.5f, .max = 15, .tooltip = "Metres a second, holding Shift"})
            .field("Acceleration", &MoveTuning::acceleration, {.min = 1, .max = 40, .tooltip = "How sharply you start, stop and turn. Low glides, high snaps"})
            .field("Night Speed", &MoveTuning::nightSpeed, {.min = 0.1f, .max = 1.5f, .tooltip = "Times the speed after dark"})
            .field("Leaning Speed", &MoveTuning::leanSpeed, {.min = 0, .max = 1, .tooltip = "Times the speed while holding right mouse"})
            .field("Step Height", &MoveTuning::stepHeight, {.min = 0, .max = 1, .tooltip = "Tallest step climbed without stopping, in metres"})
            .field("Steepest Slope", &MoveTuning::maxSlope, {.min = 10, .max = 85, .tooltip = "Degrees; steeper ground is slid down"})
            .field("Gravity", &MoveTuning::gravity, {.min = 0, .max = 3, .tooltip = "Times normal"});
        return i;
    }();
    return info;
}

const ComponentInfo& viewTuningInfo() {
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "ViewTuning";
        ComponentBuilder<ViewTuning>(i)
            .field("Eye Height", &ViewTuning::eyeHeight, {.min = 0.3f, .max = 3, .tooltip = "Metres above the ground"})
            .field("Bump Smoothing", &ViewTuning::heightSmoothing, {.min = 0, .max = 0.5f, .tooltip = "Seconds the eye takes to follow bumps and steps. 0 follows every one"})
            .field("Mouse Speed", &ViewTuning::mouseSpeed, {.min = 0.01f, .max = 0.6f, .tooltip = "Degrees per mouse count"})
            .field("Leaning Mouse Speed", &ViewTuning::leanMouse, {.min = 0.1f, .max = 1.5f, .tooltip = "Times the mouse speed while holding right mouse"})
            .field("Look Smoothing", &ViewTuning::lookSmoothing, {.min = 0, .max = 0.3f, .tooltip = "Seconds the view trails the mouse. 0 = none"})
            .field("Field of View", &ViewTuning::fov, {.min = 30, .max = 110, .tooltip = "Degrees, top to bottom"})
            .field("Leaning Field of View", &ViewTuning::leanFov, {.min = 15, .max = 110, .tooltip = "While holding right mouse"})
            .field("Leaning Rate", &ViewTuning::leanRate, {.min = 0.5f, .max = 30, .tooltip = "How fast the view leans in and out"})
            .field("Head Bob Height", &ViewTuning::bobHeight, {.min = 0, .max = 0.12f, .tooltip = "Metres up and down at a walk"})
            .field("Head Bob Side", &ViewTuning::bobSide, {.min = 0, .max = 0.12f, .tooltip = "Metres side to side at a walk"})
            .field("Stride", &ViewTuning::bobStride, {.min = 0.3f, .max = 4, .tooltip = "Metres walked per bob, for the head and the hand"});
        return i;
    }();
    return info;
}

const ComponentInfo& handTuningInfo() {
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "HandTuning";
        ComponentBuilder<HandTuning>(i)
            .field("Hand with Shears", &HandTuning::shears, {.speed = 0.002f, .tooltip = "Metres right of, above and behind the eye"})
            .field("Hand with Can", &HandTuning::can, {.speed = 0.002f, .tooltip = "Metres right of, above and behind the eye"})
            .field("Hand Turn", &HandTuning::turn, {.speed = 0.2f, .tooltip = "Degrees added to the wrist: nod, turn, roll"})
            .field("Hand Bob Height", &HandTuning::bobHeight, {.min = 0, .max = 0.08f, .tooltip = "Metres up and down at a walk"})
            .field("Hand Bob Side", &HandTuning::bobSide, {.min = 0, .max = 0.08f, .tooltip = "Metres side to side at a walk"})
            .field("Hand Sway", &HandTuning::sway, {.min = 0, .max = 1, .tooltip = "How far the hand trails when you turn"})
            .field("Sway Return", &HandTuning::swayReturn, {.min = 1, .max = 30, .tooltip = "How fast it catches up"});
        return i;
    }();
    return info;
}

const ComponentInfo& lightTuningInfo() {
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "LightTuning";
        ComponentBuilder<LightTuning>(i)
            .field("Brightness", &LightTuning::exposure, {.min = -3, .max = 3, .tooltip = "Added exposure; +1 doubles the light"})
            .field("Sun", &LightTuning::sun, {.min = 0, .max = 4, .tooltip = "Times the hour's sunlight"})
            .field("Sky Light", &LightTuning::ambient, {.min = 0, .max = 4, .tooltip = "Times the hour's light from everywhere"})
            .field("Fog", &LightTuning::fog, {.min = 0, .max = 10, .tooltip = "Times the season's fog"})
            .field("Haze", &LightTuning::haze, {.min = 0, .max = 5, .tooltip = "Times the season's haze in the sky"})
            .field("Day Speed", &LightTuning::daySpeed, {.min = 0, .max = 40, .tooltip = "How fast the day passes. 0 stops the clock"});
        return i;
    }();
    return info;
}

} // namespace ho
