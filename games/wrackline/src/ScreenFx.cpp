#include "ScreenFx.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

// --- The lens, always there ---
constexpr float kDirt = 0.55f, kHalo = 0.45f, kGrain = 0.022f;
constexpr float kSharpFull = 0.55f, kSharpHalf = 0.95f; // sharpening with the picture at full size, and at half of it

// --- Being hit ---
constexpr float kHitTime = 0.30f, kHitFull = 25.0f; // seconds; the damage that shows at full strength
constexpr float kHitLeast = 0.35f;                  // of a graze
constexpr float kHitShade = 0.60f, kHitContrast = 0.12f;

// --- Close to death ---
constexpr float kLowFrom = 0.35f, kLowFull = 0.10f; // health
constexpr float kLowColour = 0.40f;                 // of the colour gone: what is blue or red still reads as that
constexpr float kLowShade = 0.34f, kLowPulse = 0.12f, kPulsesPerSecond = 0.85f;
constexpr float kLowFollows = 3.0f;                 // 1/s

// --- Down ---
constexpr float kDownFollows = 2.4f, kDownColour = 0.95f, kDownContrast = 0.10f, kDownDark = 0.55f, kDownShade = 0.45f;

// --- Under water ---
// The engine's water_under pass tints, veils and sways what is in the water already. This is only what the eye does.
constexpr float kUnderFollows = 9.0f, kUnderColour = 0.75f, kUnderGreen = 0.35f, kUnderWarm = 0.12f, kUnderDark = 0.8f, kUnderBloom = 0.22f, kUnderShade = 0.35f, kUnderSways = 0.35f;
constexpr float kWetTime = 1.5f;                    // that the water needs to run off the glass after coming up

// --- A blast ---
constexpr float kBlastTime = 0.42f, kBlastReach = 16.0f, kBlastAgain = 0.25f; // s, m, and s before the next one shows
constexpr float kRingGrows = 2.6f, kBlastSmear = 0.8f, kBlastContrast = 0.10f; // picture heights a second

// --- Depth of field ---
// PLACEHOLDER: at 1080p the most distant background softens by about two pixels.
constexpr float kFieldFocus = 9.0f, kFieldStop = 1.4f; // metres, f-stop
constexpr float kTargetMargin = 0.12f, kMarginMin = 2.0f, kMarginMax = 8.0f; // fraction of target depth, bounded in metres
constexpr float kProtected = 4.0f, kFocusReturn = 8.0f; // suit and weapon in metres, speed of returning from aim per second
constexpr float kHipRadius = 2.2f, kAimRadius = 4.0f; // maximum radius in pixels at 1080p
constexpr float kMenuFocus = 0.7f, kMenuStop = 2.0f; // m, f-stop: behind a menu nothing is sharp

// --- What moves ---
constexpr float kShutter = 0.5f, kTurnBlur = 0.35f; // of a frame; the share of it when only the view turns: you have to see where

constexpr float kLongAgo = 1.0e6f;

// Everything below is a function of the time since, so it is the same at any frame rate.
float left(float since, float lasts) { return since < lasts ? 1.0f - since / lasts : 0.0f; }
float follow(float at, float to, float speed, float dt) {
    const float v = to + (at - to) * std::exp(-speed * dt);
    return std::abs(v - to) < 1.0e-3f ? to : v; // exactly there in the end: no residue
}

} // namespace

struct ScreenFx::Impl {
    bool on = true, grain = false;
    float focus = 0.0f;
    float sharpen = kSharpFull;
    float focusRatio = 1.0f; // field distance divided by the current focus distance

    float hit = kLongAgo, hitStrength = 0.0f;     // seconds since
    vec3 hitFrom{0.0f, 0.0f, 1.0f};               // on the way to it
    float blast = kLongAgo, blastStrength = 0.0f;
    vec3 blastAt{0.0f};
    float low = 0.0f, down = 0.0f, under = 0.0f, pulse = 0.0f; // 0..1; the pulse in turns
    float wet = kLongAgo;                         // since the surface was left behind
    bool wasUnder = false;
    std::string held;
    vec3 eye{0.0f}; // only for that

    // What was there before, and what was put there: a value that nobody wrote since goes back first.
    PostProcess base, shown;
    bool changed = false;

    template <typename F> static void each(F&& f) { // every field this class writes
        f(&PostProcess::exposure), f(&PostProcess::contrast), f(&PostProcess::saturation), f(&PostProcess::tint), f(&PostProcess::temperature), f(&PostProcess::sharpen);
        f(&PostProcess::bloomIntensity), f(&PostProcess::bloomRadius), f(&PostProcess::lensDirt), f(&PostProcess::lensHalo), f(&PostProcess::filmGrain);
        f(&PostProcess::focusBlur), f(&PostProcess::focusRange), f(&PostProcess::focusBand), f(&PostProcess::focusDistance), f(&PostProcess::aperture), f(&PostProcess::autoFocus);
        f(&PostProcess::motionBlur), f(&PostProcess::motionBlurTurn);
        f(&PostProcess::edgeShade), f(&PostProcess::edgeShadeFrom), f(&PostProcess::lensWater), f(&PostProcess::lensWobble);
        f(&PostProcess::shock), f(&PostProcess::shockAt), f(&PostProcess::shockRadius), f(&PostProcess::radialBlur);
    }
    void takeBack(PostProcess& p) const {
        if (changed) each([&](auto field) { if (p.*field == shown.*field) p.*field = base.*field; });
    }

    void hitNow(const vec3& from, float strength) {
        const float still = hitStrength * left(hit, kHitTime) * left(hit, kHitTime);
        if (strength < still) return; // twelve rounds of a burst are not twelve jolts
        hit = 0.0f;
        hitStrength = strength;
        if (glm::length(from) > 1e-3f) hitFrom = glm::normalize(from);
    }
    void blastNow(const vec3& at, float strength) {
        if (strength <= 0.0f || blast < kBlastAgain) return;
        blast = 0.0f;
        blastStrength = strength;
        blastAt = at;
    }
};

void ScreenFx::build(Scene&) {
    if (!m) m = std::make_shared<Impl>();
}

void ScreenFx::setGraphics(const GraphicsSettings& g) {
    if (!m) m = std::make_shared<Impl>();
    m->on = g.screenEffects;
    m->grain = g.grain;
    m->focus = math::saturate(g.focusBlur);
    m->sharpen = math::lerp(kSharpHalf, kSharpFull, math::saturate((g.renderScale - 0.5f) / 0.5f));
}

void ScreenFx::play(const FxEvent& e, const vec3& eye) {
    if (!m) return;
    switch (e.type) {
    case Fx::PlayerHit: m->hitNow(e.position - eye, math::clamp(e.strength / kHitFull, kHitLeast, 1.0f)); break;
    case Fx::Shell:
    case Fx::RocketBurst:
    case Fx::LimpetBlast: m->blastNow(e.position, 1.0f - glm::length(e.position - eye) / kBlastReach); break;
    default: break;
    }
}

void ScreenFx::update(Scene& scene, const ScreenState& s, float dt) {
    if (m) m->eye = scene.camera.position;
    apply(scene.environment.post, scene.camera.rotation, s, dt);
}

void ScreenFx::apply(PostProcess& p, const quat& look, const ScreenState& given, float dt) {
    if (!m) return;
    Impl& i = *m;
    i.takeBack(p);
    i.base = p;

    ScreenState s = given;
    if (!i.held.empty()) { // for a picture: as it is just after it began, however many frames that takes
        const vec3 ahead = look * vec3(0, 0, -1), right = look * vec3(1, 0, 0);
        if (i.held == "hit") i.hitNow(right, 1.0f), i.hit = 0.03f, i.hitStrength = 1.0f, i.hitFrom = right;
        if (i.held == "low") s.health = 0.10f;
        if (i.held == "down") s.alive = false;
        if (i.held == "under") s.underWater = 1.0f;
        if (i.held == "wet") i.wet = 0.25f;
        if (i.held == "blast") i.blast = 0.10f, i.blastStrength = 0.8f, i.blastAt = i.eye + ahead * 6.0f + right * 2.0f;
    } else if (s.playing) {
        i.hit = std::min(i.hit + dt, kLongAgo);
        i.blast = std::min(i.blast + dt, kLongAgo);
        i.wet = std::min(i.wet + dt, kLongAgo);
    }

    // --- The lens itself ---
    p.lensDirt = kDirt;
    p.lensHalo = kHalo;
    p.sharpen = i.sharpen;
    p.filmGrain = i.grain ? kGrain : 0.0f;
    const bool field = i.focus > 0.0f && s.playing && s.alive && s.shoulder;
    const bool behindMenu = i.focus > 0.0f && !s.playing;
    // Only a real hit gets a band. A ray into the sky should leave the usual field lens alone.
    const bool target = field && s.aimDistance > 0.0f;
    const float aim = target ? glm::smoothstep(0.0f, 1.0f, s.aim) : 0.0f;
    const float margin = math::clamp(s.aimDistance * kTargetMargin, kMarginMin, kMarginMax);
    const float distance = std::max(kFieldFocus, s.aimDistance + margin);
    const float ratio = math::lerp(1.0f, kFieldFocus / distance, aim);
    // See further immediately. Briefly crossing a post should not throw the background out of focus.
    i.focusRatio = target ? std::min(ratio, follow(i.focusRatio, ratio, kFocusReturn, dt)) : 1.0f;
    p.focusBlur = field || behindMenu ? i.focus : 0.0f;
    p.focusRange = behindMenu ? sd::FocusRange::Both : sd::FocusRange::Far;
    p.autoFocus = false;
    p.focusDistance = behindMenu ? kMenuFocus : kFieldFocus / i.focusRatio;
    p.focusBand = {};
    if (aim > 0.0f) {
        // Never blur the current target as the lens catches up with a nearer surface.
        const float start = std::min(s.aimDistance - margin, p.focusDistance - 2.0f * margin);
        p.focusBand = {std::max(0.0f, start) * aim, kProtected, math::lerp(kHipRadius, kAimRadius, aim)};
    }
    p.aperture = behindMenu ? kMenuStop : kFieldStop;
    p.motionBlur = kShutter;
    p.motionBlurTurn = kTurnBlur;

    if (s.playing) {
        const bool in = s.underWater > 0.0f;
        if (i.wasUnder && !in) i.wet = 0.0f;
        i.wasUnder = in;
        const float low = s.alive ? 1.0f - glm::smoothstep(kLowFull, kLowFrom, s.health) : 0.0f;
        i.low = follow(i.low, low, kLowFollows, dt);
        i.down = follow(i.down, s.alive ? 0.0f : 1.0f, s.alive ? 8.0f : kDownFollows, dt);
        i.under = follow(i.under, in ? 1.0f : 0.0f, kUnderFollows, dt);
        i.pulse = i.low > 0.0f ? std::fmod(i.pulse + dt * kPulsesPerSecond, 1.0f) : 0.0f;
        if (i.held == "low" || i.held == "down" || i.held == "under") i.low = low, i.down = s.alive ? 0.0f : 1.0f, i.under = in ? 1.0f : 0.0f;
    }

    if (i.on && s.playing) {
        const float struck = i.hitStrength * left(i.hit, kHitTime) * left(i.hit, kHitTime);
        const float shaken = i.blastStrength * left(i.blast, kBlastTime) * left(i.blast, kBlastTime);
        const float wet = std::pow(left(i.wet, kWetTime), 1.4f) * (1.0f - i.under);

        p.saturation *= (1.0f - kLowColour * i.low) * (1.0f - kDownColour * i.down) * (1.0f - kUnderColour * i.under);
        p.contrast *= (1.0f + kHitContrast * struck + kBlastContrast * shaken) * (1.0f - kDownContrast * i.down);
        p.tint -= kUnderGreen * i.under; // silt, whatever colour the water is from above
        p.temperature += kUnderWarm * i.under;
        p.exposure -= kDownDark * i.down + kUnderDark * i.under;
        p.bloomIntensity = math::lerp(p.bloomIntensity, kUnderBloom, i.under); // light in water is a glow, not a point
        p.sharpen *= 1.0f - i.under;
        p.lensWobble = kUnderSways * i.under;
        p.lensWater = 0.6f * wet;

        // Dark edges: all round for those that last, from its side for a hit. No side is lost in the other.
        const float beat = 0.5f - 0.5f * std::cos(2.0f * math::kPi * i.pulse);
        const float round = std::max({i.low * (kLowShade + kLowPulse * beat), i.down * kDownShade, i.under * kUnderShade}), side = kHitShade * struck;
        p.edgeShade = round + side - round * side;
        const vec3 at = glm::inverse(look) * i.hitFrom; // x to the right, z to the back
        const vec2 flat(at.x, at.z);
        p.edgeShadeFrom = side > 0.0f && glm::length(flat) > 1e-3f ? glm::normalize(flat) * (side / (side + round)) : vec2(0.0f);

        p.shock = shaken;
        p.shockAt = i.blastAt;
        p.shockRadius = shaken > 0.0f ? 0.05f + kRingGrows * i.blast : 0.0f;
        p.radialBlur = kBlastSmear * shaken * i.blastStrength; // far off you are not thrown, and want to see what it hit
    }
    i.shown = p;
    i.changed = true;
}

void ScreenFx::clear() {
    if (!m) return;
    Impl& i = *m;
    i.hit = i.blast = i.wet = kLongAgo;
    i.hitStrength = i.blastStrength = i.low = i.down = i.under = i.pulse = 0.0f;
    i.focusRatio = 1.0f;
    i.wasUnder = false;
}

bool ScreenFx::hold(const std::string& name) {
    if (!m) m = std::make_shared<Impl>();
    static const char* const kNames[] = {"hit", "low", "down", "under", "wet", "blast"};
    if (std::find(std::begin(kNames), std::end(kNames), name) == std::end(kNames)) return false;
    m->held = name;
    return true;
}

} // namespace wl
