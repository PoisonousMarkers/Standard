// The guns taken apart: every slot gets its piece, every mod has a model that fits there, and the
// way a part comes off and the next one goes on.
#include "GunArt.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>

namespace wl {

namespace {
const std::string kAssets = std::string(WL_DATA_DIR) + "/../";

std::string text(const std::string& file) {
    std::ifstream in(kAssets + file);
    REQUIRE_MESSAGE(in.good(), file);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
GunPlaces places() {
    GunPlaces p;
    std::string error;
    REQUIRE_MESSAGE(parseGunPlaces(p, text("data/gun_pieces.json"), &error), error);
    return p;
}
GunModCatalog mods() {
    GunModCatalog c;
    std::string error;
    REQUIRE_MESSAGE(parseGunMods(c, text("data/gun_mods.json"), &error), error);
    return c;
}
struct Cut {
    MeshData mesh;
    std::vector<size_t> of; // each triangle
    float muzzle(size_t cut) const {
        float z = std::numeric_limits<float>::max();
        for (size_t t = 0; t < of.size(); ++t)
            for (size_t k = 0; of[t] == cut && k < 3; ++k) z = std::min(z, mesh.vertices[mesh.indices[3 * t + k]].position.z);
        return z;
    }
};
Cut cut(int gun, const GunPlaces& p) {
    const char* files[] = {"halyard", "scupper", "bodkin"};
    const auto model = gltf::parseFile(kAssets + "models/stage-03/" + files[gun] + ".glb");
    REQUIRE(model.has_value());
    Cut c;
    for (size_t i = 0; i < model->parts.size(); ++i) {
        MeshData piece;
        const std::vector<size_t> of = cutMesh(*model, i, p[static_cast<size_t>(gun)], piece);
        c.mesh.append(piece, mat4(1.0f));
        c.of.insert(c.of.end(), of.begin(), of.end());
    }
    return c;
}
} // namespace

TEST_CASE("gun art: every slot of the three guns gets a standard part, and no triangle is lost") {
    const GunPlaces p = places();
    const GunModCatalog c = mods();
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(g);
        const Cut gun = cut(g, p);
        CHECK(gun.of.size() == gun.mesh.indices.size() / 3);
        std::array<int, kGunCuts> count{};
        for (const size_t to : gun.of) {
            REQUIRE(to < kGunCuts);
            ++count[to];
        }
        const auto& slots = c.slots[static_cast<size_t>(g)];
        for (size_t s = 0; s < kSlotCount; ++s) {
            CAPTURE(s);
            CHECK((count[s] > 0) == (std::find(slots.begin(), slots.end(), static_cast<GunSlot>(s)) != slots.end()));
        }
        CHECK(count[kGunAction] > 0);
        CHECK(count[kGunBody] > static_cast<int>(gun.of.size()) / 4); // most of it stays a gun
    }
}

TEST_CASE("gun art: every mod has a model, and it fits where the numbers say") {
    const GunPlaces p = places();
    const GunModCatalog c = mods();
    std::array<Cut, kWeaponCount> guns;
    for (int g = 0; g < kWeaponCount; ++g) guns[static_cast<size_t>(g)] = cut(g, p);
    for (const GunMod& mod : c.mods) {
        CAPTURE(mod.id);
        const auto model = gltf::parseFile(kAssets + "models/gun-parts/" + mod.id + ".glb");
        REQUIRE(model.has_value());
        AABB box{vec3(1.0e9f), vec3(-1.0e9f)};
        for (size_t i = 0; i < model->parts.size(); ++i)
            for (const Vertex& v : atRest(*model, i).vertices) box = {glm::min(box.min, v.position), glm::max(box.max, v.position)};
        const vec3 size = box.max - box.min;
        CHECK(std::max({size.x, size.y, size.z}) < 0.6f);
        CHECK(std::max({size.x, size.y, size.z}) > 0.05f);
        for (int k = 0; k < 3; ++k) { // the slot is at the part, not somewhere next to it
            CHECK(box.min[k] < 0.03f);
            CHECK(box.max[k] > -0.03f);
        }
        if (mod.slot != GunSlot::Barrel) continue;
        const float tip = p[static_cast<size_t>(mod.gun)][static_cast<size_t>(mod.slot)].at.z + box.min.z;
        CHECK(guns[static_cast<size_t>(mod.gun)].muzzle(static_cast<size_t>(mod.slot)) - tip == doctest::Approx(mod.muzzle).epsilon(0.001).scale(5.0)); // half a centimetre
    }
}

TEST_CASE("gun art: a file of places with a mistake is refused, and what was loaded stays") {
    GunPlaces p = places();
    const vec3 was = p[0][0].at;
    std::string error;
    CHECK_FALSE(parseGunPlaces(p, "{", &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(parseGunPlaces(p, "{\"HALBERD\": {}}", &error));
    CHECK(p[0][0].at == was);
}

TEST_CASE("gun art: a part comes off, is changed out of sight, and the next one goes on") {
    for (const float end : {0.0f, 1.0f}) {
        const PartSwap s = partSwap(end);
        CHECK(s.out == 0.0f);
        CHECK(s.away == 0.0f);
        CHECK(s.hand == 0.0f);
        CHECK(s.fresh == (end == 1.0f));
    }
    PartSwap was = partSwap(0.0f);
    bool gone = false;
    for (int i = 1; i <= 240; ++i) { // the four seconds, step by step
        const PartSwap s = partSwap(static_cast<float>(i) / 240.0f);
        CAPTURE(i);
        CHECK(std::abs(s.out - was.out) < 0.08f); // nothing jumps
        CHECK(std::abs(s.away - was.away) < 0.08f);
        CHECK(std::abs(s.hand - was.hand) < 0.12f);
        if (s.fresh != was.fresh) {
            CHECK(std::min(s.away, was.away) > 0.93f); // only in the pouch
            gone = true;
        }
        if (s.out > 0.0f) CHECK(s.hand == doctest::Approx(1.0f)); // the hand has it
        if (s.away > 0.05f) CHECK(s.out > 0.5f);                  // clear of the gun first
        was = s;
    }
    CHECK(gone);
}

} // namespace wl
