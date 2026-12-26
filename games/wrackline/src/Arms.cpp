#include "Arms.h"
#include "Tuning.h"
#include <algorithm>

namespace wl {

namespace {

constexpr float kBend = 0.87f, kAside = 0.48f, kRoll = 1.40f; // how far a wrist goes: 50, 27 and 80 degrees

vec3 normal(const vec3& v, const vec3& otherwise) {
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : otherwise;
}
vec3 beside(const vec3& v, const vec3& axis) { return v - axis * glm::dot(v, axis); }

// -Y along `down`, -Z as close to `front` as it gets.
quat along(const vec3& down, const vec3& front) {
    const vec3 y = -down, z = normal(-beside(front, y), normal(glm::cross(vec3(1, 0, 0), y), vec3(0, 0, 1)));
    return glm::normalize(glm::quat_cast(mat3(glm::cross(y, z), y, z)));
}
quat handTurn(const vec3& fingers, const vec3& palm, float out) {
    const vec3 x = normal(-palm * out, vec3(1, 0, 0)), y = normal(-beside(fingers, x), vec3(0, 1, 0));
    return glm::normalize(glm::quat_cast(mat3(x, y, glm::cross(x, y))));
}
// Free up to most of `most`, then ever harder, never further.
float upTo(float v, float most) {
    const float a = std::abs(v), soft = 0.7f * most;
    if (a <= soft) return v;
    const float r = most - soft;
    return std::copysign(most - r * std::exp(-(a - soft) / r), v);
}

struct Wrist {
    float roll = 0.0f, aside = 0.0f, bend = 0.0f;
};
Wrist wristOf(quat q) {
    if (q.w < 0.0f) q = -q;
    const quat t = twistAbout(q, vec3(0, 1, 0));
    Wrist w;
    w.roll = 2.0f * std::atan2(t.y, t.w);
    if (w.roll > math::kPi) w.roll -= math::kTau;
    if (w.roll < -math::kPi) w.roll += math::kTau;
    quat s = q * glm::inverse(t);
    if (s.w < 0.0f) s = -s;
    const vec3 v(s.x, s.y, s.z);
    const float l = glm::length(v), angle = 2.0f * std::atan2(l, s.w);
    if (l > 1e-6f) w.aside = v.x / l * angle, w.bend = v.z / l * angle;
    return w;
}
quat turnOf(const Wrist& w) {
    const vec3 v(w.aside, 0.0f, w.bend);
    const float a = glm::length(v);
    return (a > 1e-6f ? glm::angleAxis(a, v / a) : quat(1, 0, 0, 0)) * glm::angleAxis(w.roll, vec3(0, 1, 0));
}
Wrist held(Wrist w) {
    const float r = std::sqrt(w.aside * w.aside / (kAside * kAside) + w.bend * w.bend / (kBend * kBend));
    if (r > 1e-5f) w.aside *= upTo(r, 1.0f) / r, w.bend *= upTo(r, 1.0f) / r;
    w.roll = upTo(w.roll, kRoll);
    return w;
}

struct Bones {
    vec3 elbow, wrist;
    quat upper, fore;
};
// `pole` across the line from the shoulder to the wrist. The elbow is a hinge: both bones turn their
// inner side away from where it points.
Bones bones(const ArmAsk& a, const vec3& wrist, const vec3& pole) {
    const vec3 d = wrist - a.shoulder, to = normal(d, vec3(0, -1, 0));
    const float length = math::clamp(glm::length(d), std::abs(a.upper - a.lower) + 0.02f, (a.upper + a.lower) * 0.995f);
    const float x = (length * length + a.upper * a.upper - a.lower * a.lower) / (2.0f * length);
    const float h = std::sqrt(std::max(a.upper * a.upper - x * x, 0.0f));
    const vec3 side = normal(beside(pole, to), normal(beside(vec3(0, 0, 1), to), vec3(1, 0, 0)));
    Bones b;
    b.elbow = a.shoulder + to * x + side * h, b.wrist = a.shoulder + to * length;
    b.upper = along(normal(b.elbow - a.shoulder, to), -side), b.fore = along(normal(b.wrist - b.elbow, to), -side);
    return b;
}
quat wanted(const ArmAsk& a, const Bones& b) {
    const vec3 line = normal(b.wrist - b.elbow, vec3(0, -1, 0));
    return handTurn(math::lerp(a.hand.fingers, line, a.hand.free), a.hand.palm, a.out);
}
// How far two stretches come together.
float apart(const vec3& a, const vec3& b, const vec3& c, const vec3& d) {
    float least = 1e9f;
    for (int i = 0; i <= 6; ++i) {
        const vec3 p = math::lerp(a, b, static_cast<float>(i) / 6.0f), l = d - c;
        const float t = math::saturate(glm::dot(p - c, l) / std::max(glm::dot(l, l), 1e-6f));
        least = std::min(least, glm::length(p - c - l * t));
    }
    return least;
}

// Where along the upper arm and the forearm it is felt whether something is in the way.
constexpr std::array<float, 3> kUpper{0.45f, 0.70f, 0.95f};
constexpr std::array<float, 4> kFore{0.15f, 0.40f, 0.65f, 0.88f};

vec3 wristFor(const ArmAsk& a) {
    const vec3 wrist = a.hand.at - normal(a.hand.at - a.shoulder, vec3(0, -1, 0)) * 0.07f;
    return a.hand.free < 1.0f ? math::lerp(a.hand.at - handTurn(a.hand.fingers, a.hand.palm, a.out) * palmOf(a.out), wrist, a.hand.free) : wrist;
}

// Of what is solid, only what this arm can come to.
struct Around {
    std::vector<std::pair<const Obstacle*, Solid::Bones>> about;
    Around(const ArmAsk& a, const vec3& wrist) {
        if (!a.solid) return;
        for (const Obstacle& o : *a.solid) {
            if (!o.solid || !o.solid->shape()) continue;
            Solid::Bones near;
            o.solid->among((a.shoulder + wrist) * 0.5f, 0.36f, o.counts, near);
            if (!near.empty()) about.push_back({&o, std::move(near)});
        }
    }
    float deep(const vec3& at, float thick) const { // metres
        float most = 0.0f;
        for (const auto& [o, near] : about) {
            const float within = thick + o->room + 0.006f;
            most = std::max(most, within - o->solid->distance(at, within, near));
        }
        return most;
    }
};

Grasp rightHand(const vec3& centre, float thick, float yaw, float rake) {
    const quat t = glm::angleAxis(-rake, vec3(1, 0, 0)) * glm::angleAxis(yaw, vec3(0, 1, 0));
    const vec3 palm = t * vec3(-1, 0, 0);
    return {centre - palm * thick, t * vec3(0, 0, -1), palm, 0.0f};
}

} // namespace

Grasp Grasp::mix(const Grasp& a, const Grasp& b, float t) {
    return {math::lerp(a.at, b.at, t), normal(math::lerp(a.fingers, b.fingers, t), b.fingers), normal(math::lerp(a.palm, b.palm, t), b.palm), math::lerp(a.free, b.free, t)};
}

const GunGrasps& gunGrasps(int weapon) {
    // The magazine of the Halyard stands right behind its grip, and so does the Keelson's: the wrist passes beside it.
    const Grasp beside = rightHand({0.0f, -0.100f, 0.146f}, 0.030f, 0.38f, 0.02f), clear = rightHand({0.0f, -0.100f, 0.146f}, 0.030f, 0.30f, 0.02f);
    const Grasp pistol = rightHand({0.0f, -0.066f, 0.022f}, 0.027f, 0.12f, 0.05f);
    // Under the fore end, the barrel in the open hand; round something that stands down from the gun; over the other hand's fingers.
    const auto under = [](const vec3& at) { return Grasp{at, glm::normalize(vec3(0.62f, -0.36f, -0.70f)), glm::normalize(vec3(0.50f, 0.86f, 0.0f)), 0.35f}; };
    const auto round = [](const vec3& at, float thick) { return mirrored(rightHand(at, thick, 0.45f, -0.10f), -1.0f); };
    const auto over = [](float thick) { return mirrored(rightHand({0.0f, -0.074f, 0.004f}, thick, 0.50f, 0.42f), -1.0f); };
    static const std::array<GunGrasps, kWeaponCount> grasps{{
        {beside, under({-0.024f, -0.033f, -0.172f})},
        {clear, under({-0.026f, -0.052f, -0.262f})},           // Scupper: the plate ahead of its drum
        {pistol, over(0.050f), true},
        {clear, under({-0.024f, -0.030f, -0.165f})},           // Gaff: in front of the magazine
        {pistol, round({0.0f, -0.030f, -0.178f}, 0.018f), true}, // Sprat: the short stop under its front
        {rightHand({0.0f, -0.066f, 0.022f}, 0.031f, 0.12f, 0.05f), over(0.054f), true}, // Fid
        {clear, under({-0.028f, -0.036f, -0.185f})},           // Longshore
        {clear, round({0.0f, -0.082f, -0.290f}, 0.022f), true}, // Windlass: the stop ahead of its drum
        {clear, {{-0.060f, -0.189f, -0.095f}, glm::normalize(vec3(0.45f, 0.0f, -0.89f)), vec3(0.0f, 1.0f, 0.0f), 0.45f}}, // Donkey: under its drum, which hangs where an arm would go to the front grip
        {beside, under({-0.036f, -0.046f, -0.165f})},          // Keelson
        {clear, under({-0.026f, -0.060f, -0.270f})},           // Bollard: the bar ahead of the drum
        {pistol, over(0.050f), true},
    }};
    return grasps[static_cast<size_t>(weapon)];
}

Grasp lineGunFront() { return mirrored(rightHand({0.0f, -0.052f, -0.207f}, 0.020f, 0.45f, -0.10f), -1.0f); }

float longReach(int weapon) {
    const GunGrasps& g = gunGrasps(weapon);
    return std::max(g.grip.at.z - g.front.at.z - (g.grip.at.z > 0.1f ? 0.245f : 0.09f), 0.0f); // the second: held out like a pistol
}

Grasp mirrored(const Grasp& g, float side) {
    const vec3 m(side, 1.0f, 1.0f);
    return {g.at * m, g.fingers * m, g.palm * m, g.free};
}
Grasp placed(const Grasp& g, const vec3& at, const quat& turn) { return {at + turn * g.at, turn * g.fingers, turn * g.palm, g.free}; }

ArmPose solveArm(const ArmAsk& a, ArmKept& kept, float dt) {
    const vec3 palm = palmOf(a.out);
    const quat toChest = glm::inverse(a.chest);
    vec3 wrist = wristFor(a);

    // Where the elbow is best: every way it could point, weighed by how easy it is on the wrist and how
    // close to where an elbow hangs by itself. A mean of all, so that it never jumps from one to another.
    const vec3 to = normal(wrist - a.shoulder, vec3(0, -1, 0));
    const vec3 hang = normal(beside(a.chest * a.elbow, to), normal(beside(a.chest * vec3(a.out, 0, 0), to), vec3(0, 0, 1)));
    const vec3 across = glm::cross(to, hang);
    vec3 sum(0.0f);
    constexpr int kWays = 20;
    constexpr float kMostTurn = 16.0f; // radians a second
    std::array<vec3, kWays> poles;
    std::array<float, kWays> costs;
    float least = 1e9f;
    const Around around(a, wrist);
    for (int i = 0; i < kWays; ++i) {
        const float angle = math::kTau * static_cast<float>(i) / static_cast<float>(kWays);
        const vec3 pole = hang * std::cos(angle) + across * std::sin(angle);
        const Bones b = bones(a, wrist, pole);
        const Wrist w = wristOf(glm::inverse(b.fore) * wanted(a, b));
        float cost = a.hang * (1.0f - std::cos(angle));
        cost += 0.55f * (w.aside * w.aside / (kAside * kAside) + w.bend * w.bend / (kBend * kBend)) + 0.30f * w.roll * w.roll / (kRoll * kRoll);
        if (a.solid) { // an elbow over the shoulder is hard work
            const float high = std::max(glm::dot(b.elbow - a.shoulder, a.chest * vec3(0, 1, 0)) + 0.05f, 0.0f);
            cost += 3000.0f * high * high;
        }
        // Not into the trunk.
        if (a.solid) {
            constexpr std::array<float, 4> kMatters{1.0f, 1.0f, 0.8f, 0.5f};
            float in = 0.0f;
            for (size_t k = 0; k < kUpper.size(); ++k) { const float d = around.deep(math::lerp(a.shoulder, b.elbow, kUpper[k]), a.upperThick[k]); in += d * d; }
            for (size_t k = 0; k < kFore.size(); ++k) { const float d = around.deep(math::lerp(b.elbow, b.wrist, kFore[k]), a.foreThick[k]); in += kMatters[k] * d * d; }
            cost += in * 16000.0f; // 2 cm: 6
            if (!kept.fresh) cost += 0.5f * (1.0f - glm::dot(pole, a.chest * kept.elbowTo)); // round one side of it, not half each
        } else {
            const vec3 e = toChest * (b.elbow - a.middle);
            cost += 5.0f * math::saturate(1.0f - std::sqrt(e.x * e.x / (0.27f * 0.27f) + e.z * e.z / (0.20f * 0.20f)));
        }
        if (a.room > 0.0f && !a.solid) cost += 4.0f * math::saturate(1.0f - apart(b.elbow, b.wrist, a.clear[0], a.clear[1]) / a.room);
        poles[static_cast<size_t>(i)] = pole, costs[static_cast<size_t>(i)] = cost, least = std::min(least, cost);
    }
    for (size_t i = 0; i < poles.size(); ++i) sum += poles[i] * std::exp(-3.5f * (costs[i] - least));
    const vec3 best = toChest * normal(sum, hang);
    if (kept.fresh) kept.elbow = kept.elbowTo = best;
    kept.elbowTo = normal(math::damp(kept.elbowTo, best, 30.0f, dt), best);
    kept.elbow = normal(math::damp(kept.elbow, kept.elbowTo, 30.0f, dt), best);
    vec3 pole = normal(beside(a.chest * kept.elbow, to), hang);
    // It swings round the line from the shoulder to the hand no quicker than an elbow does, also where that line comes
    // close to the way it points.
    if (a.solid && !kept.fresh) {
        const vec3 before = normal(beside(a.chest * kept.side, to), pole);
        const float turns = std::acos(math::clamp(glm::dot(before, pole), -1.0f, 1.0f)), most = kMostTurn * dt;
        if (turns > most) {
            const vec3 round = normal(glm::cross(before, pole), to);
            pole = normal(before * std::cos(most) + glm::cross(round, before) * std::sin(most), pole);
        }
    }
    kept.side = toChest * pole;

    // The wrist, as far as it goes; what it lacks, the hand turns on what it holds. The palm stays there.
    Bones b = bones(a, wrist, pole);
    quat q(1, 0, 0, 0), way = kept.wristTo;
    const float quick = kept.fresh ? 1.0f : 1.0f - std::exp(-42.0f * dt);
    const auto towards = [&](const quat& from, const quat& to) { return glm::normalize(glm::slerp(from, glm::dot(from, to) < 0.0f ? -to : to, quick)); };
    for (int i = 0; i < 5; ++i) {
        way = towards(kept.wristTo, turnOf(held(wristOf(glm::inverse(b.fore) * wanted(a, b)))));
        q = towards(kept.wrist, way);
        wrist = math::lerp(wrist, a.hand.at - b.fore * q * palm, 0.8f);
        b = bones(a, wrist, pole);
    }
    kept.wrist = q, kept.wristTo = way, kept.fresh = false;
    return {b.elbow, b.wrist, b.upper, b.fore, glm::normalize(b.fore * q)};
}

float armIsIn(const ArmAsk& a) {
    const vec3 wrist = wristFor(a), to = normal(wrist - a.shoulder, vec3(0, -1, 0));
    const vec3 hang = normal(beside(a.chest * a.elbow, to), normal(beside(a.chest * vec3(a.out, 0, 0), to), vec3(0, 0, 1))), across = glm::cross(to, hang);
    const Around around(a, wrist);
    float least = 1e9f;
    for (int i = 0; i < 12; ++i) {
        const float angle = math::kTau * static_cast<float>(i) / 12.0f;
        const Bones b = bones(a, wrist, hang * std::cos(angle) + across * std::sin(angle));
        float in = 0.5f * std::max(glm::dot(b.elbow - a.shoulder, a.chest * vec3(0, 1, 0)) + 0.05f, 0.0f); // up over the shoulder it is no better
        for (size_t k = 0; k < kUpper.size(); ++k) in = std::max(in, around.deep(math::lerp(a.shoulder, b.elbow, kUpper[k]), a.upperThick[k]));
        for (size_t k = 0; k + 1 < kFore.size(); ++k) in = std::max(in, around.deep(math::lerp(b.elbow, b.wrist, kFore[k]), a.foreThick[k])); // at the wrist it always touches
        least = std::min(least, in);
    }
    return least;
}

vec3 shoulderOffset(vec3 previous, vec3 correction, float dt) {
    // The collarbone can swing up and back. A magazine caught under the
    // arm cannot stretch it sideways out of its socket or into the chest.
    constexpr float kTravel = 0.065f, kSide = 0.008f, kSpeed = 0.65f;
    vec3 target = previous + correction;
    target.x = math::clamp(target.x, -kSide, kSide);
    const float reach = glm::length(target);
    if (reach > kTravel) target *= kTravel / reach;
    const float distance = glm::length(target - previous);
    const float step = kSpeed * dt;
    return distance > step ? previous + (target - previous) * (step / distance) : target;
}

vec3 shoulderAt(const vec3& rest, float up, float forward, float out) {
    const vec3 root(0.030f * out, -0.009f, -0.015f); // where the collarbone starts
    const quat turn = glm::angleAxis(out * forward, vec3(0, 1, 0)) * glm::angleAxis(out * up, vec3(0, 0, 1));
    return root + turn * (rest - root);
}

} // namespace wl
