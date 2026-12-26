// The body and the guns are solid to each other.
#include "Touching.h"
#include "GunLevels.h"
#include <cstdio>
#include <cstdlib>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;
}

TEST_CASE("a shape knows what is inside of it") {
    ModelData ball;
    ball.parts.push_back({"ball", primitives::sphere(0.2f, 48, 24), {}});
    const auto s = Shape::of(ball, 0.01f);
    for (const vec3 way : {vec3(1, 0, 0), glm::normalize(vec3(1, 2, -1)), glm::normalize(vec3(-1, 0.3f, 0.7f))})
        for (const float r : {0.02f, 0.10f, 0.18f, 0.21f, 0.24f}) {
            CAPTURE(r);
            CHECK(s->distance(way * r) == doctest::Approx(r - 0.2f).epsilon(0.03));
            if (r > 0.05f) CHECK(glm::dot(s->outward(way * r), way) > 0.99f);
        }
    CHECK(s->skin.size() > 200);
}

TEST_CASE("the gun in the hands stays out of the body, whatever it does") {
    // The Donkey is the thickest, the Keelson the longest. Eight millimetres go unseen in cloth and between plates; an arm
    // on its way past may be touched for a moment.
    Touching f;
    for (const auto& [g, what] : std::initializer_list<std::pair<int, const char*>>{{kDonkey, "sprint"}, {kDonkey, "aim left shoulder"}, {kKeelson, "jump"}, {kKeelson, "sprint"}})
        for (const Doing& d : doings()) {
            if (std::string(d.name) != what) continue;
            CAPTURE(g);
            CAPTURE(what);
            Touching::Row worst;
            int n = 0;
            f.run(kOpen, kEast, 60.0f, d.to, [&](float t) {
                if (t < 0.001f) f.give({g, kHalyard, kBodkin}, g);
                if (t > d.from && n++ % 6 == 0) {
                    const auto now = f.now(t);
                    for (size_t o = 0; o < Touching::kOf; ++o)
                        if (now[0][o].depth > worst[o].depth) worst[o] = now[0][o];
                }
                d.play(f, t);
            });
            f.in = {};
            CHECK(worst[Touching::Legs].depth < 0.025f);
            CHECK(worst[Touching::Head].depth < 0.025f);
            CHECK(worst[Touching::Trunk].depth < 0.045f);
            CHECK(worst[Touching::Gear].depth < 0.025f);
        }
}

TEST_CASE("in a roll no gun goes into the ground") {
    Touching f;
    for (const int held : {kHalyard, kScupper}) {
        float least = 9.0f, when = 0.0f;
        int which = -1;
        f.run(kOpen, kEast, 60.0f, 2.4f, [&](float t) {
            if (t < 0.001f) f.give({kHalyard, kScupper, kBodkin}, held);
            f.in.move = {0, 1};
            f.in.rollPressed |= std::abs(t - 1.2f) < 0.001f;
            if (t < 1.2f) return;
            for (const int g : {kHalyard, kScupper, kBodkin}) {
                const Solid gun = f.gunNow(g);
                if (!gun.shape()) continue;
                for (const Shape::Point& p : gun.shape()->skin)
                    if (const float high = gun.world(p).y - f.sim->motor().feet().y; high < least) least = high, when = t, which = g;
            }
        });
        f.in = {};
        CAPTURE(held);
        CAPTURE(which);
        CAPTURE(when);
        CHECK(least > -0.02f);
    }
}

// The forearm passes beside the stock of these two, whose magazine is behind the hand: the gun has to find the place
// where there is room for both, and to find it again after what took it out of there.
TEST_CASE("in a long sprint the gun does not stay in the forearm") {
    for (const int g : {kHalyard, kKeelson})
        for (const int first : {0, 1, 2}) { // it just runs; after a roll; after a jump
            Touching f;
            std::array<double, 4> deep{};
            std::array<int, 4> n{};
            int all = 0;
            f.run(kOpen, kEast, 60.0f, 6.0f, [&](float t) {
                if (t < 0.001f) f.give({g, kScupper, kBodkin}, g);
                f.in.move = {0, 1}, f.in.sprint = t > 1.0f;
                if (std::abs(t - 1.0f) < 0.001f) f.in.rollPressed = first == 1, f.in.jumpPressed = first == 2;
                if (t < 2.0f || all++ % 3 != 0) return;
                const size_t second = std::min(static_cast<size_t>(t) - 2, deep.size() - 1);
                const Overlap in = f.now(t)[0][Touching::Arms];
                deep[second] += static_cast<double>(1000.0f * std::max(in.depth - 0.012f, 0.0f)), ++n[second];
            });
            f.in = {};
            for (size_t i = 0; i < deep.size(); ++i) {
                INFO(std::string(weaponItem(g)), ", ", first, ", second ", i + 2);
                // Caught it was 20 to 30; after a roll or a jump it needs a moment to come back. How much of one depends on
                // the step it lands in: 40 jumps with the Halyard in slightly other directions had up to 6.8 in the first second.
                CHECK(deep[i] / std::max(n[i], 1) < (i == 0 && first > 0 ? 12.0 : 7.0));
            }
        }
}

TEST_CASE("the demo rifle clears the arm at rest, walking, sprinting and stopping") {
    Touching f;
    f.bag = PlayerPose::Pack::Big;
    std::array<Overlap, 4> deepest{};
    std::array<int, 4> samples{};
    f.run(kOpen, kEast, 60.0f, 5.0f, [&](float t) {
        if (t < 0.001f) {
            f.give({kHalyard, kKedge}, kHalyard);
            f.sim->setLevel(kHalyard, kMostLevel);
            f.sim->wearVest(75.0f, 75.0f);
        }
        f.in.move = {0, t >= 1.5f && t < 3.5f ? 1.0f : 0.0f};
        f.in.sprint = t >= 2.0f && t < 3.5f;
        if (t < 1.0f) return;
        REQUIRE(f.sim->guns().current() == kHalyard);
        REQUIRE(f.gunNow(kHalyard).shape());
        const size_t stop = t < 1.5f ? 0 : t < 2.0f ? 1 : t < 3.5f ? 2 : 3;
        ++samples[stop];
        const Overlap at = f.now(t, false)[0][Touching::Arms];
        if (at.depth > deepest[stop].depth) deepest[stop] = at;
    });
    for (size_t i = 0; i < samples.size(); ++i) {
        CAPTURE(i);
        CHECK(samples[i] >= 25);
        CAPTURE(deepest[i].where);
        CAPTURE(deepest[i].time);
        CHECK(deepest[i].depth < 0.012f); // same cloth allowance as the sustained sprint
    }
}

TEST_CASE("the knees do not rattle the gun in a run") {
    for (const int g : {kHalyard, kLongshore, kKeelson})
        for (const bool sprints : {false, true}) {
            Touching f;
            vec3 before(0.0f), went(0.0f);
            float most = 0.0f, sum = 0.0f;
            int n = 0;
            f.run(kOpen, kEast, 60.0f, 5.0f, [&](float t) {
                if (t < 0.001f) f.give({g, kScupper, kBodkin}, g);
                f.in.move = {0, 1}, f.in.sprint = sprints && t > 0.5f;
                const vec3 at = vec3(f.figure.gunFrame(g).body[3]), goes = at - before;
                if (t > 2.0f) { // from one picture to the next it changes its way by so much
                    const float jerk = 1000.0f * glm::length(goes - went);
                    most = std::max(most, jerk), sum += jerk, ++n;
                }
                before = at, went = goes;
            });
            f.in = {};
            INFO(std::string(weaponItem(g)), std::string(sprints ? ", sprint" : ", jog"), ", mean ", sum / static_cast<float>(n), ", most ", most);
            CHECK(most < 25.0f);
            CHECK(sum / static_cast<float>(n) < 8.0f);
        }
}

TEST_CASE("a gun on the back lies against whatever is worn there") {
    Touching f;
    for (const auto bag : {PlayerPose::Pack::None, PlayerPose::Pack::Small, PlayerPose::Pack::Standard, PlayerPose::Pack::Big})
        for (const float vest : {0.0f, 75.0f}) {
            CAPTURE(static_cast<int>(bag));
            CAPTURE(vest);
            f.bag = bag;
            float least = 1.0f;
            f.run(kOpen, kEast, 60.0f, 1.5f, [&](float t) {
                if (t < 0.001f) f.give({kHalyard, kScupper}, kHalyard), f.sim->wearVest(vest, vest);
                if (t < 1.4f) return;
                const Solid gun = f.gunNow(kScupper);
                for (const Touching::Worn& w : f.all)
                    if (const Solid s = f.worn(w.model, w.shape); s.shape())
                        for (const vec3& at : gun.shape()->few) least = std::min(least, s.touch(vec3(gun.of(0) * vec4(at, 1.0f)), 0.4f).distance);
            });
            CHECK(least > -0.012f);
            CHECK(least < 0.030f); // it hung 0.15 m behind the small one
        }
}

// Not a check: prints how deep every gun is in the body, in millimetres. CONTACT_GUN, CONTACT_DO: only these. CONTACT_VEST: 50 or 75, with that vest on.
// CONTACT_PACK: 0 none .. 3 the big one.
TEST_CASE("contact table" * doctest::skip()) {
    Touching f;
    const char *only = std::getenv("CONTACT_GUN"), *what = std::getenv("CONTACT_DO"), *vest = std::getenv("CONTACT_VEST"), *bag = std::getenv("CONTACT_PACK");
    if (bag) f.bag = static_cast<PlayerPose::Pack>(std::atoi(bag));
    for (int g = 0; g < kWeaponCount; ++g) {
        if (only && std::string(",") .append(only).append(",").find("," + std::to_string(g) + ",") == std::string::npos) continue;
        for (const Doing& d : doings()) {
            if (what && std::string(d.name).find(what) == std::string::npos) continue;
            std::array<Touching::Row, 2> worst;
            const int other = g == kHalyard ? kScupper : kHalyard;
            int n = 0;
            double score = 0.0;
            f.run(kOpen, kEast, 60.0f, d.to, [&](float t) {
                if (t < 0.001f) isPistol(g) ? f.give({g, kHalyard, kScupper}, g) : f.give({g, other, kBodkin}, g);
                if (t < 0.001f && vest) f.sim->wearVest(static_cast<float>(std::atof(vest)), static_cast<float>(std::atof(vest)));
                if (t > d.from && n++ % 3 == 0) {
                    const auto now = f.now(t);
                    for (size_t w = 0; w < 2; ++w)
                        for (size_t o = 0; o < Touching::kOf; ++o) {
                            score += 1000.0 * static_cast<double>(std::max(now[w][o].depth - 0.012f, 0.0f));
                            if (now[w][o].depth > worst[w][o].depth) worst[w][o] = now[w][o];
                        }
                }
                d.play(f, t);
            });
            f.in = {};
            std::printf("score %s %d %.1f\n", d.name, g, score / std::max((n + 2) / 3, 1));
            for (size_t w = 0; w < 2; ++w) {
                std::printf("%-10s %-18s %s", weaponItem(g), d.name, w ? "back " : "hands");
                for (size_t o = 0; o < Touching::kOf; ++o) {
                    const Overlap& x = worst[w][o];
                    if (x.depth > 0.0005f) std::printf("  %s %.0f (%s %.2f)", Touching::name(static_cast<int>(o)), static_cast<double>(1000.0f * x.depth), x.where.c_str(), static_cast<double>(x.time));
                }
                std::printf("\n");
            }
        }
    }
}

TEST_CASE("contact cost" * doctest::skip()) {
    for (const bool shapes : {false, true}) {
        Touching f;
        if (!shapes) f.art.shapes = nullptr;
        for (const char* what : {"jog", "aim", "roll", "swap"})
            for (const Doing& d : doings())
                if (std::string(d.name) == what) {
                    double most = 0.0, sum = 0.0;
                    int n = 0;
                    auto last = std::chrono::steady_clock::now();
                    f.run(kOpen, kEast, 60.0f, d.to, [&](float t) {
                        if (t < 0.001f) f.give({kHalyard, kScupper, kBodkin}, kHalyard);
                        const auto now = std::chrono::steady_clock::now();
                        const double ms = std::chrono::duration<double, std::milli>(now - last).count();
                        last = now;
                        if (t > 0.2f) most = std::max(most, ms), sum += ms, ++n;
                        d.play(f, t);
                    });
                    f.in = {};
                    std::printf("%s %s: %.2f ms a picture, most %.2f\n", shapes ? "solid" : "before", what, sum / n, most);
                }
    }
}
