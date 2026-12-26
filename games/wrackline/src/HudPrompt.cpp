#include "HudPrompt.h"
#include "HudHint.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace wl {

namespace {

using namespace hud;

constexpr float kHigh = 62.0f, kNeed = 28.0f, kCap = 34.0f, kPicture = 50.0f, kInside = 13.0f;

// A line that runs round a box with cut corners, from the middle of its upper edge, as far as `share`.
void rim(HudInk& ink, vec2 at, vec2 extent, float cut, float share, vec4 colour, float thick) {
    const vec2 a = at, b = at + extent;
    const vec2 way[] = {{0.5f * (a.x + b.x), a.y}, {b.x - cut, a.y}, {b.x, a.y + cut}, {b.x, b.y - cut}, {b.x - cut, b.y}, {a.x + cut, b.y}, {a.x, b.y - cut}, {a.x, a.y + cut}, {a.x + cut, a.y}, {0.5f * (a.x + b.x), a.y}};
    float all = 0.0f;
    for (size_t i = 1; i < std::size(way); ++i) all += glm::length(way[i] - way[i - 1]);
    float left = share * all;
    for (size_t i = 1; i < std::size(way) && left > 0.05f; ++i) {
        const vec2 d = way[i] - way[i - 1];
        const float whole = glm::length(d), part = std::min(left, whole);
        ink.stroke(way[i - 1], way[i - 1] + d * (part / whole), colour, thick);
        left -= whole;
    }
}

} // namespace

void HudPromptCard::update(const HudPrompt& p, float dt) {
    m_done += dt, m_fresh += dt, m_sided += dt;
    if (p.empty()) {
        m_shown = std::max(m_shown - dt / 0.12f, 0.0f);
        if (m_shown <= 0.0f) m = {}, m_held = 0.0f, m_placed = false;
        return;
    }
    const bool other = p.thing != m.thing || p.verb != m.verb || p.item != m.item, moved = p.at.has_value() != m.at.has_value();
    if (other || moved || m_shown <= 0.0f) {
        if (p.at && (!m.at || m_shown <= 0.0f || glm::length(*p.at - m_at) > 140.0f)) m_at = *p.at, m_placed = false;
        m_fresh = 0.0f, m_held = 0.0f;
    }
    if (p.at) { // it breathes with the camera; the card doesn't
        const vec2 d = *p.at - m_at;
        const float far = glm::length(d), slack = 1.5f;
        if (far > slack) m_at += d * ((far - slack) / far) * (1.0f - std::exp(-(18.0f + 0.4f * far) * dt));
    }
    if (m_held > 0.93f && p.held < 0.5f) m_done = 0.0f;
    m_held = p.held > m_held ? math::damp(m_held, p.held, 40.0f, dt) : math::damp(m_held, p.held, 14.0f, dt);
    m = p;
    m_shown = std::min(m_shown + dt / 0.14f, 1.0f);
}

void HudPromptCard::draw(HudInk& ink, bool tapReload) const {
    if (m_shown <= 0.0f || m.empty()) return;
    const bool can = !m.key.empty();
    const bool hold = m.key.rfind("Hold ", 0) == 0;
    const std::string cap = hold ? m.key.substr(5) : m.key;
    std::string action = m.verb;
    if (hold && !action.empty()) {
        action.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(action.front())));
        action = "Hold to " + action;
    }
    const std::string tap = tapReload ? "   /   Tap to reload" : "";
    const float in = ease(m_shown), before = std::exchange(ink.alpha, ink.alpha * in);

    if (m.sign == "machine") {
        // Keep the body visible, including when two wrecks lie together.
        const std::string label = action + " " + m.thing + tap;
        const float high = ink.sized(kSmall) + 13.0f;
        const float key = can ? std::max(high - 8.0f, ink.measure(cap, kSmall, HudInk::Bold).x + 12.0f) : 0.0f;
        const float extra = m.more.empty() ? 0.0f : ink.measure(m.more, kSmall).x + 12.0f;
        const vec2 extent(key + ink.measure(label, kSmall).x + extra + 22.0f, high);
        const vec2 middle = ink.size * 0.5f;
        vec2 at(middle.x - 0.5f * extent.x, 0.735f * ink.size.y);
        if (m.at) {
            const vec2 anchor = m_at / ink.k, edge(kSideMargin, kTopMargin + 60.0f);
            const float gap = 20.0f, clear = 64.0f, slack = m_placed ? 24.0f : 0.0f;
            const bool nearAim = std::abs(anchor.y - middle.y) < clear + 0.5f * high;
            m_left = anchor.x + gap + extent.x > ink.size.x - edge.x + (m_left ? -slack : slack)
                     || (nearAim && anchor.x < middle.x + (m_left ? slack : -slack));
            m_placed = true;
            at = anchor + vec2(m_left ? -gap - extent.x : gap, -0.5f * high);
            if (nearAim) at.x = m_left ? std::min(at.x, middle.x - clear - extent.x) : std::max(at.x, middle.x + clear);
            at = glm::clamp(at, edge, glm::max(ink.size - edge - extent, edge));
            const vec2 to = glm::clamp(anchor, at, at + extent);
            ink.stroke(anchor, to, fade(kGraphite, 0.58f), 2.5f);
            ink.stroke(anchor, to, fade(kWhite, 0.72f), 1.0f);
            ink.box(anchor - vec2(4.0f), vec2(8.0f), fade(kGraphite, 0.76f), 4.0f);
            ink.box(anchor - vec2(2.4f), vec2(4.8f), kWhite, 2.4f);
        }
        ink.box(at, extent, fade(kGraphite, 0.70f), 4.0f);
        const float mid = at.y + 0.5f * high;
        if (can) {
            ink.box(at + vec2(4.0f), {key, high - 8.0f}, fade(kWhite, 0.12f), 3.0f, 1.0f, fade(kWhite, 0.48f));
            ink.line(cap, {at.x + 4.0f + 0.5f * key, mid}, kSmall, kWhite, HudInk::Middle, HudInk::Bold);
        }
        ink.line(label, {at.x + key + 12.0f, mid}, kSmall, kWhite);
        if (!m.more.empty()) ink.line(m.more, {at.x + extent.x - 10.0f, mid}, kSmall, kSoft, HudInk::Right);
        if (m_held > 0.004f) ink.crisp(at + vec2(4.0f, high - 2.0f), {(extent.x - 8.0f) * math::saturate(m_held), 2.0f}, kWhite);
        ink.alpha = before;
        return;
    }

    // How wide it is.
    const TextureRef image = !m.item.empty() ? pictureOf(m.item) : !m.sign.empty() ? sign(m.sign) : nullptr;
    const bool pictured = image != nullptr;
    const std::string head = m.thing.empty() ? action + tap : m.thing;
    const std::string over = m.thing.empty() ? std::string() : action + tap;
    const std::string many = m.count > 1 ? "x" + std::to_string(m.count) : "";
    constexpr float kHead = 24.0f, kOver = 19.0f;
    const float room = std::max(0.30f * ink.size.x, 320.0f);
    const float headWide = std::min(ink.measure(head, kHead, HudInk::Bold).x, room), manyWide = many.empty() ? 0.0f : ink.measure(many, 22.0f, HudInk::Bold).x + 9.0f, rareWide = m.rare > 0 ? 31.0f : 0.0f;
    const float overWide = over.empty() ? 0.0f : ink.measure(over, kOver).x, moreWide = m.more.empty() ? 0.0f : ink.measure(m.more, kOver).x;
    const float needWide = m.need.empty() ? 0.0f : ink.measure("Needed: " + m.need, kOver).x;
    const float words = std::max({headWide + manyWide + rareWide, needWide, overWide + (moreWide > 0.0f && overWide > 0.0f ? 16.0f : 0.0f) + moreWide});
    const float capWide = can ? keyCapWide(ink, cap, kCap) + 14.0f : 0.0f;
    const vec2 extent(kInside + capWide + (pictured ? kPicture + 11.0f : 0.0f) + words + kInside + 5.0f, kHigh + (needWide > 0.0f ? kNeed : 0.0f));

    // Where it is: beside the thing, clear of the aim and inside the picture; or low in the middle.
    vec2 at(0.5f * (ink.size.x - extent.x), 0.735f * ink.size.y);
    if (m.at) {
        const vec2 thing = m_at / ink.k, middle = 0.5f * ink.size, edge(kSideMargin, kTopMargin + 60.0f);
        constexpr float kAway = 46.0f, kClear = 96.0f; // from the thing; from the aim
        // To its right, unless the picture ends there or the card would lie over the aim. It doesn't change sides for a little.
        const float over = thing.x + kAway + extent.x - (ink.size.x - edge.x), slack = m_placed ? 50.0f : 0.0f;
        const bool level = std::abs(thing.y - 26.0f - middle.y) < kClear + 0.5f * extent.y, across = level && thing.x < middle.x - 30.0f + (m_left ? slack : -slack) && thing.x + kAway + extent.x > middle.x - kClear;
        const bool was = m_placed;
        m_left = over > (m_left ? -slack : slack) || across, m_placed = true;
        at = glm::clamp(thing + vec2(m_left ? -kAway - extent.x : kAway, -0.5f * extent.y - 26.0f), edge, glm::max(ink.size - edge - extent, edge));
        const vec2 d0 = glm::clamp(middle, at, at + extent) - middle;
        if (std::abs(d0.x) < kClear && std::abs(d0.y) < kClear) at.x = m_left ? middle.x - kClear - extent.x : middle.x + kClear;
        if (was && std::abs(at.x - m_x) > 70.0f) m_sided = 0.0f; // it has to stand somewhere else: it comes in anew there
        m_x = at.x;
        // The dot on the thing and the line to the card.
        const float here = ease(m_sided / 0.14f);
        const vec2 to(std::clamp(thing.x, at.x, at.x + extent.x), std::clamp(thing.y, at.y + 14.0f, at.y + extent.y - 14.0f)), d = to - thing;
        const float far = glm::length(d), ring = 7.0f + 5.0f * (1.0f - in);
        ink.box(thing - vec2(ring + 2.0f), vec2(2.0f * ring + 4.0f), vec4(0.0f, 0.0f, 0.0f, 0.55f), ring + 2.0f);
        ink.arc(thing, ring, 0.0f, kTurn, kWhite, 1.8f);
        ink.box(thing - vec2(2.4f), vec2(4.8f), kWhite, 2.4f);
        if (far > ring + 6.0f) {
            const vec2 e = d / far, a = thing + e * (ring + 1.5f), b = thing + e * (ring + 1.5f + (far - ring - 1.5f) * std::min(ease(m_shown * 1.3f), here));
            ink.stroke(a, b, vec4(0.0f, 0.0f, 0.0f, 0.60f), 4.4f);
            ink.stroke(a, b, fade(kWhite, 0.85f), 1.6f);
        }
        at.x += (m_left ? 8.0f : -8.0f) * (1.0f - in * here);
        ink.alpha *= here;
    } else at.y += 8.0f * (1.0f - in);

    // The card.
    ink.plate(at, extent);
    float x = at.x + kInside;
    const float mid = at.y + 0.5f * kHigh; // of its two upper lines
    if (can) {
        const vec2 k(x, mid - 0.5f * kCap), e(capWide - 14.0f, kCap);
        const bool busy = m_held > 0.004f;
        keyCap(ink, cap, k + vec2(0.0f, busy ? 1.0f : 0.0f), kCap);
        if (busy || hold) {
            rim(ink, k - vec2(4.5f), e + vec2(9.0f), 8.0f, 1.0f, fade(kWhite, 0.22f), 3.0f);
            if (busy) rim(ink, k - vec2(4.5f), e + vec2(9.0f), 8.0f, math::saturate(m_held), kWhite, 3.0f);
        }
        if (m_done < 0.25f) rim(ink, k - vec2(4.5f + 24.0f * m_done), e + vec2(9.0f + 48.0f * m_done), 8.0f + 14.0f * m_done, 1.0f, fade(kWhite, 1.0f - m_done / 0.25f), 2.0f);
        x += capWide;
    }
    ink.alpha *= 0.3f + 0.7f * ease(m_fresh / 0.12f); // another thing: its name comes in
    if (pictured) {
        const vec2 p(x, mid - 0.5f * kPicture);
        ink.box(p, vec2(kPicture), vec4(1.0f, 1.0f, 1.0f, 0.07f), 1.5f, 1.0f, vec4(1.0f, 1.0f, 1.0f, 0.10f));
        const vec2 in2(m.item.empty() ? 11.0f : 2.0f);
        ink.picture(image, p + in2, vec2(kPicture) - 2.0f * in2, can ? vec4(1.0f) : vec4(0.75f, 0.75f, 0.75f, 0.8f));
        x += kPicture + 11.0f;
    }
    const vec4 strong = can ? kWhite : kSoft;
    const bool two = overWide > 0.0f || moreWide > 0.0f;
    const float low = two ? mid + 11.5f : mid, high = mid - 14.0f;
    if (overWide > 0.0f) ink.line(over, {x, high}, kOver, kSoft);
    if (moreWide > 0.0f) ink.line(m.more, {overWide > 0.0f ? x + words : x, high}, kOver, can ? kSoft : kWhite, overWide > 0.0f ? HudInk::Right : HudInk::Left);
    ink.line(head, {x, low}, kHead, strong, HudInk::Left, HudInk::Bold);
    if (!many.empty()) ink.line(many, {x + headWide + 9.0f, low}, 22.0f, kSoft, HudInk::Left, HudInk::Bold);
    for (int i = 0; i < 3 && m.rare > 0; ++i) { // how rare, of three, as in the list of what you took
        const vec2 q(x + headWide + manyWide + 11.0f + 7.5f * static_cast<float>(i), low);
        ink.stroke(q + vec2(0.0f, 6.0f), q + vec2(5.0f, -6.0f), i < m.rare ? kCeramic : fade(kSoft, 0.25f), 3.0f);
    }
    if (needWide > 0.0f) { // what you still want it for
        const float y = at.y + kHigh + 0.5f * 25.0f - 6.0f;
        ink.crisp({x, at.y + kHigh - 6.0f}, {words, 1.0f}, fade(kSoft, 0.22f));
        ink.line("Needed: " + m.need, {x, y + 1.0f}, kOver, kWhite);
    }
    ink.alpha = before;
}

} // namespace wl
