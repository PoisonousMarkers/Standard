// The body and the guns are solid to each other.
#include "Touching.h"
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

// Not a check: prints how deep every gun is in the body, in millimetres. CONTACT_GUN, CONTACT_DO: only these.
TEST_CASE("contact table" * doctest::skip()) {
    Touching f;
    const char *only = std::getenv("CONTACT_GUN"), *what = std::getenv("CONTACT_DO");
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

// Prints where a gun touches at one moment: CONTACT_GUN, CONTACT_DO, CONTACT_AT.
TEST_CASE("contact spots" * doctest::skip()) {
    Touching f;
    const int g = std::atoi(std::getenv("CONTACT_GUN"));
    const float at = static_cast<float>(std::atof(std::getenv("CONTACT_AT")));
    for (const Doing& d : doings()) {
        if (std::string(d.name) != std::getenv("CONTACT_DO")) continue;
        f.run(kOpen, kEast, 60.0f, at, [&](float t) {
            if (t < 0.001f) f.give({g, g == kHalyard ? kScupper : kHalyard, kBodkin}, g);
            d.play(f, t);
        });
        const Solid body = f.worn(f.art.player, f.bodyShape), gun = f.gunNow(g);
        std::map<std::string, std::vector<std::pair<float, vec3>>> spots;
        for (const Shape::Point& p : gun.shape()->skin)
            if (const Solid::Touch t = body.touch(gun.world(p), 0.012f); t.bone != Shape::kNoBone) spots[body.shape()->names[static_cast<size_t>(t.bone)]].push_back({t.distance, p.at});
        for (auto& [bone, v] : spots) {
            std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            std::printf("%-14s %4d points, deepest %.0f mm at gun %.2f %.2f %.2f\n", bone.c_str(), static_cast<int>(v.size()), static_cast<double>(1000 * v[0].first), static_cast<double>(v[0].second.x), static_cast<double>(v[0].second.y), static_cast<double>(v[0].second.z));
        }
        const mat4 chest = body.of(f.bodyShape->names.size() ? static_cast<int>(std::find(f.bodyShape->names.begin(), f.bodyShape->names.end(), "chest") - f.bodyShape->names.begin()) : 0);
        const vec3 o = vec3(glm::inverse(chest) * f.figure.gunFrame(g).body * vec4(0, 0, 0, 1));
        std::printf("gun origin in the figure at rest: %.3f %.3f %.3f\n", static_cast<double>(o.x), static_cast<double>(o.y), static_cast<double>(o.z));
    }
}

// Prints what the gun in the hands touches, picture by picture: CONTACT_GUN, CONTACT_DO.
TEST_CASE("contact time" * doctest::skip()) {
    Touching f;
    const int g = std::atoi(std::getenv("CONTACT_GUN"));
    for (const Doing& d : doings()) {
        if (std::string(d.name) != std::getenv("CONTACT_DO")) continue;
        float before = -1.0f;
        f.run(kOpen, kEast, 60.0f, d.to, [&](float t) {
            if (t < 0.001f) f.give({g, g == kHalyard ? kScupper : kHalyard, kBodkin}, g);
            d.play(f, t);
            if (t < 0.02f || t == before) return;
            before = t;
            const Solid body = f.worn(f.art.player, f.bodyShape), gun = f.gunNow(g);
            std::map<std::string, float> deep;
            Touching::Skin skin;
            skin.of(body);
            for (const Shape::Point& p : gun.shape()->skin)
                if (const Solid::Touch t1 = body.touch(gun.world(p), 0.0f); t1.bone != Shape::kNoBone) { float& v = deep[body.shape()->names[static_cast<size_t>(t1.bone)]]; if (-t1.distance * 1000.0f > v) v = std::max(v, skin.depth(gun.world(p), -t1.distance) * 1000.0f); }
            std::printf("T %.3f", double(t));
            for (const auto& [n, v] : deep) if (v > 12.0f) std::printf("  %s %.0f", n.c_str(), double(v));
            std::printf("\n");
        });
    }
}

TEST_CASE("gun profile" * doctest::skip()) {
    Touching f;
    for (int g = 0; g < kWeaponCount; ++g) {
        if (isPistol(g)) continue;
        const Shape& s = *f.art.shapes->guns[static_cast<size_t>(g)];
        const Grasp& front = gunGrasps(g).front; const Grasp& grip = gunGrasps(g).grip;
        std::printf("%s grip %.2f front %.3f %.3f %.3f palm %.2f %.2f %.2f long %.3f\n", weaponItem(g), double(grip.at.z), double(front.at.x), double(front.at.y), double(front.at.z), double(front.palm.x), double(front.palm.y), double(front.palm.z), double(longReach(g)));
        for (float z = front.at.z - 0.06f; z < front.at.z + 0.20f; z += 0.02f) {
            float low = 9, wide = 0;
            for (const Shape::Point& p : s.skin) if (std::abs(p.at.z - z) < 0.012f && std::abs(p.at.x) < 0.02f) low = std::min(low, p.at.y);
            for (const Shape::Point& p : s.skin) if (std::abs(p.at.z - z) < 0.012f && p.at.y < low + 0.05f) wide = std::max(wide, std::abs(p.at.x));
            std::printf(" %.2f:%.0f/%.0f", double(z - front.at.z), double(1000 * low), double(1000 * wide));
        }
        std::printf("\n");
    }
}

TEST_CASE("shape slice" * doctest::skip()) {
    const auto all = figureShapes();
    const float y = static_cast<float>(std::atof(std::getenv("SLICE")));
    for (float z = -0.24f; z < 0.24f; z += 0.02f) {
        for (float x = -0.30f; x < 0.30f; x += 0.01f) { const float d = all->body->distance({x, y, z}); std::printf("%c", d > 0.0f ? '.' : static_cast<char>('0' + std::min(static_cast<int>(-d * 100.0f), 9))); }
        std::printf("\n");
    }
}
