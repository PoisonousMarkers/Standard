#include "WorkMotion.h"
#include "PlayerModel.h"
#include <doctest/doctest.h>

using namespace wl;

namespace {
constexpr vec3 kAnchor{12, 6, -17};

bool closeTo(vec3 a, vec3 b) { return glm::distance(a, b) < 0.0001f; }
} // namespace

TEST_CASE("work: the mechanism arrives at the next detent and stays put") {
    for (int index = 0; index < static_cast<int>(Device::Count); ++index) {
        const auto device = static_cast<Device>(index);
        const bool selector = device == Device::Single || device == Device::Double;
        for (int i = selector ? 1 : 0; i <= (selector ? 3 : 1); ++i) {
            const int next = selector ? i % 3 + 1 : 1 - i;
            WorkMotion move{device, kAnchor, 0, i, next};
            CHECK(move.duration() >= 1.0f);
            CHECK(move.duration() <= 2.5f);
            const auto start = move.control();
            move.t = move.duration();
            const auto end = move.control();
            const auto idle = WorkMotion{device, kAnchor, 0, next, next}.control();
            CHECK(closeTo(end.position, idle.position));
            CHECK(closeTo(end.up(), idle.up()));
            CHECK_FALSE((closeTo(start.position, end.position) && closeTo(start.up(), end.up())));
            PlayerPose p;
            p.feet = {5, 6, 7};
            move.pose(p);
            CHECK(closeTo(p.feet, {5, 6, 7}));
            CHECK(p.search.id == -1);
        }
    }
}

TEST_CASE("work: lift the archive only after it clears the slot") {
    WorkMotion m{Device::Archive, kAnchor, 1.21f};
    const auto pulled = m.control().position - kAnchor;
    CHECK(pulled.z > 0.28f);
    CHECK(pulled.y == doctest::Approx(0));
    m.t = m.duration();
    CHECK(closeTo(m.control().position - kAnchor, {0, 0.36f, 0.32f}));
}

TEST_CASE("work: turning wheels carry the palms around opposite points of the rim") {
    for (Device d : {Device::Intake, Device::Return}) {
        WorkMotion m{d, kAnchor};
        const float sign = d == Device::Intake ? 1.0f : -1.0f;
        const vec3 right = glm::normalize(vec3(1, sign, 0)) * 0.235f;
        for (int i = 0; i <= 60; ++i) {
            m.t = 0.56f + 1.08f * static_cast<float>(i) / 60.0f;
            PlayerPose p;
            m.pose(p);
            REQUIRE(p.search.handles.has_value());
            CHECK(closeTo(p.search.at, m.control().position + vec3(0, 0, 0.055f)));
            if (d == Device::Intake) CHECK(closeTo(m.control().position, kAnchor));
            if (d == Device::Return && m.t >= 0.85f && m.t < 1.36f)
                CHECK(closeTo(m.control().position, kAnchor + vec3(0, 0, 0.126f)));
            CHECK(closeTo(p.search.handles->span, m.control().rotation * right));
            CHECK(p.search.handles->span.x > 0.16f);
            CHECK(closeTo(p.feet, kAnchor + vec3(0, -1.22f, 0.75f)));
        }
        m.t = m.duration();
        CHECK(closeTo(m.control().right(), {0, -sign, 0}));
    }
}

TEST_CASE("work: both palms close on the moving bar, only the free hand on a selector or exit") {
    for (Device d : {Device::Relay, Device::Press, Device::Single, Device::Double, Device::Count}) {
        const bool bar = d == Device::Relay || d == Device::Press;
        WorkMotion m{d, kAnchor, 0.78f, bar ? 0 : 1, bar ? 1 : 2};
        PlayerPose p;
        p.motion.fluid = true;
        p.side = 1.0f;
        if (d == Device::Count) {
            p.feet = kAnchor + vec3(0, -1.22f, 0.75f);
            p.search.kind = SearchView::Kind::Control;
            p.search.id = 0;
            p.search.at = kAnchor;
            p.search.opening = true;
        } else m.pose(p);
        if (bar) {
            const float length = d == Device::Relay ? 0.24f : 0.36f;
            CHECK(closeTo(p.search.at, kAnchor + m.control().up() * length));
        }
        Searching hands;
        hands.begin(p, 1.0f / 60.0f);
        hands.brings(1.0f);
        for (int s = 0; s < 2; ++s) {
            const float width = d == Device::Relay ? 0.17f : 0.14f;
            const vec3 target = p.search.at + vec3(bar ? (s ? width : -width) : 0.0f, 0, 0);
            Grasp grasp;
            HandShape shape{};
            hands.work(s, grasp, shape, target + vec3(0, 0, 0.45f), 0.68f);
            CHECK(hands.holding(s) == (bar || s == 0));
            if (bar || s == 0) CHECK(closeTo(grasp.at, target));
        }
    }
}
