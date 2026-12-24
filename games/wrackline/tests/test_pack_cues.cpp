// What is heard while loot goes through the hands: by its kind, by the case, and nothing from the pack's own page.
#include "Fight.h"
#include "LootFiles.h"
#include "PackCues.h"
#include "Recordings.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <set>

namespace wl {

namespace {

SoundBank& shipped() {
    static SoundBank bank;
    static const bool ok = bank.load(std::string(WL_DATA_DIR) + "/../audio");
    REQUIRE(ok);
    return bank;
}

struct Hands : YardWorld {
    LootData data = shippedLoot();
    Loot loot{world, physics, art, data};
    Audio audio{AudioConfig{.device = false}};
    PackCues cues;
    LootInput in;

    Hands() : YardWorld(false) { loot.start(1234, {{"yard", vec3(0.0f)}}); }

    void look(const vec3& feet, const vec3& at) {
        in.feet = feet;
        in.eye = feet + vec3(0, 1.65f, 0);
        in.forward = glm::normalize(at - in.eye);
    }
    void step(bool page = false, SoundBank& bank = shipped()) {
        cues.before(loot);
        loot.step(in, kDt);
        in.use = false;
        physics.step(kDt);
        world.flushDestroyed();
        cues.tell(audio, bank, loot, 1.0f, page);
        loot.events.clear();
        loot.noises.clear();
    }
    int heard(const std::string& name) const { return static_cast<int>(std::count(cues.played.begin(), cues.played.end(), name)); }
    int sealed() const { // a company case with nobody at it
        for (size_t i = 0; i < loot.cases().size(); ++i)
            if (loot.cases()[i].sealed && !loot.cases()[i].bag) return static_cast<int>(i);
        FAIL("no case");
        return -1;
    }
    void standAt(int index) {
        const Spot& s = loot.cases()[static_cast<size_t>(index)].spot;
        look(s.position + yawForward(s.yaw), s.position + vec3(0, 0.4f, 0));
    }
};

} // namespace

TEST_CASE("pack cues: what is picked up sounds like what it is" * needsRecordings()) {
    for (const auto& [item, sound] : {std::pair{"bolts", "item_metal"}, std::pair{"medicine", "item_soft"}}) {
        CAPTURE(item);
        Hands h;
        const vec3 clear(-20, 0, -35); // the empty lane
        h.loot.place({item, 1}, clear + vec3(0, 0.3f, -1));
        h.look(clear, clear + vec3(0, 0, -1));
        for (int i = 0; i < 40; ++i) h.step();
        CHECK(h.cues.played.empty());
        REQUIRE(h.loot.target().type == Loot::Target::Type::Item);
        h.in.use = true;
        h.step();
        CHECK(h.loot.ground().empty());
        CHECK(h.cues.played == std::vector<std::string>{sound});
    }
}

TEST_CASE("pack cues: a case is heard while it opens, then its lid, then each thing in it" * needsRecordings()) {
    Hands h;
    const int index = h.sealed();
    h.standAt(index);
    h.in.use = true;
    for (int i = 0; i < 30; ++i) h.step();
    CHECK(h.heard("case_open") == 1);
    CHECK(h.audio.activeVoices() == 1);
    h.in.able = false;
    h.step();
    h.in.able = true;
    for (int i = 0; i < 30; ++i) h.audio.update(kDt);
    CHECK(h.audio.activeVoices() == 0);
    CHECK(h.heard("case_lid") == 0);

    h.in.use = true;
    for (int i = 0; i < 70; ++i) h.step();
    CHECK_FALSE(h.loot.cases()[static_cast<size_t>(index)].sealed);
    CHECK(h.heard("case_open") == 2);
    CHECK(h.heard("case_lid") == 1);

    h.cues.played.clear();
    h.in.looking = index;
    int things = 0;
    for (const Stack& s : h.loot.cases()[static_cast<size_t>(index)].holds.slots) things += !s.empty();
    for (int i = 0; i < 400; ++i) h.step(true);
    CHECK(static_cast<int>(h.cues.played.size()) == things);
    CHECK(h.heard("item_found") == things); // no core lies in a case
}

TEST_CASE("pack cues: a kind of container has its own sound as soon as there is one, and only the sealed case blips" * needsRecordings()) {
    const auto folder = std::filesystem::temp_directory_path() / "wrackline-test-sounds";
    std::filesystem::create_directories(folder);
    std::filesystem::copy_file(std::string(WL_DATA_DIR) + "/../audio/case_open_1.ogg", folder / "a.ogg", std::filesystem::copy_options::overwrite_existing);
    std::ofstream(folder / "sounds.json") << R"({"sounds": {"case_open": {"files": ["a.ogg"]}, "case_lid": {"files": ["a.ogg"]}, "case_light": {"files": ["a.ogg"]},
        "open_wood": {"files": ["a.ogg"]}, "end_drum": {"files": ["a.ogg"]}, "end_steel": {"files": ["not there.ogg"]}}})";
    SoundBank bank;
    std::string error;
    REQUIRE_MESSAGE(bank.load(folder.string(), &error), error);
    const std::array<std::array<const char*, 3>, 4> want{{{"wood_crate", "open_wood", "case_lid"}, {"steel_drum", "case_open", "end_drum"}, {"stores_box", "case_open", "case_lid"}, {"sealed_case", "case_open", "case_lid"}}};
    for (const auto& [kind, opens, ends] : want) {
        CAPTURE(kind);
        Hands h;
        h.loot.start(1, {{"yard", vec3(0.0f), {{{{-20, 0, -35}, 0.0f}, kind, "tools", 1}}}});
        h.loot.events = {{LootEvent::Type::CaseStarted, vec3(0.0f), 0}, {LootEvent::Type::CaseOpened, vec3(0.0f), 0}};
        h.cues.tell(h.audio, bank, h.loot, 1.0f, false);
        CHECK(h.cues.played == std::vector<std::string>{opens, ends});
        h.cues.played.clear();
        h.cues.update(h.audio, bank, h.loot, vec3(-20, 1, -33), 1.0f, true);
        CHECK(h.heard("case_light") == (kind == std::string(kSealedCase)));
    }
    std::filesystem::remove_all(folder);
}

TEST_CASE("pack cues: a wreck is pried open, and a core in it does not sound like the rest" * needsRecordings()) {
    Hands h;
    const int wreck = h.loot.machineBroke({"drover", "drover1", vec3(0.0f)});
    REQUIRE(wreck > 0);
    int index = -1;
    for (size_t i = 0; i < h.loot.cases().size(); ++i)
        if (!h.loot.cases()[i].machine.empty()) index = static_cast<int>(i);
    REQUIRE(index >= 0);
    h.loot.events = {{LootEvent::Type::CaseStarted, vec3(0.0f), index}, {LootEvent::Type::ItemFound, vec3(0.0f), index, "drover_core"}, {LootEvent::Type::ItemFound, vec3(0.0f), index, "bolts"}};
    h.cues.tell(h.audio, shipped(), h.loot, 1.0f, false);
    CHECK(h.cues.played == std::vector<std::string>{"wreck_open", "core_found", "item_found"});
}

TEST_CASE("pack cues: a shut case nearby blips once for each time you come to it" * needsRecordings()) {
    Hands h;
    h.loot.start(1, {{"yard", vec3(0.0f), {{{{-20, 0, -35}, 0.0f}, kSealedCase, "tools", 1}}}});
    const vec3 at = h.loot.cases()[0].spot.position;
    const auto from = [&](float d) { h.cues.update(h.audio, shipped(), h.loot, at + vec3(0, d, 0), 1.0f, true); }; // straight above it
    from(300.0f);
    CHECK(h.cues.played.empty());
    from(1.0f);
    const int near = h.heard("case_light"); // others may stand close by
    CHECK(near >= 1);
    from(1.0f);
    from(PackCues::kLightHeard + 1.0f);
    from(1.0f);
    CHECK(h.heard("case_light") == near);
    from(300.0f);
    from(1.0f);
    CHECK(h.heard("case_light") == 2 * near);
}

TEST_CASE("pack cues: the pack's page speaks for itself, and without recordings there is silence" * needsRecordings()) {
    Hands h;
    h.loot.events.push_back({LootEvent::Type::Dropped, vec3(0.0f)});
    h.cues.tell(h.audio, shipped(), h.loot, 1.0f, true);
    CHECK(h.cues.played.empty());
    h.cues.tell(h.audio, shipped(), h.loot, 1.0f, false);
    CHECK(h.cues.played == std::vector<std::string>{"item_drop"});
    SoundBank none;
    h.cues.played.clear();
    h.cues.tell(h.audio, none, h.loot, 1.0f, false);
    h.cues.update(h.audio, none, h.loot, vec3(0.0f), 1.0f, true);
    CHECK(h.cues.played.empty());
}

TEST_CASE("pack cues: every place on a gun has a sound for the part that goes there") {
    std::set<std::string> names;
    for (const GunSlot s : {GunSlot::Barrel, GunSlot::Magazine, GunSlot::Sight, GunSlot::Stock}) {
        for (int gun = 0; gun < static_cast<int>(kWeaponCount); ++gun) CHECK_MESSAGE(shipped().find(fitSound(s, gun)), fitSound(s, gun));
        names.insert(fitSound(s, kHalyard));
    }
    CHECK(names.size() == 4);
}

} // namespace wl
