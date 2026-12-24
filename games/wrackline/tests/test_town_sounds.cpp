// The sounds of the pages and of the town. Every recording is a steady level of its own here, so what comes
// out of the mixer says which sounds were started, and how often.
#include "HomeScreen.h"
#include "PackScreen.h"
#include "Recordings.h"
#include "StorageScreen.h"
#include "TownFiles.h"
#include "TownSounds.h"
#include <SDL3/SDL_timer.h>
#include <array>
#include <cmath>
#include <filesystem>

using namespace wl;

namespace {

namespace fs = std::filesystem;
constexpr float kDt = 1.0f / 60.0f;
constexpr int kStep = 64; // of 32767, the first sound; each one after it is three times as loud
constexpr u32 kPad = 5;
const char* const kRooms[] = {"amb_town", "amb_workshop", "amb_net_loft", "amb_radio_room", "amb_winch_room"};

struct Folder {
    fs::path dir = fs::temp_directory_path() / ("wl_town_" + std::to_string(SDL_GetTicksNS()));
    Folder() { fs::create_directories(dir); }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
    void text(const std::string& file, const std::string& s) const { std::ofstream(dir / file, std::ios::binary) << s; }
    void wav(const std::string& file, int level) const {
        const u32 rate = 8000, n = rate, bytes = n * 2;
        std::string out;
        const auto put = [&](u32 v, int size) {
            for (int i = 0; i < size; ++i) out += static_cast<char>((v >> (8 * i)) & 0xffu);
        };
        out += "RIFF";
        put(36 + bytes, 4);
        out += "WAVEfmt ";
        put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4), put(2, 2), put(16, 2);
        out += "data";
        put(bytes, 4);
        for (u32 i = 0; i < n; ++i) put(static_cast<u32>(level), 2);
        text(file, out);
    }
};

// Real input through the UI, the page's own update after it, and an offline mixer.
struct Desk {
    Folder folder;
    Audio audio{AudioConfig{.device = false, .sampleRate = 48000}};
    Scene scene;
    Input in;
    float volume = 1.0f;
    std::vector<std::string> names; // up to six that are told apart
    std::function<void()> page;
    float unit = 0.0f;

    explicit Desk(std::vector<std::string> told, bool sounds = true) : names(std::move(told)) {
        std::string list;
        int level = kStep;
        const auto add = [&](const std::string& name, int l, bool loop) {
            folder.wav(name + ".wav", l);
            list += (list.empty() ? "\"" : ",\n\"") + name + "\": {\"files\": [\"" + name + ".wav\"], \"loop\": " + (loop ? "true" : "false") + "}";
        };
        for (const std::string& n : names) add(n, level, false), level *= 3;
        for (const char* n : kRooms) add(n, 0, true);
        if (sounds) folder.text("sounds.json", "{\"sounds\": {" + list + "}}");

        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        scene.ui().setAudio(&audio);
        useUiSounds(scene.ui(), in, volume, folder.dir.string());
        in.onGamepadAdded(kPad);
        in.onMouseMove({960, 5}, {0, 0});
        // How loud one step comes out.
        if (sounds) uiCue(names.front()), unit = level_();
        frame();
        quiet();
    }
    UiContext& ui() { return scene.ui(); }

    float level_() {
        audio.update(kDt);
        std::array<float, 2 * 1024> out{};
        audio.render(out.data(), 1024);
        return out[out.size() - 2];
    }
    void quiet() {
        audio.stopAllSounds();
        for (int i = 0; i < 40; ++i) level_(); // the rests are over too
    }
    // What started since the last call: "ui_move", or "ui_click coins". Twice is there twice.
    std::string heard() {
        REQUIRE(unit > 0.0f);
        int steps = static_cast<int>(std::lround(level_() / unit));
        std::string out;
        for (const std::string& n : names) {
            for (int i = steps % 3; i > 0; --i) out += (out.empty() ? "" : " ") + n;
            steps /= 3;
        }
        quiet();
        return out;
    }

    void frame() {
        ui().update(in, {1920.0f, 1080.0f}, kDt);
        if (page) page();
        in.beginFrame();
        audio.update(kDt);
    }
    void frames(int n) {
        for (int i = 0; i < n; ++i) frame();
    }
    std::string key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frames(2);
        return heard();
    }
    std::string button(GamepadButton b) {
        in.onGamepadButton(kPad, b, true);
        frame();
        in.onGamepadButton(kPad, b, false);
        frames(2);
        return heard();
    }
    std::string mouse(vec2 p) {
        in.onMouseMove(p, p - in.mousePosition() + vec2(0.01f));
        frame();
        return heard();
    }
    std::string click(UiNode* n) {
        REQUIRE(n);
        mouse(n->screenRect().center());
        in.onMouseButton(MouseButton::Left, true);
        frame();
        in.onMouseButton(MouseButton::Left, false);
        frames(2);
        return heard();
    }
};

struct TownDesk : Desk {
    TownFiles files = shippedTown();
    Home home{files.items};
    HomeHoldings holdings{home};
    Town town{files.data, files.items, holdings};
    HomeScreen screen;

    explicit TownDesk(std::vector<std::string> told) : Desk(std::move(told)) {
        town.start(1);
        screen.build(scene, town, {[] {}, [] {}, [] {}});
        page = [this] { screen.update(in, kDt); };
        frame();
    }
    std::string open(const char* name) {
        screen.open(name);
        frames(12);
        return heard();
    }
};

} // namespace

TEST_CASE("Pages: a button clicks, the player's own moves tick, and what the page does by itself is silent") {
    Desk d({"ui_move", "ui_click", "ui_back", "ui_deny"});
    int pressed = 0;
    std::array<UiButton*, 3> b{};
    for (UiButton*& x : b) {
        x = &d.ui().root().add<UiButton>("Button");
        x->setSize(px(300.0f), px(60.0f)).onClick([&] { ++pressed; });
    }
    d.frame();
    CHECK(b[0]->style.clickSound == uiSound("ui_click"));

    SUBCASE("keys and pad") {
        d.ui().setFocusVisible(true);
        d.ui().setFocus(b[0]);
        d.frames(2);
        CHECK(d.heard() == ""); // a page that opens
        CHECK(d.key(SDL_SCANCODE_DOWN) == "ui_move");
        CHECK(d.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) == "ui_move");
        CHECK(d.key(SDL_SCANCODE_DOWN) == ""); // the last one
        CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_click");
        CHECK(d.button(SDL_GAMEPAD_BUTTON_SOUTH) == "ui_click");
        CHECK(pressed == 2);
    }
    SUBCASE("mouse") {
        CHECK(d.mouse(b[1]->screenRect().center()) == "ui_move");
        CHECK(d.mouse(b[1]->screenRect().center() + vec2(3.0f)) == ""); // still on it
        CHECK(d.click(b[1]) == "ui_click");
        // The list slides under a mouse that rests.
        b[0]->setVisible(false);
        d.frames(3);
        CHECK(d.ui().hovered() == b[2]);
        CHECK(d.heard() == "");
    }
    SUBCASE("back") {
        CHECK(d.key(SDL_SCANCODE_ESCAPE) == ""); // nothing had a use for it: it is the game's
        bool shown = true;
        d.ui().root().onBack([&] { return std::exchange(shown, false); });
        CHECK(d.key(SDL_SCANCODE_ESCAPE) == "ui_back");
        CHECK(d.key(SDL_SCANCODE_ESCAPE) == "");
        shown = true;
        CHECK(d.button(SDL_GAMEPAD_BUTTON_EAST) == "ui_back");
    }
    SUBCASE("one sound in a moment, and not one for each time it is asked for") {
        for (int i = 0; i < 20; ++i) uiCue("ui_deny");
        CHECK(d.heard() == "ui_deny");
        uiCue("nobody recorded this");
        CHECK(d.heard() == "");
    }
}

TEST_CASE("Pages: they follow the volume of the game while it changes") {
    Desk d({"ui_move", "ui_click"});
    UiButton& b = d.ui().root().add<UiButton>("Button");
    b.setSize(px(300.0f), px(60.0f)).onClick([] {});
    d.frame();
    d.volume = 0.5f;
    d.frame();
    b.click();
    CHECK(d.level_() == doctest::Approx(1.5f * d.unit).epsilon(0.05)); // the click is three units loud
    d.quiet();
    uiCue("ui_move");
    CHECK(d.level_() == doctest::Approx(0.5f * d.unit).epsilon(0.05));
    d.quiet();
    d.volume = 0.0f;
    d.frame();
    b.click();
    uiCue("ui_move");
    CHECK(d.level_() == doctest::Approx(0.0f));
}

TEST_CASE("Pages: asking twice changes nothing, and buttons from before click too") {
    Desk d({"ui_move", "ui_click"});
    const size_t nodes = d.ui().root().children().size();
    useUiSounds(d.ui(), d.in, d.volume, d.folder.dir.string());
    CHECK(d.ui().root().children().size() == nodes);

    Scene other;
    Input in;
    UiButton& early = other.ui().root().add<UiButton>("Early");
    useUiSounds(other.ui(), in, d.volume, d.folder.dir.string());
    CHECK(early.style.clickSound != nullptr);
}

TEST_CASE("Pages: silent without the recordings or without anybody asking for them") {
    CHECK(uiBank() == nullptr);
    uiCue("ui_click");
    TownSounds rooms;
    Audio audio(AudioConfig{.device = false});
    rooms.load();
    rooms.update(audio, "Trade", false, 1.0f, kDt);
    CHECK(audio.activeVoices() == 0);

    Desk d({"ui_move"}, false);
    REQUIRE(uiBank());
    uiCue("ui_click");
    uiMoved(shippedLoot(), "bolts");
    rooms.load();
    rooms.update(d.audio, "Trade", false, 1.0f, kDt);
    rooms.stop(d.audio);
    CHECK(d.audio.activeVoices() == 0);
}

TEST_CASE("Moving a thing sounds like what it is") {
    Desk d({"item_metal", "item_soft", "gun_mod_fit"});
    const LootData data = shippedLoot();
    const auto sound = [&](const char* item, bool fitted = false) {
        uiMoved(data, item, fitted);
        return d.heard();
    };
    for (const char* item : {"bolts", "wheel_motor", "power_cell", "halyard", "halyard_round", "halyard_barrel_long"}) CHECK_MESSAGE(sound(item) == "item_metal", item);
    for (const char* item : {"medicine", "weapon_drawing", "ledger_page", "bandage", "quiet_boots"}) CHECK_MESSAGE(sound(item) == "item_soft", item);
    CHECK(sound("halyard_barrel_long", true) == "gun_mod_fit");
    CHECK(sound("") == "item_soft");
}

TEST_CASE("The town: opening is silent, a page turns with one click, and closing goes back") {
    TownDesk d({"ui_move", "ui_click", "ui_back", "ui_deny", "coins"});
    CHECK(d.open("Trade") == "");
    CHECK(d.key(SDL_SCANCODE_W) == "ui_click");
    CHECK(d.screen.page() == "Contracts");
    CHECK(d.key(SDL_SCANCODE_Q) == "ui_click");
    CHECK(d.key(SDL_SCANCODE_DOWN) == "ui_move");
    CHECK_FALSE(d.screen.goingOut());
    CHECK(d.key(SDL_SCANCODE_G) == "ui_move");
    CHECK(d.screen.goingOut());
    CHECK(d.key(SDL_SCANCODE_ESCAPE) == "ui_back"); // to the page
    CHECK_FALSE(d.screen.goingOut());
    CHECK(d.key(SDL_SCANCODE_ESCAPE) == "ui_back"); // and out of it
    CHECK_FALSE(d.screen.visible());
}

TEST_CASE("The town: coins for a deal, and a dull no for one that can't be") {
    TownDesk d({"ui_move", "ui_click", "ui_back", "ui_deny", "coins"});
    d.open("Trade");
    UiNode* deal = d.ui().find("home_deal");
    REQUIRE(deal);
    d.key(SDL_SCANCODE_RETURN); // to how many
    REQUIRE(d.ui().focused() == deal);
    const i64 before = d.town.money();
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_click coins");
    CHECK(d.town.money() < before);

    d.town.earn(-d.town.money());
    d.frames(2);
    if (d.ui().focused() != deal) d.key(SDL_SCANCODE_RETURN);
    REQUIRE(d.ui().focused() == deal);
    d.heard();
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_deny");
    CHECK(d.key(SDL_SCANCODE_RIGHT) == "ui_deny"); // not one more either
    CHECK(d.town.money() == 0);
}

TEST_CASE("The town: a new level, something built and a contract each have their sound") {
    TownDesk d({"ui_click", "workshop_upgrade", "craft_done", "ledger_page", "ui_deny"});
    const auto give = [&](const Bill& bill) {
        for (const Amount& a : bill) d.home.add(a.item, a.count);
    };
    d.town.earn(10000);
    d.open("Workshops");
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_deny"); // nothing to build it with
    const std::string first = d.files.data.workshops.front().id;
    const int level = d.town.level(first);
    give(d.town.next(first)->cost);
    d.frames(2);
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_click workshop_upgrade");
    CHECK(d.town.level(first) == level + 1);

    d.open("Contracts");
    const Contract* c = d.files.data.contract(d.town.contracts().front());
    REQUIRE(c);
    give(c->wants);
    d.frames(2);
    std::string got = d.key(SDL_SCANCODE_RETURN);
    if (d.ui().find("home_dialog")->visible()) got = d.click(d.ui().find("home_yes")); // it uses up a drawing
    CHECK(got == "ui_click ledger_page");
    CHECK(d.town.contractsDone() == 1);

    d.open("Build");
    const Recipe* could = nullptr;
    for (const Recipe& r : d.files.data.recipes)
        if (!could && d.town.knows(r) && d.town.level(r.workshop) >= r.level) could = &r;
    REQUIRE(could);
    give(could->cost);
    d.frames(2);
    bool built = false;
    for (int i = 0; i < 80 && !built; ++i) { // down the list to one that can be made
        d.key(SDL_SCANCODE_RETURN);
        if (d.ui().focused() == d.ui().find("home_build")) {
            built = d.key(SDL_SCANCODE_RETURN) == "ui_click craft_done";
            if (!built) d.key(SDL_SCANCODE_ESCAPE);
        }
        if (!built) d.key(SDL_SCANCODE_DOWN);
    }
    CHECK(built);
}

TEST_CASE("The storage: things sound as they are put down, and what is refused says no") {
    Desk d({"ui_move", "ui_click", "ui_deny", "item_metal", "item_soft", "gun_mod_fit"});
    const LootData data = shippedLoot();
    const Tuning tuning;
    Home home(data);
    home.add("halyard", 1);
    StorageScreen screen;
    screen.build(d.scene, home, tuning);
    d.page = [&] { screen.update(d.in, kDt); };
    screen.open();
    d.frames(3);
    CHECK(d.heard() == "");
    CHECK(d.key(SDL_SCANCODE_R) == "ui_deny"); // only its standard parts
    CHECK(d.key(SDL_SCANCODE_E) == "item_metal"); // to its place
    REQUIRE(home.pack.kit.slots[Pack::kGuns].item == "halyard");

    home.add("halyard_barrel_long", 1);
    d.frames(2);
    CHECK(d.key(SDL_SCANCODE_E) == "gun_mod_fit"); // it goes onto the gun
    REQUIRE(home.pack.kit.slots[Pack::kGuns].mods.size() == 1);

    home.add("medicine", 2);
    d.frames(2);
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_click"); // into the hand
    CHECK(d.key(SDL_SCANCODE_E) == "item_soft");
    CHECK(d.key(SDL_SCANCODE_2) == "ui_click"); // another shelf
    CHECK(d.key(SDL_SCANCODE_2) == "");
    CHECK(d.click(d.ui().find("storage_put_away")) == "ui_click item_soft");
}

TEST_CASE("The pack in a raid: it opens and shuts, and things go in and out of it") {
    Desk d({"ui_back", "pack_open", "pack_close", "item_metal", "item_drop", "ui_click"});
    const LootData data = shippedLoot();
    Art art;
    Loot loot(d.scene.world(), d.scene.physics(), art, data);
    Stack bolts{"bolts", 5};
    loot.pack.bag.add(data, bolts);
    PackScreen screen;
    screen.build(d.scene, loot, [] {});
    LootInput body;
    body.eye = vec3(0, 1.6f, 0);
    d.page = [&] {
        loot.step(body, kDt);
        screen.update(d.in, {loot.carried(), 1.0f}, kDt);
    };
    screen.open();
    CHECK(d.heard() == "pack_open");
    d.frames(3);
    CHECK(d.key(SDL_SCANCODE_RETURN) == "ui_click"); // into the hand
    CHECK(d.key(SDL_SCANCODE_E) == "item_metal");    // to the pouch or its place
    CHECK(d.key(SDL_SCANCODE_ESCAPE) == "pack_close"); // one sound, not two
    CHECK_FALSE(screen.visible());

    const int bag = loot.leaveBag("Your pack", Spot{vec3(0, 0, -1.0f), 0.0f}, {Stack{"wiring", 3}});
    d.frame();
    screen.open(bag);
    d.frames(3);
    CHECK(d.heard() == ""); // a case has a sound of its own
    CHECK(d.key(SDL_SCANCODE_E) == "item_metal");
    screen.close();
    CHECK(d.heard() == "ui_back");
}

TEST_CASE("The rooms of the town: each page has one, and leafing through them starts none") {
    CHECK(std::string(TownSounds::roomFor("Storage")) == "amb_net_loft");
    CHECK(std::string(TownSounds::roomFor("Trade")) == "amb_town");
    CHECK(std::string(TownSounds::roomFor("Contracts")) == "amb_radio_room");
    CHECK(std::string(TownSounds::roomFor("Workshops")) == "amb_workshop");
    CHECK(std::string(TownSounds::roomFor("Build")) == "amb_workshop");
    CHECK(std::string(TownSounds::roomFor("Build", true)) == "amb_winch_room");
    CHECK(std::string(TownSounds::roomFor("")) == "amb_winch_room");
    CHECK(std::string(TownSounds::roomFor("A page still to come")) == "amb_town");

    Desk d({"ledger_page"});
    TownSounds rooms;
    rooms.load();
    const auto stay = [&](const char* page, float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            rooms.update(d.audio, page, false, d.volume, kDt);
            d.audio.update(kDt);
        }
    };
    stay("Storage", 0.05f);
    CHECK(rooms.room() == "amb_net_loft"); // the first at once
    CHECK(d.audio.activeVoices() == 1);
    stay("Trade", 0.1f);
    stay("Workshops", 0.1f);
    CHECK(rooms.room() == "amb_net_loft");
    CHECK(d.audio.activeVoices() == 1);
    stay("Workshops", 0.5f);
    CHECK(rooms.room() == "amb_workshop");
    CHECK(d.audio.activeVoices() == 2); // one goes while the other comes
    CHECK_FALSE(d.audio.musicPlaying());
    stay("Build", 3.0f);
    CHECK(rooms.room() == "amb_workshop"); // the same room goes on
    CHECK(d.audio.activeVoices() == 1);

    stay("Contracts", 0.05f);
    CHECK(d.heard() == "ledger_page");
    rooms.stop(d.audio);
    for (int i = 0; i < 60; ++i) d.audio.update(kDt);
    CHECK(d.audio.activeVoices() == 0);
}

TEST_CASE("The rooms of the town: now and then a door or a small machine, never in a crowd") {
    Desk d({"ledger_page", "town_door", "room_wakes"});
    TownSounds rooms;
    rooms.load();
    CHECK(std::string(TownSounds::detailFor("amb_town")) == "town_door");
    CHECK(std::string(TownSounds::detailFor("amb_workshop")) == "room_wakes");
    CHECK(TownSounds::detailFor("amb_radio_room") == nullptr);
    int doors = 0;
    size_t was = 0;
    for (float t = 0.0f; t < 120.0f; t += kDt) {
        rooms.update(d.audio, "Trade", false, d.volume, kDt);
        const size_t now = d.audio.activeVoices();
        CHECK(now <= 2);
        doors += now > was && was > 0;
        was = now;
        d.level_(); // what is not rendered never ends
    }
    CHECK(doors >= 3);
    CHECK(doors <= 10);
}

TEST_CASE("The rooms of the town: silent at volume 0, and they come back with it") {
    Desk d({"ledger_page"});
    TownSounds rooms;
    rooms.load();
    rooms.update(d.audio, "Trade", false, 0.0f, kDt);
    CHECK(d.audio.activeVoices() == 0);
    rooms.update(d.audio, "Trade", false, 0.5f, kDt);
    CHECK(d.audio.activeVoices() == 1);
}

TEST_CASE("The shipped recordings have every sound the pages and the town ask for" * needsRecordings()) {
    SoundBank bank;
    std::string error;
    REQUIRE_MESSAGE(bank.load(WL_DATA_DIR "/../audio", &error), error);
    for (const char* n : {"ui_move", "ui_click", "ui_back", "ui_deny", "item_metal", "item_soft", "item_drop", "pack_open", "pack_close", "gun_mod_fit", "coins", "craft_done", "workshop_upgrade", "ledger_page"}) {
        const SoundSpec* s = bank.find(n);
        REQUIRE_MESSAGE(s, n);
        CHECK_FALSE_MESSAGE(s->loop, n);
        CHECK_FALSE_MESSAGE(bank.group(n).empty(), n);
    }
    for (const char* n : kRooms) {
        const SoundSpec* s = bank.find(n);
        REQUIRE_MESSAGE(s, n);
        CHECK_MESSAGE(s->loop, n);
        CHECK_FALSE_MESSAGE(bank.group(n).empty(), n);
    }
}
