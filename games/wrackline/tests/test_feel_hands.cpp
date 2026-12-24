// The head beside the sight, the arms of a run, and the hands on a ledge, as they are drawn.
#include "Touching.h"
using namespace wl;

namespace {
const float kEastward = -0.5f * math::kPi;

// Where the head is, seen from the chest, picture by picture.
std::vector<vec3> headSeen(Touching& f, int gun, float seconds, const std::function<void(float)>& play) {
    std::vector<vec3> at;
    f.run({-50, 0, 8}, kEastward, 60.0f, seconds, [&](float t) {
        if (t < 0.001f) f.give({gun, gun == kHalyard ? kScupper : kHalyard, kBodkin}, gun);
        play(t);
        if (t < 0.8f) return;
        const Solid s = f.worn(f.all[0].model, f.all[0].shape);
        REQUIRE(s.shape());
        const auto bone = [&](const char* name) { return static_cast<int>(std::find(s.shape()->names.begin(), s.shape()->names.end(), name) - s.shape()->names.begin()); };
        at.push_back(vec3(glm::inverse(s.of(bone("chest"))) * s.of(bone("head")) * vec4(0.0f, 1.70f, 0.0f, 1.0f)));
    });
    f.in = {};
    return at;
}
// Metres it goes further, or less far, from one picture to the next than the one before.
float jolt(const std::vector<vec3>& at) {
    float most = 0.0f;
    for (size_t i = 2; i < at.size(); ++i) most = std::max(most, glm::length(at[i] - 2.0f * at[i - 1] + at[i - 2]));
    return most;
}
void empty(Feel& f) {
    Sim::Supplies all = f.sim->supplies();
    all.guns.guns.fill(false);
    f.sim->supply(all);
}
} // namespace

// The scopes of these two reach back to the face. It was 0.09 to 0.11.
TEST_CASE("the head makes room for a long sight without a jolt") {
    Touching f;
    for (const int gun : {kHalyard, kLongshore}) {
        CAPTURE(gun);
        CHECK(jolt(headSeen(f, gun, 4.0f, [&](float t) {
            f.in.aim = true, f.in.move = {std::sin(1.3f * t) > 0.0f ? 1.0f : -1.0f, std::cos(t) > 0.0f ? 1.0f : 0.0f};
            f.sim->setLook(kEastward + 0.8f * std::sin(2.0f * t), 0.5f * std::sin(1.7f * t));
        })) < 0.012f);
        CHECK(jolt(headSeen(f, gun, 3.0f, [&](float t) { f.in.aim = std::fmod(t, 1.0f) > 0.4f; })) < 0.012f);
    }
}

TEST_CASE("with nothing in the hands both arms run along, one against the other") {
    Feel f;
    for (const bool sprint : {false, true}) {
        CAPTURE(sprint);
        const auto& v = f.run({-50, 0, 8}, kEastward, 60.0f, 3.5f, [&](float t) { if (t < 0.001f) empty(f); f.in.move = {0, 1}, f.in.sprint = sprint; });
        vec2 ahead(-9.0f), behind(9.0f), highAhead(0.0f), highBehind(0.0f);
        float together = 0.0f;
        for (const FeelFrame& p : v) {
            if (p.time < 2.0f) continue;
            const vec3 l = p.joints.at("hand_L") - p.joints.at("chest"), r = p.joints.at("hand_R") - p.joints.at("chest");
            together += (l.z - r.z) * (l.z - r.z);
            for (const int s : {0, 1}) {
                const vec3& h = s ? r : l;
                if (-h.z > ahead[s]) ahead[s] = -h.z, highAhead[s] = h.y;
                if (-h.z < behind[s]) behind[s] = -h.z, highBehind[s] = h.y;
            }
        }
        for (const int s : {0, 1}) {
            CHECK(ahead[s] - behind[s] > (sprint ? 0.40f : 0.25f));
            CHECK(highAhead[s] > highBehind[s] + 0.06f); // up before the chest, down by the hip
        }
        CHECK(together > 0.0f);
        CHECK(std::sqrt(together / 90.0f) > (sprint ? 0.25f : 0.15f)); // not side by side
        f.in = {};
    }
}

// The counter of the yard is a metre high, its near face at x -55; the big block two, at -28.
TEST_CASE("climbing, a hand stays where it was put on the edge") {
    Feel f;
    struct Over { vec3 from; float face, high; bool both; };
    for (const Over& o : {Over{{-59, 0, -35}, -55.0f, 1.0f, false}, Over{{-31, 0, 17}, -28.0f, 2.0f, true}}) {
        CAPTURE(o.high);
        const auto& v = f.run(o.from, kEastward, 60.0f, 3.0f, [&](float t) {
            if (t < 0.001f) empty(f);
            f.in.move = {0, 1}, f.in.jumpHeld = true;
            const float x = f.sim->motor().feet().x;
            if (x > o.face - 0.8f && x < o.face && f.sim->motor().state() == MoveState::Ground) f.in.jumpPressed = true;
        });
        for (const int s : {0, 1}) {
            if (s == 1 && !o.both) continue; // over a low one a single hand goes down
            int stays = 0, most = 0;
            vec3 was(0.0f);
            for (const FeelFrame& p : v) {
                const vec3 at = p.feet + glm::angleAxis(p.yaw, math::kUp) * p.joints.at(s ? "hand_R" : "hand_L");
                const bool on = p.state == MoveState::Climb && std::abs(at.y - o.high) < 0.10f && std::abs(at.x - o.face) < 0.20f && glm::length(at - was) < 0.07f;
                most = std::max(most, stays = on ? stays + 1 : 0);
                was = at;
            }
            CAPTURE(s);
            CHECK(most >= (o.both ? 14 : 5)); // pictures, sixty a second
        }
        f.in = {};
    }
}
