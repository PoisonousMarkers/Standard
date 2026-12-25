// The guns taken apart: every slot gets its piece, every mod has a model that fits there, and the
// way a part comes off and the next one goes on.
#include "GunArt.h"
#include "GunKinds.h"
#include "GunParts.h"
#include "Skeletons.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <filesystem>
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
    const auto model = gltf::parseFile(kAssets + "models/stage-03/" + weaponItem(gun) + ".glb");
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

TEST_CASE("gun art: every slot of every gun gets a standard part, and no triangle is lost") {
    const GunPlaces p = places();
    const GunModCatalog c = mods();
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(std::string(weaponName(g)));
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
        CHECK(count[kGunBody] > static_cast<int>(gun.of.size()) / 6); // much of it stays a gun: of the Bodkin the slide is the bigger part
    }
}

TEST_CASE("gun art: every mod has a model, and it fits where the numbers say") {
    const GunPlaces p = places();
    const GunModCatalog c = mods();
    std::array<Cut, kWeaponCount> guns;
    for (int g = 0; g < kWeaponCount; ++g) guns[static_cast<size_t>(g)] = cut(g, p);
    std::set<std::string> used;
    for (const GunMod& mod : c.mods)
    for (const int g : mod.guns) {
        const std::string name = partModel(p, g, mod);
        CAPTURE(name);
        CAPTURE(std::string(weaponName(g)));
        used.insert(name + ".glb");
        const auto model = gltf::parseFile(kAssets + "models/gun-parts/" + name + ".glb");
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
        CHECK(mod.muzzle[static_cast<size_t>(g)] < 0.13f); // more, and on the back it hangs to the ankles
        if (mod.id.starts_with("halyard")) CHECK(size.x < 0.075f); // an arm is no thicker; the brake with its ears is the widest
        const float tip = p[static_cast<size_t>(g)][static_cast<size_t>(mod.slot)].at.z + box.min.z;
        CHECK(guns[static_cast<size_t>(g)].muzzle(static_cast<size_t>(mod.slot)) - tip == doctest::Approx(mod.muzzle[static_cast<size_t>(g)]).epsilon(0.001).scale(5.0)); // half a centimetre
    }
    for (const auto& file : std::filesystem::directory_iterator(kAssets + "models/gun-parts")) CHECK_MESSAGE(used.contains(file.path().filename().string()), file.path().filename().string());
}

TEST_CASE("gun art: a barrel too short for the end of the body goes on without it") {
    const auto scupper = gltf::parseFile(kAssets + "models/stage-03/scupper.glb");
    REQUIRE(scupper.has_value());
    float tip = 0.0f; // how far ahead of the shortened barrel's muzzle the end of the body reaches
    const GunPlaces p = places();
    const Cut gun = cut(1, p);
    bool found = false;
    for (size_t i = 0; i < scupper->parts.size(); ++i) {
        if (scupper->parts[i].name != "foretip") continue;
        found = true;
        MeshData whole;
        for (const size_t to : cutMesh(*scupper, i, p[1], whole)) CHECK(to == kGunBody);
        for (const Vertex& v : whole.vertices) tip = std::min(tip, v.position.z);
    }
    CHECK(found);
    int shorter = 0;
    CHECK(GunArt::keepsTip(kScupper, nullptr));
    const GunModCatalog c = mods();
    for (const GunMod& mod : c.mods) {
        if (mod.slot != GunSlot::Barrel) continue;
        CAPTURE(mod.id);
        CHECK(GunArt::keepsTip(kScupper, &mod) == (mod.muzzle[kScupper] > -0.05f));
        if (GunArt::keepsTip(kScupper, &mod)) continue;
        ++shorter;
        CHECK(tip < gun.muzzle(static_cast<size_t>(GunSlot::Barrel)) - mod.muzzle[kScupper] + 0.02f); // it would stand round the muzzle, or ahead of it
    }
    CHECK(shorter == 3);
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

TEST_CASE("gun art: a gun is drawn in the hands and nowhere else, one that borrows a model too") {
    // Every gun its own colour, one piece each. No meshes: only what is put where counts.
    const auto colour = [](int gun) { return 0.05f * static_cast<float>(gun + 1); };
    Art art;
    art.player = bonesOf(modelFile("wracker"), "wracker");
    art.guns = {bonesOf(modelFile("halyard"), "halyard"), bonesOf(modelFile("scupper"), "scupper"), bonesOf(modelFile("bodkin"), "bodkin")};
    art.gunArt = std::make_shared<GunArt>();
    for (int g = 0; g < kWeaponCount; ++g) {
        Material m;
        m.color = vec4(colour(g), 0.0f, 0.0f, 1.0f);
        art.gunArt->guns[static_cast<size_t>(g)][kGunBody] = {{nullptr, m}};
    }
    const Tuning tuning;
    const GunLoadout loadout(tuning);
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(std::string(weaponName(g)));
        World world;
        const Entity floor = world.create(Transform{}); // the first thing in a world is somebody else's
        world.add<MeshRenderer>(floor, MeshRef{}, Material{});
        PlayerModel player;
        player.build(world, art);
        GunParts parts;
        parts.build(world, art, player);
        PlayerPose p;
        p.has.fill(false);
        p.has[static_cast<size_t>(g)] = true;
        p.weapon = p.nextWeapon = g;
        p.aim = 1.0f;
        p.gun = gunLine(p.feet, 0.0f, 0.0f, 0.0f, 1.0f, g);
        for (int i = 0; i < 30; ++i) {
            player.pose(p, 1.0f / 60.0f);
            parts.pose(player, loadout);
        }
        int drawn = 0;
        for (const Entity e : world.view<Transform, MeshRenderer>()) {
            const MeshRenderer& r = world.get<MeshRenderer>(e);
            if (e == floor || !r.visible) continue;
            for (int other = 0; other < kWeaponCount; ++other) {
                if (std::abs(r.material.color.r - colour(other)) > 1e-4f || r.material.color.g != 0.0f) continue;
                CHECK(other == g);
                ++drawn;
                const Transform& t = world.get<Transform>(e);
                CHECK(t.position.y > 1.0f); // up at the shoulder, not on a hip or on the back
                CHECK(glm::length(t.position - player.muzzle()) < 1.5f);
                CHECK(t.scale.z == doctest::Approx(g < kYardGuns ? 1.0f : kGunKinds[static_cast<size_t>(g)].length).epsilon(0.001));
            }
        }
        CHECK(drawn == 1);
        CHECK(world.get<Transform>(floor).position == vec3(0.0f));
        CHECK(world.get<MeshRenderer>(floor).visible);
    }
}

} // namespace wl
