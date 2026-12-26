// The storage on the screen, driven the way the application does it: real input state goes through the
// scene's UI first, then through the screen. Nothing is drawn on a device.
#include "LootFiles.h"
#include "StorageScreen.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <random>

using namespace wl;

namespace {

constexpr u32 kPad = 5;

struct Bench {
    Scene scene;
    LootData data = shippedLoot();
    Tuning tuning;
    Home home{data};
    StorageScreen screen;
    Input in;
    vec2 size{1920.0f, 1080.0f};
    int closed = 0, changed = 0;
    bool left = false;

    explicit Bench(UiNode* parent = nullptr) {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../"); // the sheet reads gun_mods.json
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        screen.build(scene, home, tuning, parent);
        screen.closed = [this] { ++closed; };
        screen.changed = [this] { ++changed; };
        screen.left = [this] { return left; };
        in.onGamepadAdded(kPad);
        in.onMouseMove({960, 5}, {0, 0});
    }
    UiContext& ui() { return scene.ui(); }
    void frame() {
        ui().update(in, size, 1.0f / 60.0f);
        screen.update(in, 1.0f / 60.0f);
        in.beginFrame();
    }
    void open() {
        screen.open();
        frame();
        frame();
    }
    void key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame();
    }
    void button(GamepadButton b) {
        in.onGamepadButton(kPad, b, true);
        frame();
        in.onGamepadButton(kPad, b, false);
        frame();
    }
    void mouse(vec2 p) {
        in.onMouseMove(p, p - in.mousePosition() + vec2(0.01f));
        frame();
    }
    void click(vec2 p, MouseButton b = MouseButton::Left) {
        mouse(p);
        in.onMouseButton(b, true);
        frame();
        in.onMouseButton(b, false);
        frame();
    }
    void grab(vec2 from, vec2 to) {
        mouse(from);
        in.onMouseButton(MouseButton::Left, true);
        frame();
        mouse(glm::mix(from, to, 0.5f));
        mouse(to);
    }
    void drag(vec2 from, vec2 to) {
        grab(from, to);
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }

    void walk(UiNode& n, const std::function<void(UiNode&)>& f) {
        if (!n.visible()) return;
        f(n);
        for (const auto& c : n.children()) walk(*c, f);
    }
    // The slots on the screen, in order: the storage's (with a free one last), the kit's, the pack's, the pouch's.
    std::vector<UiNode*> slots() {
        std::vector<UiNode*> out;
        walk(ui().root(), [&](UiNode& n) {
            if (std::string(n.typeName()) == "storage_slot") out.push_back(&n);
        });
        return out;
    }
    static constexpr size_t kShownKit = Pack::kKitSlots - 1; // no tools in the shipped catalog
    size_t shown() { return slots().size() - kShownKit - home.pack.bag.slots.size() - home.pack.pouch.slots.size(); }
    // For the storage, the place in the list as it is shown.
    UiNode* node(const Slot& s) {
        const auto all = slots();
        size_t at = static_cast<size_t>(s.index);
        if (s.where != Where::Storage) at += shown();
        if (s.where == Where::Pack || s.where == Where::Pouch) at += kShownKit;
        if (s.where == Where::Kit && s.index > Pack::kTool) --at;
        if (s.where == Where::Pouch) at += home.pack.bag.slots.size();
        REQUIRE(at < all.size());
        return all[at];
    }
    // What a slot on the screen says it holds.
    std::string says(const Slot& s) { return node(s)->children()[0]->text(); }
    vec2 at(const Slot& s) { return node(s)->screenRect().center(); }
    vec2 at(const char* id) {
        UiNode* n = ui().find(id);
        REQUIRE(n);
        return n->screenRect().center();
    }
    void focus(const Slot& s) {
        ui().setFocus(node(s));
        ui().setFocusVisible(true);
    }
    void press(const char* id) {
        ui().setFocus(ui().find(id));
        ui().setFocusVisible(true);
        key(SDL_SCANCODE_RETURN);
    }
    // How many there are of what the card shows.
    std::string counts() {
        std::string all;
        const std::function<void(const UiNode&)> look = [&](const UiNode& n) {
            if (!n.visible()) return;
            if (n.children().size() == 2 && (n.children()[0]->text() == "In the storage" || n.children()[0]->text() == "With you")) all += (all.empty() ? "" : ", ") + n.children()[0]->text() + " " + n.children()[1]->text();
            for (const auto& c : n.children()) look(*c);
        };
        look(scene.ui().root());
        return all;
    }
    bool reads(const std::string& t) {
        bool found = false;
        walk(ui().root(), [&](UiNode& n) { found |= (dynamic_cast<UiLabel*>(&n) || std::string(n.typeName()) == "key_hints" || std::string(n.typeName()) == "in_hand") && n.text().find(t) != std::string::npos; });
        return found;
    }
    Stack kit(int i) { return home.pack.kit.slots[static_cast<size_t>(i)]; }
    Stack bag(int i) { return home.pack.bag.slots[static_cast<size_t>(i)]; }
    // All that is yours, parts and rounds in guns too. Not the free kit's.
    std::map<std::string, int> owned() {
        std::map<std::string, int> n;
        Things all = home.pack.all();
        for (const Stack& s : home.storage.slots) all.push_back({{}, s});
        for (const Thing& t : all) {
            if (t.stack.empty()) continue;
            n[t.stack.item] += t.stack.count - t.stack.free;
            for (const std::string& m : t.stack.mods) ++n[m];
            if (t.stack.rounds > 0) n[data.ammoFor(t.stack.item)->id] += t.stack.rounds;
        }
        std::erase_if(n, [](const auto& e) { return e.second == 0; });
        return n;
    }
};

const Slot kFirst{Where::Storage, 0}, kGun{Where::Kit, 0}, kSecondGun{Where::Kit, 1}, kBag{Where::Pack, 0}, kPouch{Where::Pouch, 0};

} // namespace

TEST_CASE("storage screen: only show the tool slot when there are tools") {
    Bench b;
    b.open();
    const auto visible = b.slots().size();
    CHECK(b.shown() == 1); // empty storage and one free place
    wl::ItemDef radio;
    radio.id = "radio";
    radio.kind = ItemKind::Tool;
    b.data.items.push_back(radio);
    b.frame();
    CHECK(b.slots().size() == visible + 1);
}

TEST_CASE("storage screen: opens with the focus on the first thing, and closes") {
    Bench b;
    CHECK_FALSE(b.screen.visible());
    b.home.add("bolts", 6);
    b.open();
    CHECK(b.screen.visible());
    CHECK(b.shown() == 2); // and the free slot
    CHECK(b.ui().focused() == b.node(kFirst));
    CHECK(b.says(kFirst) == "Bolts");
    CHECK(b.reads("1 stack"));
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("Bolts x6"));
    b.key(SDL_SCANCODE_ESCAPE); // back where it was
    CHECK_FALSE(b.reads("Bolts x6"));
    CHECK(b.screen.visible());
    SUBCASE("Esc") { b.key(SDL_SCANCODE_ESCAPE); }
    SUBCASE("Tab") { b.key(SDL_SCANCODE_TAB); }
    SUBCASE("B") { b.button(SDL_GAMEPAD_BUTTON_EAST); }
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
    CHECK(b.changed == 0);
    CHECK(b.ui().focused() == nullptr);
    CHECK(b.home.count("bolts") == 6);
}

TEST_CASE("storage screen: the keys that opened it have to come up first") {
    Bench b;
    b.home.add("bolts", 6);
    b.in.onKey(SDL_SCANCODE_TAB, true);
    b.in.onKey(SDL_SCANCODE_E, true);
    b.ui().update(b.in, b.size, 0.016f);
    b.screen.open();
    b.screen.update(b.in, 0.016f);
    b.in.beginFrame();
    b.frame();
    CHECK(b.screen.visible());
    CHECK(b.home.count("bolts") == 6);
    b.in.onKey(SDL_SCANCODE_TAB, false);
    b.in.onKey(SDL_SCANCODE_E, false);
    b.frame();
    b.key(SDL_SCANCODE_E);
    CHECK(b.home.count("bolts") == 0);
    CHECK(b.home.pack.count("bolts") > 0);
}

TEST_CASE("storage screen: shelves and orders") {
    Bench b;
    b.home.add("bolts", 3);
    b.home.add("medicine", 1);
    b.home.add("halyard", 1);
    b.home.add("weapon_drawing", 1);
    b.home.add("shell_plate", 1);
    b.open();
    CHECK(b.shown() == 6);
    CHECK(b.says(kFirst) == "Halyard rifle"); // guns come first
    b.key(SDL_SCANCODE_2);
    CHECK(b.shown() == 2);
    CHECK(b.says(kFirst) == "Halyard rifle");
    b.key(SDL_SCANCODE_3); // gear: none
    CHECK(b.shown() == 1);
    CHECK(b.says(kFirst) == "Nothing here");
    CHECK(b.ui().focused() == b.node(kFirst));
    b.button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); // salvage
    CHECK(b.shown() == 3);
    b.click(b.at("storage_shelf_4")); // goods
    CHECK(b.shown() == 2);
    CHECK(b.says(kFirst) == "Medicine");
    b.key(SDL_SCANCODE_6);
    CHECK(b.says(kFirst) == "Weapon drawing");
    b.button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); // round to all
    CHECK(b.shown() == 6);

    CHECK(b.ui().find("storage_order")->text() == "Sorted by kind");
    b.press("storage_order");
    CHECK(b.ui().find("storage_order")->text() == "Sorted by name");
    CHECK(b.says(kFirst) == "Bolts");
    b.press("storage_order"); // weight: a shell plate and the rifle are 4 kg each
    CHECK((b.says(kFirst) == "Halyard rifle" || b.says(kFirst) == "Shell plate"));
    CHECK(b.says({Where::Storage, 4}) == "Weapon drawing");
    b.press("storage_order");
    CHECK(b.says(kFirst) == "Bolts");
    CHECK(b.changed == 0);        // only looked at
    CHECK(b.home.storage.slots[0].item == "bolts");
    b.home.storage.slots.push_back({"bolts", 1});
    b.press("storage_tidy");
    CHECK(b.home.storage.slots[0].count == 4);
    CHECK(b.changed == 1);
}

TEST_CASE("storage screen: cores are on the salvage shelf, before power, and say which robot has them") {
    Bench b;
    for (const char* item : {"bolts", "power_cell", "gun_coil", "drover_core"}) b.home.add(item, 1);
    b.open();
    b.key(SDL_SCANCODE_4);
    CHECK(b.shown() == 5);
    CHECK(b.says(kFirst) == "Drover core");
    CHECK(b.says({Where::Storage, 1}) == "Power cell");
    b.focus(kFirst);
    b.frame();
    CHECK(b.reads("Only from the wreck of a Drover."));
}

TEST_CASE("storage screen: keyboard, pick and put, and E both ways") {
    Bench b;
    b.home.add("halyard", 1);
    b.home.add("bolts", 6);
    b.open();
    b.key(SDL_SCANCODE_RETURN);
    b.focus(kGun);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.kit(0).item == "halyard");
    CHECK(b.home.count("halyard") == 0);
    CHECK(b.changed == 1);
    CHECK(b.says(kFirst) == "Bolts");

    // A refusal says why, and the thing stays in the hand.
    b.focus(kFirst);
    b.key(SDL_SCANCODE_RETURN);
    b.focus(kSecondGun);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("put back"));
    CHECK(b.home.count("bolts") == 6);
    CHECK(b.changed == 1);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK(b.screen.visible());

    b.focus(kFirst);
    b.key(SDL_SCANCODE_E);
    CHECK(b.home.count("bolts") + b.home.pack.count("bolts") == 6);
    CHECK(b.home.pack.count("bolts") > 0);
    b.focus(kGun);
    b.key(SDL_SCANCODE_E);
    CHECK(b.kit(0).empty());
    CHECK(b.home.count("halyard") == 1);

    // Onto the free slot at the end of the list: into the storage. On a shelf that doesn't show it, it says so.
    b.key(SDL_SCANCODE_2);
    const int slot = b.bag(0).empty() ? 1 : 0;
    b.focus({Where::Pack, slot});
    b.key(SDL_SCANCODE_RETURN);
    b.focus({Where::Storage, static_cast<int>(b.shown()) - 1});
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.home.count("bolts") == 6);
    CHECK(b.reads("In the storage: Bolts"));
    for (int i = 0; i < 250; ++i) b.frame();
    CHECK_FALSE(b.reads("In the storage: Bolts"));
}

TEST_CASE("storage screen: half, with the key, the pad and the right button") {
    Bench b;
    b.home.add("bolts", 8);
    b.open();
    SUBCASE("F") { b.key(SDL_SCANCODE_F); }
    SUBCASE("X") { b.button(SDL_GAMEPAD_BUTTON_WEST); }
    SUBCASE("right button") { b.click(b.at(kFirst), MouseButton::Right); }
    CHECK(b.reads("Bolts x4"));
    b.focus(kFirst);
    b.key(SDL_SCANCODE_F);
    CHECK(b.reads("Bolts x2"));
    b.home.pack.worn = true;
    b.focus(kBag);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.bag(0) == Stack{"bolts", 2});
    CHECK(b.home.count("bolts") == 6);
}

TEST_CASE("storage screen: a whole visit with the pad") {
    Bench b;
    b.home.add("halyard", 1);
    b.home.add("halyard_sight_open", 1);
    b.home.add("small_pack", 1);
    b.home.add("halyard_round", 90);
    b.open();
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); // the rifle
    CHECK(b.kit(0).item == "halyard");
    CHECK(b.says(kFirst) == "Open sight 2");
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); // onto it
    CHECK(b.kit(0).mods == std::vector<std::string>{"halyard_sight_open"});
    CHECK(b.reads("Fitted: Open sight 2"));
    b.focus({Where::Storage, static_cast<int>(b.shown()) - 2});
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    CHECK(b.kit(Pack::kPack).item == "small_pack");
    CHECK(b.home.pack.bag.slots.size() == 12);
    b.focus(kFirst);
    b.button(SDL_GAMEPAD_BUTTON_SOUTH);
    b.focus(kBag);
    b.button(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(b.bag(0).item == "halyard_round");
    CHECK(b.home.pack.count("halyard_round") + b.home.count("halyard_round") == 90);
    b.focus(kGun);
    b.button(SDL_GAMEPAD_BUTTON_NORTH); // parts off
    CHECK(b.kit(0).mods.empty());
    CHECK(b.home.count("halyard_sight_open") == 1);
    b.button(SDL_GAMEPAD_BUTTON_NORTH);
    CHECK(b.reads("It has only its standard parts"));
    b.focus(kBag);
    b.button(SDL_GAMEPAD_BUTTON_NORTH);
    CHECK(b.reads("Only guns have parts to take off"));
}

TEST_CASE("storage screen: mouse") {
    Bench b;
    b.home.add("halyard", 1);
    b.home.add("halyard_sight_open", 1);
    b.home.add("bolts", 6);
    b.open();
    SUBCASE("click and click") {
        b.click(b.at(kFirst));
        b.click(b.at(kGun));
        CHECK(b.kit(0).item == "halyard");
        b.click(b.at(kGun));
        const UiRect list = b.node(kFirst)->parent()->parent()->screenRect();
        b.click({list.center().x, list.max().y - 20.0f}); // somewhere on the storage
        CHECK(b.kit(0).empty());
        CHECK(b.home.count("halyard") == 1);
    }
    SUBCASE("drag to a slot, and a part onto a gun in the storage") {
        b.drag(b.at({Where::Storage, 1}), b.at(kFirst));
        CHECK(b.home.storage.slots[0].mods.size() == 1);
        b.drag(b.at(kFirst), b.at(kGun));
        CHECK(b.kit(0).mods.size() == 1);
        b.drag(b.at(kGun), b.at("storage_shelf_0")); // anywhere on the left
        CHECK(b.kit(0).empty());
    }
    SUBCASE("let go between the slots of the kit or the pack") {
        b.drag(b.at(kFirst), b.at("storage_free_kit"));
        CHECK(b.kit(0).item == "halyard");
        CHECK_FALSE(b.home.hasFreeKit());
        b.drag(b.at(kGun), b.at(kPouch) + vec2(400.0f, 0.0f));
        CHECK(b.bag(0).item == "halyard");
    }
    SUBCASE("let go beside everything: back where it was") {
        b.drag(b.at(kFirst), {5, 500});
        CHECK(b.home.count("halyard") == 1);
        CHECK_FALSE(b.reads("put back"));
        CHECK(b.changed == 0);
    }
    SUBCASE("leaving the window in the middle of a drag: back where it was") {
        b.grab(b.at(kFirst), b.at(kGun));
        CHECK(b.reads("put back"));
        b.left = true;
        b.in.onMouseButton(MouseButton::Left, false);
        b.frame();
        CHECK(b.home.count("halyard") == 1);
        CHECK(b.kit(0).empty());
        CHECK_FALSE(b.reads("put back"));
    }
    SUBCASE("closed in the middle of a drag") {
        b.grab(b.at(kFirst), b.at(kGun));
        b.screen.close();
        b.in.onMouseButton(MouseButton::Left, false);
        b.frame();
        CHECK(b.home.count("halyard") == 1);
        CHECK(b.closed == 0);
    }
}

TEST_CASE("storage screen: Pack ammo draws only matching rounds from storage") {
    Bench b;
    b.home.add("halyard_round", 140);
    b.home.add("bodkin_round", 20);
    b.home.add("scupper_round", 24);
    b.open();
    b.press("storage_pack_ammo");
    CHECK(b.changed == 0);
    CHECK(b.reads("Equip a gun first"));
    b.press("storage_free_kit");
    const auto before = b.owned();
    const int rifles = b.home.pack.count("halyard_round");
    const int pistols = b.home.pack.count("bodkin_round");
    b.click(b.at("storage_pack_ammo"));
    CHECK(b.home.pack.count("halyard_round") == rifles + 120);
    CHECK(b.home.pack.count("bodkin_round") == pistols + 20);
    CHECK(b.home.pack.count("scupper_round") == 0);
    CHECK(b.owned() == before);
    b.press("storage_pack_ammo");
    CHECK(b.home.pack.count("halyard_round") == rifles + 140);
    const int changes = b.changed;
    b.press("storage_pack_ammo");
    CHECK(b.changed == changes);
    CHECK(b.reads("No matching ammo in storage"));
    b.press("storage_put_away");
    CHECK(b.owned() == before);
}

TEST_CASE("storage screen: Pack ammo shares a calibre and respects full pockets") {
    Bench b;
    for (const char* gun : {"gaff", "halyard"}) {
        b.home.add(gun, 1);
        b.home.packUp(gun, 1);
    }
    b.home.add("halyard_round", 600);
    const auto before = b.owned();
    b.open();
    b.press("storage_pack_ammo");
    CHECK(b.home.pack.count("halyard_round") == 120);
    for (int i = 0; i < 4; ++i) b.press("storage_pack_ammo");
    CHECK(b.home.pack.count("halyard_round") == 480);
    CHECK(b.reads("No room for ammo"));
    CHECK(b.owned() == before);
}

TEST_CASE("storage screen: free kit, the same again, and all away") {
    Bench b;
    b.home.add("scupper", 1);
    b.home.add("bolts", 5);
    b.open();
    CHECK_FALSE(b.ui().find("storage_same_again")->enabled());
    b.click(b.at("storage_same_again"));
    CHECK(b.changed == 0);
    b.press("storage_free_kit");
    CHECK(b.home.hasFreeKit());
    CHECK(b.kit(0).item == "gaff");
    CHECK(b.kit(1).item == "bodkin");
    CHECK(b.reads("Free"));
    b.focus(kGun);
    b.key(SDL_SCANCODE_E);
    CHECK(b.reads("Handed back: it is the free kit's"));
    CHECK(b.home.count("bodkin") == 0);
    b.press("storage_put_away");
    CHECK(b.home.pack.empty());

    b.focus(kFirst);
    b.key(SDL_SCANCODE_E);
    REQUIRE(b.kit(0).item == "scupper");
    Pack out = b.home.setOut();
    REQUIRE(b.home.comeBack(b.home.raid(), out.takeHome(Keep::All)));
    b.frame();
    b.press("storage_put_away");
    CHECK(b.home.count("scupper") == 1);
    b.click(b.at("storage_same_again"));
    CHECK(b.kit(0).item == "scupper");
    CHECK(b.reads("The same as last time"));
}

TEST_CASE("storage screen: the parts of a gun, in the place of the pack") {
    Bench b;
    b.home.pack.kit.slots[Pack::kGuns] = {"halyard", 1};
    b.home.add("halyard_barrel_long", 1);
    b.home.add("halyard_sight_open_1", 1);
    b.home.add("longshore", 1);
    b.home.pack.bag.add(b.data, "halyard_barrel_brake", 1);
    b.open();
    const auto tile = [&](const std::string& id) {
        UiNode* n = b.ui().root().find("sheet/" + id);
        return n && n->visible() ? n : nullptr;
    };
    const auto mods = [&] { return b.home.pack.kit.slots[Pack::kGuns].mods; };
    b.screen.openParts({Where::Kit, Pack::kGuns});
    b.frame();
    b.frame();
    REQUIRE(tile("place/barrel"));
    REQUIRE(tile("part/halyard_barrel_long"));
    REQUIRE(tile("part/halyard_barrel_brake")); // out of the pack too
    b.changed = 0;
    b.click(tile("part/halyard_barrel_long")->screenRect().center());
    CHECK(mods() == std::vector<std::string>{"halyard_barrel_long"});
    CHECK(b.home.storage.count("halyard_barrel_long") == 0);
    CHECK(b.changed == 1);
    // The next one goes on, and the first is back where that one was.
    b.click(tile("part/halyard_barrel_brake")->screenRect().center());
    CHECK(mods() == std::vector<std::string>{"halyard_barrel_brake"});
    CHECK(b.home.storage.count("halyard_barrel_long") + b.home.pack.count("halyard_barrel_long") == 1);
    b.click(tile("part/standard")->screenRect().center());
    CHECK(mods().empty());
    CHECK(b.home.storage.count("halyard_barrel_brake") == 1);
    b.click(tile("place/sight")->screenRect().center());
    b.click(tile("part/halyard_sight_open_1")->screenRect().center());
    CHECK(mods() == std::vector<std::string>{"halyard_sight_open_1"});
    b.click(tile("place/sight")->screenRect().center(), MouseButton::Right);
    CHECK(mods().empty());
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(tile("place/barrel")->parent()->parent()->visible());
    CHECK(b.screen.visible());
    // A gun that lies in the storage as well.
    const auto& all = b.home.storage.slots;
    const auto at = std::find_if(all.begin(), all.end(), [](const Stack& s) { return s.item == "longshore"; });
    REQUIRE(at != all.end());
    const int slot = static_cast<int>(at - all.begin());
    b.screen.openParts({Where::Storage, slot});
    b.frame();
    b.frame();
    REQUIRE(tile("part/halyard_barrel_long"));
    b.click(tile("part/halyard_barrel_long")->screenRect().center());
    const auto shore = std::find_if(all.begin(), all.end(), [](const Stack& s) { return s.item == "longshore"; });
    CHECK(shore->mods == std::vector<std::string>{"halyard_barrel_long"});
}

TEST_CASE("storage screen: holds things against what you take along") {
    Bench b;
    b.home.add("halyard", 1);
    b.home.add("scupper", 1);
    b.home.add("halyard_sight_open", 1);
    b.home.add("halyard_sight_magnified", 1);
    b.home.add("bandage", 7);
    b.open();
    CHECK(b.reads("Magazine"));
    CHECK_FALSE(b.reads("Beside your")); // nothing to compare with yet
    b.key(SDL_SCANCODE_E);            // the first gun
    const std::string mine = b.kit(0).item;
    b.focus(kFirst);
    b.frame();
    CHECK(b.reads(mine == "halyard" ? "Beside your Halyard rifle" : "Beside your Scupper"));
    CHECK(b.reads("28")); // the Halyard's magazine
    CHECK(b.counts() == "In the storage 1, With you 0");
    b.focus(kGun); // not against itself
    b.frame();
    CHECK_FALSE(b.reads("Beside your"));
    CHECK(b.counts() == "In the storage 0, With you 1");

    b.key(SDL_SCANCODE_3);
    b.focus(kFirst);
    b.frame();
    CHECK(b.counts() == "In the storage 7, With you 0");
    CHECK(b.reads("40 health"));

    // A part against the one it would replace.
    b.home.pack.kit.slots[0] = {"halyard", 1, 0, 0, {"halyard_sight_open"}, 0};
    b.key(SDL_SCANCODE_1);
    for (int i = 0; i < static_cast<int>(b.shown()); ++i)
        if (b.says({Where::Storage, i}).starts_with("Magnified")) b.focus({Where::Storage, i});
    b.frame();
    CHECK(b.reads("Fits the Halyard, Gaff"));
    CHECK(b.reads("On your gun now: Open sight 2. Quicker to aim"));
}

TEST_CASE("storage screen: a stack that goes while it is in the hand") {
    Bench b;
    b.home.add("bolts", 6);
    b.home.add("books", 1);
    b.open();
    b.focus({Where::Storage, b.says(kFirst) == "Bolts" ? 0 : 1});
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(b.reads("Bolts x6"));
    REQUIRE(b.home.take("bolts", 4)); // sold in another tab, say
    b.frame();
    CHECK(b.reads("Bolts x2"));
    REQUIRE(b.home.take("bolts", 2));
    b.frame();
    CHECK_FALSE(b.reads("put back"));
    b.focus(kBag);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.home.pack.empty());
    CHECK(b.shown() == 2);
}

TEST_CASE("storage screen: the focus stays near when the list gets shorter") {
    Bench b;
    b.home.add("bolts", 1);
    b.home.add("books", 1);
    b.home.add("medicine", 1);
    b.open();
    b.focus({Where::Storage, 2});
    b.key(SDL_SCANCODE_E);
    CHECK(b.ui().focused() == b.node({Where::Storage, 2}));
    b.focus({Where::Storage, 1});
    b.key(SDL_SCANCODE_E);
    b.focus({Where::Storage, 1});
    b.home.take("bolts", 1);
    b.home.take("books", 1);
    b.home.take("medicine", 1);
    b.frame();
    CHECK(b.shown() == 1);
    CHECK(b.ui().focused() == b.node(kFirst));
}

TEST_CASE("storage screen: fits every window, with hundreds of stacks") {
    for (const vec2 size : {vec2(1920, 1080), vec2(1280, 720), vec2(1280, 800), vec2(2560, 1080)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Bench b;
        b.size = size;
        for (int i = 0; i < 300; ++i) b.home.storage.slots.push_back({b.data.items[static_cast<size_t>(i) % b.data.items.size()].id, 1});
        b.home.pack.kit.slots[Pack::kPack] = {"big_pack", 1};
        b.home.pack.kit.slots[0] = {"halyard", 1, 0, 0, {"halyard_sight_open"}, 0};
        b.home.pack.kit.slots[1] = {"scupper", 1};
        b.home.fit();
        REQUIRE(b.home.pack.bag.slots.size() == 25);
        b.open();
        CHECK(b.shown() == 301);
        // Everything but the list lies inside its panel and on the screen, also with the longest comparison.
        b.frame();
        UiNode* list = b.node(kFirst)->parent()->parent();
        b.walk(b.ui().root(), [&](UiNode& n) {
            for (const UiNode* p = &n; p; p = p->parent())
                if (p == list && &n != list) return;
            const UiRect& r = n.screenRect();
            INFO(n.typeName(), " ", n.text());
            CHECK(r.pos.x >= -0.5f);
            CHECK(r.pos.y >= -0.5f);
            CHECK(r.max().x <= size.x + 0.5f);
            CHECK(r.max().y <= size.y + 0.5f);
            if (n.parent() && std::string(n.typeName()) != "node" && n.parent()->parent() && !n.layout.absolute) CHECK(r.max().y <= n.parent()->screenRect().max().y + 0.5f);
        });
        CHECK(list->clipRect().size.y > 400.0f * size.y / 1080.0f);

        // Down through all of it: the focus is always in sight, and never leaves for another panel.
        int steps = 0;
        for (UiNode* was = nullptr; was != b.ui().focused() && steps < 200; ++steps) {
            was = b.ui().focused();
            b.key(SDL_SCANCODE_DOWN);
            const UiRect r = b.ui().focused()->screenRect(), c = b.ui().focused()->clipRect();
            CHECK(std::abs(r.size.y - c.size.y) < 1.5f);
        }
        CHECK(steps > 20);
        CHECK(b.node({Where::Storage, 290})->screenRect().max().y <= size.y);
        b.focus(kPouch);
        b.key(SDL_SCANCODE_DOWN);
        CHECK(b.ui().focused() == b.node(kPouch));
        b.key(SDL_SCANCODE_UP);
        CHECK(b.ui().focused() != b.node(kPouch));
    }
}

TEST_CASE("storage screen: inside a tab of another screen") {
    Bench b; // its own screen stays closed
    UiNode& tab = b.ui().root().add<UiNode>();
    tab.layout.absolute = true;
    tab.setSize(percent(100), percent(90)).anchorTo(anchor::Bottom);
    UiButton& other = b.ui().root().add<UiButton>("Market");
    StorageScreen inner;
    int back = 0;
    tab.onBack([&] { return ++back, true; });
    inner.build(b.scene, b.home, b.tuning, &tab);
    b.home.add("bolts", 3);
    inner.open();
    const auto frame = [&] {
        b.ui().update(b.in, b.size, 1.0f / 60.0f);
        inner.update(b.in, 1.0f / 60.0f);
        b.in.beginFrame();
    };
    frame();
    CHECK(inner.visible());
    const auto all = b.ui().focusableNodes();
    CHECK(std::find(all.begin(), all.end(), &other) != all.end()); // the other tabs can still be reached
    b.in.onKey(SDL_SCANCODE_ESCAPE, true);
    frame();
    CHECK(inner.visible());
    CHECK(back == 1); // nobody to tell: the one around it decides
    b.in.onKey(SDL_SCANCODE_ESCAPE, false);
    inner.close();
    CHECK_FALSE(inner.visible());
}

TEST_CASE("storage screen: nothing is lost or made, whatever is pressed") {
    for (const unsigned seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        Bench b;
        std::mt19937 rng(seed);
        const auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
        for (const auto& d : b.data.items) b.home.add(d.id, 1 + pick(d.stack * 2));
        const auto before = b.owned();
        b.open();
        static constexpr Key kKeys[] = {SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_E, SDL_SCANCODE_F,     SDL_SCANCODE_R, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                                        SDL_SCANCODE_UP,     SDL_SCANCODE_DOWN,   SDL_SCANCODE_1, SDL_SCANCODE_2,     SDL_SCANCODE_3, SDL_SCANCODE_ESCAPE};
        for (int i = 0; i < 1500; ++i) {
            const auto slots = b.slots();
            const auto some = [&] { return slots[static_cast<size_t>(pick(2) ? pick(static_cast<int>(slots.size())) : std::max(static_cast<int>(slots.size()) - 1 - pick(20), 0))]; };
            switch (pick(6)) {
            case 0:
                b.ui().setFocus(some());
                b.ui().setFocusVisible(true);
                [[fallthrough]];
            case 1:
            case 2: b.key(kKeys[static_cast<size_t>(pick(static_cast<int>(std::size(kKeys))))]); break;
            case 3: b.click(some()->screenRect().center(), pick(3) ? MouseButton::Left : MouseButton::Right); break;
            case 4: b.drag(some()->screenRect().center(), {pick(1920), pick(1080)}); break;
            case 5:
                if (pick(8) == 0) b.click(b.at(std::array{"storage_free_kit", "storage_put_away", "storage_tidy", "storage_order"}[static_cast<size_t>(pick(4))]));
                else b.drag(some()->screenRect().center(), some()->screenRect().center());
                break;
            }
            if (!b.screen.visible()) b.open();
            if (b.owned() != before) {
                FAIL_CHECK("something is lost or made after step " << i);
                break;
            }
        }
        b.home.putAway();
        CHECK(b.owned() == before);
        for (const Stack& s : b.home.storage.slots) CHECK(s.free == 0);
        CHECK(b.changed > 50);
    }
}

TEST_CASE("storage screen: a frame with a long list") {
    double before = 0.0;
    for (const int stacks : {60, 300, 1000}) {
        Bench b;
        for (int i = 0; i < stacks; ++i) b.home.storage.slots.push_back({b.data.items[static_cast<size_t>(i) % b.data.items.size()].id, 1});
        b.open();
        double ms = 1e9; // the quickest frame: the others may have waited for another program
        for (int i = 0; i < 60; ++i) {
            const auto start = std::chrono::steady_clock::now();
            b.frame();
            ms = std::min(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        MESSAGE(stacks << " stacks: " << ms << " ms a frame");
#ifdef NDEBUG
        CHECK(ms < 30.0); // far above what it takes: only a mistake gets there
#endif
        if (before > 0.0) CHECK(ms < before * 10.0); // three to five times the stacks: no more than that much longer, with some room, in every build
        before = ms;
    }
}

TEST_CASE("storage screen: Tab with something in the hand does one thing") {
    Bench b;
    b.home.add("bolts", 6);
    b.home.add("books", 1);
    b.open();
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_TAB);
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
    CHECK(b.home.count("bolts") == 6);
    b.open();
    CHECK_FALSE(b.reads("Bolts x6")); // nothing in the hand
}

TEST_CASE("storage screen: data read again shows at once") {
    Bench b;
    b.home.add("bolts", 6);
    b.open();
    for (auto& i : b.data.items)
        if (i.id == "bolts") i.name = "Rivets";
    b.screen.dataChanged();
    b.frame();
    CHECK(b.says(kFirst) == "Rivets");
}

TEST_CASE("storage screen: fits inside another screen, with the longest comparison") {
    for (const vec2 size : {vec2(1920, 1080), vec2(1600, 900), vec2(1280, 720), vec2(1280, 800), vec2(1024, 768), vec2(2560, 1080), vec2(3440, 1440), vec2(5120, 1440)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Bench b; // its own screen stays closed
        b.size = size;
        UiNode& tab = b.ui().root().add<UiNode>(); // what is left under the head and over the foot of the home screen
        tab.layout.absolute = true;
        tab.setSize(percent(100), percent(100)).setPadding(UiEdges(36.0f, 145.0f, 36.0f, 95.0f));
        UiNode& body = tab.add<UiNode>();
        body.setHeight(fill());
        for (const auto& d : b.data.items) b.home.add(d.id, d.stack);
        b.home.pack.kit.slots[Pack::kPack] = {"big_pack", 1};
        b.home.pack.kit.slots[0] = {"halyard", 1, 0, 0, {"halyard_barrel_long", "halyard_sight_open"}, 28};
        b.home.pack.kit.slots[1] = {"scupper", 1};
        b.home.fit();
        StorageScreen inner;
        inner.build(b.scene, b.home, b.tuning, &body);
        inner.open();
        for (int i = 0; i < 4; ++i) {
            b.ui().update(b.in, b.size, 1.0f / 60.0f);
            inner.update(b.in, 1.0f / 60.0f);
            b.in.beginFrame();
        }
        const UiRect room = body.screenRect();
        REQUIRE(room.size.y > 100.0f);
        int facts = 0, slots = 0;
        b.walk(body, [&](UiNode& n) {
            const std::string text = n.text();
            INFO(n.typeName(), " ", text);
            const UiRect r = n.screenRect(), seen = n.clipRect();
            // Nothing is drawn outside, whatever scrolls.
            if (seen.size.y > 0.0f) {
                CHECK(seen.pos.y >= room.pos.y - 0.5f);
                CHECK(seen.max().y <= room.max().y + 0.5f);
                CHECK(seen.max().x <= room.max().x + 0.5f);
            }
            // The facts are all in sight.
            for (const char* fact : {"Damage", "Reload", "Magazine", "Weight"})
                if (text == fact) {
                    ++facts;
                    CHECK(std::abs(r.size.y - seen.size.y) < 1.0f);
                }
            if (text.find("Esc") != std::string::npos) CHECK(text.empty()); // the other screen says that
            slots += std::string(n.typeName()) == "storage_slot";
        });
        CHECK(facts == 4);
        CHECK(slots > 8 + 25 + 2);
        // The pouch is not pushed out by the pack.
        const auto low = b.slots().back()->screenRect();
        CHECK(low.max().y < room.max().y - 40.0f * b.ui().scale());
    }
}
