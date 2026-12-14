#include "core/Tween.h"
#include <algorithm>
#include <memory>

namespace sd {

namespace ease {
float linear(float t) { return t; }
float inQuad(float t) { return t * t; }
float outQuad(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }
float inOutQuad(float t) {
    if (t < 0.5f) return 2.0f * t * t;
    float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * 0.5f;
}
float inCubic(float t) { return t * t * t; }
float outCubic(float t) {
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}
float inOutCubic(float t) {
    if (t < 0.5f) return 4.0f * t * t * t;
    float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * u * 0.5f;
}
float inSine(float t) { return 1.0f - std::cos(t * math::kPi * 0.5f); }
float outSine(float t) { return std::sin(t * math::kPi * 0.5f); }
float inOutSine(float t) { return -(std::cos(math::kPi * t) - 1.0f) * 0.5f; }
float outBack(float t) {
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}
} // namespace ease

// --- TweenHandle -------------------------------------------------------------

TweenHandle& TweenHandle::delay(float seconds) {
    if (auto* e = m_owner->find(m_id)) e->delay = std::max(0.0f, seconds);
    return *this;
}

TweenHandle& TweenHandle::onComplete(std::function<void()> fn) {
    if (auto* e = m_owner->find(m_id)) e->onComplete = std::move(fn);
    return *this;
}

TweenHandle& TweenHandle::loops(int count) {
    if (auto* e = m_owner->find(m_id)) e->loops = count < 0 ? -1 : std::max(1, count);
    return *this;
}

TweenHandle& TweenHandle::yoyo(bool on) {
    if (auto* e = m_owner->find(m_id)) e->yoyo = on;
    return *this;
}

// --- Tweens ------------------------------------------------------------------

TweenHandle Tweens::add(Entry entry) {
    entry.id = m_nextId++;
    entry.duration = std::max(0.0f, entry.duration);
    TweenId id = entry.id;
    m_pending.push_back(std::move(entry));
    return TweenHandle(*this, id);
}

Tweens::Entry* Tweens::find(TweenId id) {
    return const_cast<Entry*>(static_cast<const Tweens*>(this)->find(id));
}

const Tweens::Entry* Tweens::find(TweenId id) const {
    if (id == kNullTween) return nullptr;
    for (auto it = m_pending.rbegin(); it != m_pending.rend(); ++it)
        if (it->id == id) return it->dead ? nullptr : &*it;
    for (auto it = m_active.rbegin(); it != m_active.rend(); ++it)
        if (it->id == id) return it->dead ? nullptr : &*it;
    return nullptr;
}

template <typename T, typename Mix>
TweenHandle Tweens::addValue(T& target, const T& end, float duration, EaseFn easing, Mix mix) {
    // begin and apply share the start value captured when the tween starts.
    auto start = std::make_shared<T>(target);
    T* ptr = &target;
    Entry e;
    e.duration = duration;
    e.easing = easing ? easing : ease::linear;
    e.begin = [start, ptr] { *start = *ptr; };
    e.apply = [start, ptr, end, mix](float t) { *ptr = mix(*start, end, t); };
    e.target = ptr;
    cancelTarget(ptr);
    return add(std::move(e));
}

TweenHandle Tweens::to(float& target, float end, float duration, EaseFn easing) {
    return addValue(target, end, duration, easing, [](float a, float b, float t) { return a + (b - a) * t; });
}

TweenHandle Tweens::to(vec2& target, const vec2& end, float duration, EaseFn easing) {
    return addValue(target, end, duration, easing, [](const vec2& a, const vec2& b, float t) { return a + (b - a) * t; });
}

TweenHandle Tweens::to(vec3& target, const vec3& end, float duration, EaseFn easing) {
    return addValue(target, end, duration, easing, [](const vec3& a, const vec3& b, float t) { return a + (b - a) * t; });
}

TweenHandle Tweens::to(vec4& target, const vec4& end, float duration, EaseFn easing) {
    return addValue(target, end, duration, easing, [](const vec4& a, const vec4& b, float t) { return a + (b - a) * t; });
}

TweenHandle Tweens::to(quat& target, const quat& end, float duration, EaseFn easing) {
    return addValue(target, end, duration, easing, [](const quat& a, const quat& b, float t) { return glm::slerp(a, b, t); });
}

TweenHandle Tweens::custom(float duration, std::function<void(float t)> apply, EaseFn easing) {
    Entry e;
    e.duration = duration;
    e.easing = easing ? easing : ease::linear;
    e.apply = std::move(apply);
    return add(std::move(e));
}

TweenHandle Tweens::after(float seconds, std::function<void()> fn) {
    Entry e;
    e.duration = seconds;
    e.onCycle = std::move(fn);
    return add(std::move(e));
}

TweenHandle Tweens::every(float seconds, std::function<void()> fn, int count) {
    Entry e;
    e.duration = seconds;
    e.onCycle = std::move(fn);
    e.loops = count < 0 ? -1 : std::max(1, count);
    return add(std::move(e));
}

void Tweens::cancel(TweenId id) {
    if (Entry* e = find(id)) e->dead = true;
}

void Tweens::cancelAll() {
    if (m_updating) {
        for (Entry& e : m_active) e.dead = true;
        for (Entry& e : m_pending) e.dead = true;
    } else {
        m_active.clear();
        m_pending.clear();
    }
}

bool Tweens::active(TweenId id) const { return find(id) != nullptr; }

size_t Tweens::size() const {
    auto alive = [](const Entry& e) { return !e.dead; };
    return static_cast<size_t>(std::count_if(m_active.begin(), m_active.end(), alive) +
                               std::count_if(m_pending.begin(), m_pending.end(), alive));
}

void Tweens::cancelTarget(const void* target) {
    if (!target) return;
    for (Entry& e : m_active)
        if (e.target == target) e.dead = true;
    for (Entry& e : m_pending)
        if (e.target == target) e.dead = true;
}

void Tweens::update(float dt) {
    if (m_updating || paused) return; // no re-entrant updates from callbacks
    dt = std::max(0.0f, dt * timeScale);

    // Tweens added since the last update join now. While iterating, additions go to
    // m_pending and removals only set `dead`, so m_active never changes underneath us.
    for (Entry& e : m_pending) m_active.push_back(std::move(e));
    m_pending.clear();

    m_updating = true;
    for (size_t i = 0; i < m_active.size(); ++i) {
        Entry& e = m_active[i];
        if (e.dead) continue;

        float time = dt;
        if (!e.started) {
            if (e.delay > time) {
                e.delay -= time;
                continue;
            }
            time -= e.delay;
            e.delay = 0.0f;
            e.started = true;
            if (e.begin) e.begin();
            if (e.dead) continue;
        }

        e.elapsed += time;
        while (!e.dead) {
            if (e.elapsed < e.duration) {
                if (e.apply) {
                    float t = e.elapsed / e.duration;
                    e.apply(e.easing(e.forward ? t : 1.0f - t));
                }
                break;
            }
            // One play finished: snap to its end.
            if (e.apply) e.apply(e.forward ? 1.0f : 0.0f);
            if (e.dead) break;
            if (e.onCycle) e.onCycle();
            if (e.dead) break;
            if (e.loops > 0 && --e.loops == 0) {
                e.dead = true;
                if (e.onComplete) e.onComplete();
                break;
            }
            e.elapsed -= e.duration;
            if (e.yoyo) e.forward = !e.forward;
            if (e.duration <= 0.0f) { // zero-length plays: at most one per update
                e.elapsed = 0.0f;
                break;
            }
        }
    }
    m_updating = false;

    m_active.erase(std::remove_if(m_active.begin(), m_active.end(), [](const Entry& e) { return e.dead; }), m_active.end());
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(), [](const Entry& e) { return e.dead; }), m_pending.end());
}

} // namespace sd
