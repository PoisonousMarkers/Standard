#include <doctest/doctest.h>
#include "core/FixedTimestep.h"

using namespace sd;

static int runSteps(FixedTimestep& ts, double frame) {
    ts.advance(frame);
    int n = 0;
    while (ts.step()) ++n;
    return n;
}

TEST_CASE("fixed timestep runs one step per 1/60 s regardless of frame rate") {
    FixedTimestep ts(1.0 / 60.0);
    int total = 0;
    for (int i = 0; i < 144; ++i) total += runSteps(ts, 1.0 / 144.0); // one second at 144 fps
    CHECK(total >= 59);
    CHECK(total <= 60);

    FixedTimestep slow(1.0 / 60.0);
    total = 0;
    for (int i = 0; i < 30; ++i) total += runSteps(slow, 1.0 / 30.0); // one second at 30 fps
    CHECK(total == 60);
}

TEST_CASE("alpha is the leftover fraction of a step") {
    FixedTimestep ts(0.1);
    CHECK(runSteps(ts, 0.25) == 2);
    CHECK(ts.alpha() == doctest::Approx(0.5));
}

TEST_CASE("huge frame spikes are clamped so the sim does not spiral") {
    FixedTimestep ts(1.0 / 60.0, 0.25, 8);
    int n = runSteps(ts, 5.0);
    CHECK(n <= 8);
    CHECK(ts.alpha() < 1.0);
}
