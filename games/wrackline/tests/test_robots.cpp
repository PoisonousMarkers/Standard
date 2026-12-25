#include "Fight.h"

using namespace wl;

TEST_CASE("a target board falls and stands up again") {
    Fight f;
    Robot& b = f.add(RobotKind::Board, f.yard.targetSpots[0], 0.5f * math::kPi, f.yard.range);
    f.step();
    f.hit(b, "board", 200);
    CHECK_FALSE(b.dead());
    CHECK(f.hit(b, "board", 50).killed);
    f.run(1.0f);
    CHECK(b.dead());
    f.run(2.0f);
    CHECK_FALSE(b.dead());
    CHECK_FALSE(b.finished());
    CHECK(b.body().core == doctest::Approx(240.0f));
    CHECK(f.count(Fx::BoardDown) == 1);
    CHECK(f.count(Fx::BoardUp) == 1);
    CHECK(f.hit(b, "bullseye", 10).damage == doctest::Approx(25.0f));
}
