#pragma once
// Tweens and timers: animate values over time and run callbacks later.
//
//   tweens.to(m_fade, 1.0f, 0.5f);                                   // float, 0.5 s, inOutQuad
//   tweens.to(m_tint, vec4(1, 0, 0, 1), 2.0f, ease::linear).delay(1.0f).onComplete([] { ... });
//   tweens.custom(0.3f, [this](float t) {                            // ECS data: look it up by entity
//       if (auto* tr = world().tryGet<Transform>(e)) tr->scale = vec3(math::lerp(1.0f, 1.5f, t));
//   }, ease::outBack).loops(2).yoyo(true);
//   tweens.after(2.0f, [] { ... });                                  // once, in 2 s
//   TweenId blink = tweens.every(0.5f, [] { ... });                  // forever, every 0.5 s
//   tweens.cancel(blink);
//
// Lifetime: to() keeps a raw reference to its target. The target must outlive the
// tween, or the tween must be cancelled first. Don't point it at component data in
// a World (storage moves when entities are added or removed): use custom() with an
// entity lookup inside the lambda instead.
//
// Where they live: Scene::tweens dies with its scene (use it for gameplay);
// Application::tweens() survives scene switches (e.g. a screen fade). Both are
// updated once per rendered frame with the real frame time, after Scene::update
// and before rendering: first the scene's, then the application's.
#include "core/Types.h"
#include "math/Math.h"
#include <functional>
#include <vector>

namespace sd {

// Easing curves: map t in [0,1] to eased progress, with f(0) = 0 and f(1) = 1.
namespace ease {
using EaseFn = float (*)(float);
float linear(float t);
float inQuad(float t);
float outQuad(float t);
float inOutQuad(float t);
float inCubic(float t);
float outCubic(float t);
float inOutCubic(float t);
float inSine(float t);
float outSine(float t);
float inOutSine(float t);
float outBack(float t); // overshoots past 1 before settling
} // namespace ease

using EaseFn = ease::EaseFn;

// Identifies a tween or timer. 0 is never a valid id. Ids are never reused, so
// cancel() / active() are safe to call on finished ones.
using TweenId = u64;
inline constexpr TweenId kNullTween = 0;

class Tweens;

// Returned by Tweens::to / custom / after / every to set options right away:
//   TweenId id = tweens.to(x, 1.0f, 2.0f).delay(0.5f).loops(-1).yoyo(true);
// Don't keep it around; keep the TweenId instead.
class TweenHandle {
public:
    TweenHandle(Tweens& owner, TweenId id) : m_owner(&owner), m_id(id) {}

    // Wait this long before starting (to() captures its start value after the delay).
    TweenHandle& delay(float seconds);
    // Called once when the tween finishes (never for loops(-1) or when cancelled).
    TweenHandle& onComplete(std::function<void()> fn);
    // Total number of plays: 1 (default) plays once, -1 repeats forever. With yoyo,
    // each leg counts as one play, so loops(2).yoyo(true) goes there and back.
    TweenHandle& loops(int count);
    // Alternate direction on every play instead of restarting from the start.
    TweenHandle& yoyo(bool on = true);

    TweenId id() const { return m_id; }
    operator TweenId() const { return m_id; }

private:
    Tweens* m_owner;
    TweenId m_id;
};

class Tweens {
public:
    Tweens() = default;
    ~Tweens() = default; // pending tweens are dropped without calling anything
    Tweens(const Tweens&) = delete;
    Tweens& operator=(const Tweens&) = delete;

    // Animate `target` from its value when the tween starts to `end`. See the
    // lifetime note at the top: `target` is held by reference.
    TweenHandle to(float& target, float end, float duration, EaseFn easing = ease::inOutQuad);
    TweenHandle to(vec2& target, const vec2& end, float duration, EaseFn easing = ease::inOutQuad);
    TweenHandle to(vec3& target, const vec3& end, float duration, EaseFn easing = ease::inOutQuad);
    TweenHandle to(vec4& target, const vec4& end, float duration, EaseFn easing = ease::inOutQuad); // colours
    TweenHandle to(quat& target, const quat& end, float duration, EaseFn easing = ease::inOutQuad); // slerp

    // Calls apply(t) every update with eased t (0..1; outBack goes past 1).
    TweenHandle custom(float duration, std::function<void(float t)> apply, EaseFn easing = ease::inOutQuad);

    // Timers. after() calls fn once; every() calls fn each period, `count` times
    // (-1 forever). Options such as delay() work on them too.
    TweenHandle after(float seconds, std::function<void()> fn);
    TweenHandle every(float seconds, std::function<void()> fn, int count = -1);

    // Stops without calling onComplete. Unknown or finished ids are ignored.
    void cancel(TweenId id);
    void cancelAll();
    bool active(TweenId id) const;
    // Number of running tweens and timers (including ones waiting on a delay).
    size_t size() const;

    // Advance everything by dt seconds. Callbacks may start or cancel tweens;
    // tweens started during update begin advancing on the next update.
    void update(float dt);

    // Pause or slow down every tween and timer in this set (e.g. a pause menu or
    // slow motion). paused freezes time; timeScale multiplies dt (1 = normal).
    bool paused = false;
    float timeScale = 1.0f;

    // to() replaces any tween already running on the same target variable, so
    // two tweens never fight over one value. cancelTarget does that by hand.
    void cancelTarget(const void* target);

private:
    friend class TweenHandle;
    struct Entry {
        TweenId id = kNullTween;
        float duration = 0.0f;
        float elapsed = 0.0f;
        float delay = 0.0f;
        int loops = 1;       // plays left; -1 = forever
        bool yoyo = false;
        bool forward = true;
        bool started = false;
        bool dead = false;
        EaseFn easing = ease::linear;
        const void* target = nullptr;       // set by to(); used to replace older tweens
        std::function<void()> begin;        // captures start values (optional)
        std::function<void(float)> apply;   // eased progress (optional)
        std::function<void()> onCycle;      // end of every play (timers)
        std::function<void()> onComplete;
    };

    TweenHandle add(Entry entry);
    Entry* find(TweenId id);
    const Entry* find(TweenId id) const;
    template <typename T, typename Mix> TweenHandle addValue(T& target, const T& end, float duration, EaseFn easing, Mix mix);

    std::vector<Entry> m_active;
    std::vector<Entry> m_pending; // added since the last update
    TweenId m_nextId = 1;
    bool m_updating = false;
};

} // namespace sd
