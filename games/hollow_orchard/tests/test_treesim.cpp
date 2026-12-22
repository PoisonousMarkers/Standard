#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include "TreeSim.h"
#include <cstdio>

using namespace ho;

TEST_CASE("a kept tree grows to a mature, open-centred shape") {
    Tree t = makeTree(0, 10, 7, true);
    std::printf("limbs %zu height %.2f structure %.0f buds %d wood %.1f\n", t.limbs.size(), evaluateStructure(t).height, t.structure, t.buds, totalWood(t));
    CHECK(t.limbs.size() > 30);
    CHECK(evaluateStructure(t).height < 4.2f);
    CHECK(t.structure > 70.0f);
}

TEST_CASE("a tree left unpruned for three years is choked with crossing limbs") {
    for (uint32_t seed : {102u, 7u, 55u}) {
        Tree t = makeTree(0, 14, seed, true, 3);
        const StructureReport r = evaluateStructure(t);
        std::printf("choked seed %u: limbs %zu crossings %zu centre %zu structure %.0f\n", seed, t.limbs.size(), r.crossings.size(), r.centre.size(), t.structure);
        CHECK(!r.crossings.empty());
        CHECK(t.structure < 70.0f);
    }
}
