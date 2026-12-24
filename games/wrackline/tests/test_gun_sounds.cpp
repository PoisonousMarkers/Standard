// The player's guns: every shot and every beat of a reload is the gun's own, and the place answers it.
#include "RaidSounds.h"
#include "Recordings.h"
#include "Sounds.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <set>

using namespace wl;

namespace {
SoundBank& shipped() {
    static SoundBank bank;
    static const bool ok = bank.load(std::string(WL_DATA_DIR) + "/../audio");
    REQUIRE(ok);
    return bank;
}

const Sounds& recordings() {
    static Sounds sounds = [] {
        Sounds s;
        s.build();
        s.use(shipped());
        return s;
    }();
    return sounds;
}

// Seconds from the first tenth of the loudest sample to that sample's 70 %.
float rise(const sd::Sound& s) {
    float top = 0.0f;
    for (const float v : s.samples()) top = std::max(top, std::abs(v));
    const auto reaches = [&](float share) {
        return std::find_if(s.samples().begin(), s.samples().end(), [&](float v) { return std::abs(v) >= share * top; });
    };
    return static_cast<float>(reaches(0.7f) - reaches(0.1f)) / static_cast<float>(s.sampleRate());
}
} // namespace

TEST_CASE("gun sounds: twelve shots, none lent, each hard from its first moment" * needsRecordings()) {
    std::set<const void*> first;
    for (int gun = 0; gun < static_cast<int>(kWeaponCount); ++gun) {
        CAPTURE(gun);
        const SoundGroup& shot = recordings().sounds(Fx::MuzzleFlash, gun);
        CHECK(shot.variants.size() >= 8); // a burst does not repeat itself
        first.insert(shot.variants.at(0).get());
        for (const SoundRef& s : shot.variants) CHECK(rise(*s) < 0.003f);
    }
    CHECK(first.size() == kWeaponCount);
}

TEST_CASE("gun sounds: every gun has its own magazine and bolt" * needsRecordings()) {
    for (const Fx beat : {Fx::MagazineFree, Fx::MagazineIn, Fx::BoltHome}) {
        std::set<const void*> first;
        for (int gun = 0; gun < static_cast<int>(kWeaponCount); ++gun) first.insert(recordings().sounds(beat, gun).variants.at(0).get());
        CAPTURE(static_cast<int>(beat));
        CHECK(first.size() == kWeaponCount);
    }
    // These four, and the Halyard, pull the bolt back first.
    std::set<const void*> back;
    for (const int gun : {0, 3, 6, 8, 9}) back.insert(recordings().sounds(Fx::BoltBack, gun).variants.at(0).get());
    CHECK(back.size() == 5);
}

// The scene turns the room it is in into a tail: Tail is Space without the roof, which has no walls to answer.
static_assert(static_cast<int>(Space::Small) - 1 == static_cast<int>(Sounds::Tail::Small));
static_assert(static_cast<int>(Space::Tunnel) - 1 == static_cast<int>(Sounds::Tail::Tunnel));
static_assert(static_cast<int>(Space::Hall) - 1 == static_cast<int>(Sounds::Tail::Hall));
static_assert(static_cast<int>(Space::Hull) - 1 == static_cast<int>(Sounds::Tail::Hull));

TEST_CASE("gun sounds: a shot gets another answer from another place" * needsRecordings()) {
    using Tail = Sounds::Tail;
    std::set<const void*> answers;
    for (const Tail t : {Tail::Open, Tail::Small, Tail::Tunnel, Tail::Hall, Tail::Hull}) {
        CHECK(recordings().tailOf(t).variants.size() >= 4);
        answers.insert(recordings().tailOf(t).variants.at(0).get());
    }
    CHECK(answers.size() == Sounds::kTails);

    Sounds sounds;
    CHECK(sounds.tail().empty()); // nothing read yet
    sounds.build();
    sounds.use(shipped());
    CHECK(&sounds.tail() == &sounds.tailOf(Tail::Open));
    sounds.setTail(Tail::Tunnel);
    CHECK(&sounds.tail() == &sounds.tailOf(Tail::Tunnel));
    sounds.setIndoors(true); // who knows only a roof
    CHECK(&sounds.tail() == &sounds.tailOf(Tail::Hall));
    sounds.setIndoors(false);
    CHECK(&sounds.tail() == &sounds.tailOf(Tail::Open));
}
