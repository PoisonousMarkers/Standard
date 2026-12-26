// The pack on the screen, driven the way the application does it: real input state goes through the
// scene's UI first, then through the screen. Nothing is drawn on a device.
#include "Hud.h"
#include "ItemUi.h"
#include "PackScreen.h"
#include "RaidHud.h"
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace wl;

namespace {

std::string file(const char* name) {
    std::ifstream in(std::string(WL_DATA_DIR) + "/" + name);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

using Where = Loot::Where;
using Slot = Loot::Slot;
constexpr u32 kPad = 5;

struct Bench {
    Scene scene;
    Art art;
    LootData data;
    std::unique_ptr<Loot> loot;
    PackScreen screen;
    Input in;
    LootInput body;
    vec2 size{1920.0f, 1080.0f};
    int closed = 0, bag = -1;

    Bench() {
        std::string why;
        REQUIRE_MESSAGE(data.parseContainers(file("containers.json"), &why), why);
        REQUIRE_MESSAGE(data.parseItems(file("items.json"), &why), why);
        REQUIRE_MESSAGE(data.parseLoot(file("loot.json"), &why), why);
        const Entity floor = scene.world().create(Transform{vec3(0, -0.5f, 0)});
        scene.world().add<RigidBody>(floor, RigidBody::fixed(kLayerWorld));
        scene.world().add<CollisionShape>(floor, CollisionShape::box(vec3(40.0f, 0.5f, 40.0f)));
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        scene.ui().setReferenceResolution({1920.0f, 1080.0f}, 0.5f, 1.0f); // as applyUiLook does
        loot = std::make_unique<Loot>(scene.world(), scene.physics(), art, data);
        screen.build(scene, *loot, [this] { ++closed; });
        body.eye = vec3(0, 1.6f, 0);
        in.onGamepadAdded(kPad);
        in.onMouseMove({960, 5}, {0, 0});
        walk({0, 0, 0});
    }
    ~Bench() { loot.reset(); } // before the world
    UiContext& ui() { return scene.ui(); }

    void frame() {
        ui().update(in, size, 1.0f / 60.0f);
        loot->step(body, 1.0f / 60.0f);
        screen.update(in, {loot->carried() + 8.0f, 1.0f}, 1.0f / 60.0f);
        in.beginFrame();
    }
    void walk(vec3 feet) {
        body.feet = feet;
        body.eye = feet + vec3(0, 1.6f, 0);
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
    void drag(vec2 from, vec2 to) {
        mouse(from);
        in.onMouseButton(MouseButton::Left, true);
        frame();
        mouse(glm::mix(from, to, 0.5f));
        mouse(to);
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }

    // The slots on the screen, in order: the case's, the pack's, the pouch's.
    std::vector<UiNode*> slots() {
        std::vector<UiNode*> out;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            if (std::string(n.typeName()) == "pack_slot") out.push_back(&n);
            for (const auto& c : n.children()) walk(*c);
        };
        walk(ui().root());
        return out;
    }
    UiNode* node(const Slot& s) {
        const auto all = slots();
        const size_t pouch = loot->pack.pouch.slots.size(), pack = loot->pack.bag.slots.size(), extra = all.size() - pouch - pack;
        const size_t at = static_cast<size_t>(s.index) + (s.where == Where::Case ? 0 : s.where == Where::Pack ? extra : extra + pack);
        REQUIRE(at < all.size());
        return all[at];
    }
    vec2 at(const Slot& s) { return node(s)->screenRect().center(); }
    void focus(const Slot& s) {
        ui().setFocus(node(s));
        ui().setFocusVisible(true);
    }
    Stack has(const Slot& s) { return loot->at(s, screen.openCase()); }
    // Whether any visible text reads like this.
    bool reads(const std::string& t) {
        bool found = false;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            if ((dynamic_cast<UiLabel*>(&n) || std::string(n.typeName()) == "key_hints" || std::string(n.typeName()) == "in_hand") && n.text().find(t) != std::string::npos) found = true;
            for (const auto& c : n.children()) walk(*c);
        };
        walk(ui().root());
        return found;
    }
    // A bag with these things in it at your feet, opened.
    void openBag(const std::vector<Stack>& things) {
        bag = loot->leaveBag("Your pack", Spot{vec3(0, 0, -1.0f), 0.0f}, things);
        frame();
        screen.open(bag);
        frame();
        REQUIRE(screen.openCase() == bag);
    }
    void openPack() {
        screen.open();
        frame();
    }
};

const Slot kFirst{Where::Pack, 0}, kSecond{Where::Pack, 1}, kPouch{Where::Pouch, 0}, kThere{Where::Case, 0};

} // namespace

TEST_CASE("pack screen: opens with the focus somewhere and gives everything back when closed") {
    Bench b;
    CHECK_FALSE(b.screen.visible());
    CHECK(b.slots().empty());
    b.loot->pack.bag.add(b.data, "bolts", 6);
    b.openPack();
    CHECK(b.screen.visible());
    CHECK(b.screen.openCase() == -1);
    CHECK(b.slots().size() == 22); // 20 and the pouch
    CHECK(b.ui().focused() == b.node(kFirst));
    CHECK(b.reads("6.0 of 45 kg"));
    CHECK(b.reads("It does not slow you"));

    b.key(SDL_SCANCODE_RETURN); // six bolts in the hand
    CHECK(b.reads("Bolts x6"));
    b.screen.close();
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 0);
    CHECK(b.ui().focused() == nullptr);
    CHECK(b.has(kFirst) == Stack{"bolts", 6});
    b.in.onMouseButton(MouseButton::Left, true); // the game has its mouse again
    b.ui().update(b.in, b.size, 0.016f);
    CHECK(b.in.pressed(MouseButton::Left));
}

TEST_CASE("pack screen: arrow keys and Enter") {
    Bench b;
    b.loot->pack.bag.add(b.data, "bolts", 6);
    b.openPack();
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RIGHT);
    b.key(SDL_SCANCODE_DOWN);
    CHECK(b.ui().focused() == b.node({Where::Pack, 6}));
    CHECK(b.has(kFirst).count == 6); // still where it was
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.has(kFirst).empty());
    CHECK(b.has({Where::Pack, 6}) == Stack{"bolts", 6});

    // Two different things change places.
    b.loot->pack.bag.slots[7] = {"copper_cable", 2};
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RIGHT);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.has({Where::Pack, 7}) == Stack{"bolts", 6});
    CHECK(b.has({Where::Pack, 6}) == Stack{"copper_cable", 2});
    CHECK_FALSE(b.reads("Bolts x6")); // nothing in the hand

    // F takes half; the same key again halves that.
    b.key(SDL_SCANCODE_F);
    CHECK(b.reads("Bolts x3"));
    b.key(SDL_SCANCODE_F);
    b.key(SDL_SCANCODE_RIGHT);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.has({Where::Pack, 7}).count == 4);
    CHECK(b.has({Where::Pack, 8}) == Stack{"bolts", 2});

    // Down from the last row to the pouch.
    for (int i = 0; i < 6; ++i) b.key(SDL_SCANCODE_DOWN);
    const Slot low{Where::Pouch, 1};
    CHECK((b.ui().focused() == b.node(kPouch) || b.ui().focused() == b.node(low)));
}

TEST_CASE("pack screen: Escape puts back what is held, then closes") {
    Bench b;
    b.loot->pack.bag.add(b.data, "bolts", 6);
    b.openPack();
    b.key(SDL_SCANCODE_RETURN);
    b.in.onKey(SDL_SCANCODE_ESCAPE, true);
    b.ui().update(b.in, b.size, 0.016f);
    CHECK_FALSE(b.in.pressed(SDL_SCANCODE_ESCAPE)); // the pause menu does not see it
    b.screen.update(b.in, {}, 0.016f);
    b.in.beginFrame();
    b.in.onKey(SDL_SCANCODE_ESCAPE, false);
    b.frame();
    CHECK(b.screen.visible());
    CHECK_FALSE(b.reads("Bolts x6"));
    CHECK(b.has(kFirst).count == 6);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
}

TEST_CASE("pack screen: E moves at once, G drops, and a refusal says why") {
    Bench b;
    b.loot->pack.bag.slots[0] = {"camera_glass", 3};
    b.loot->pack.bag.slots[1] = {"wheel_motor", 1};
    b.openPack();
    CHECK(b.reads("E  to dry pouch"));
    b.key(SDL_SCANCODE_E); // to the pouch, which takes 1 kg a slot
    CHECK(b.has(kFirst).empty());
    CHECK(b.has(kPouch) == Stack{"camera_glass", 2});
    CHECK(b.has({Where::Pouch, 1}) == Stack{"camera_glass", 1});
    b.focus(kPouch);
    b.frame();
    CHECK(b.reads("E  to pack"));
    b.key(SDL_SCANCODE_E); // and back
    CHECK(b.has(kFirst) == Stack{"camera_glass", 2});

    b.focus(kSecond);
    b.frame();
    CHECK_FALSE(b.reads("E  to dry pouch"));
    b.key(SDL_SCANCODE_E);
    CHECK(b.has(kSecond).count == 1);
    CHECK(b.reads("Does not fit the dry pouch: Wheel motor"));
    CHECK(b.loot->notice == "Does not fit the dry pouch: Wheel motor"); // left for the scene
    b.key(SDL_SCANCODE_RETURN);
    b.focus(kPouch);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("Too big for the dry pouch: Wheel motor"));
    CHECK(b.reads("put back")); // still in the hand
    b.key(SDL_SCANCODE_ESCAPE);
    for (int i = 0; i < 250; ++i) b.frame();
    CHECK_FALSE(b.reads("Too big")); // the line goes away

    b.focus(kFirst);
    b.key(SDL_SCANCODE_G);
    CHECK(b.has(kFirst).empty());
    REQUIRE(b.loot->ground().size() == 1);
    CHECK(b.loot->ground()[0].stack == Stack{"camera_glass", 2});
    b.key(SDL_SCANCODE_G); // an empty slot: nothing
    b.key(SDL_SCANCODE_E);
    CHECK(b.loot->ground().size() == 1);
}

TEST_CASE("pack screen: the press that opened a case is not one for the slots") {
    Bench b;
    b.bag = b.loot->leaveBag("Your pack", Spot{vec3(0, 0, -1.0f), 0.0f}, {{"bolts", 5}});
    b.frame();
    b.in.onKey(SDL_SCANCODE_E, true);
    b.ui().update(b.in, b.size, 0.016f);
    b.screen.open(b.bag); // from the fixed step
    b.screen.update(b.in, {}, 0.016f);
    b.in.beginFrame();
    b.frame();
    CHECK(b.has(kThere).count == 5);
    b.in.onKey(SDL_SCANCODE_E, false);
    b.frame();
    b.key(SDL_SCANCODE_E);
    CHECK(b.has(kThere).empty());
    CHECK(b.has(kFirst) == Stack{"bolts", 5});
}

TEST_CASE("pack screen: mouse") {
    Bench b;
    b.loot->pack.bag.slots[0] = {"bolts", 6};
    b.openPack();
    SUBCASE("click and click") {
        b.click(b.at(kFirst));
        CHECK(b.reads("Bolts x6"));
        b.click(b.at({Where::Pack, 12}));
        CHECK(b.has({Where::Pack, 12}).count == 6);
        CHECK_FALSE(b.reads("Bolts x6"));
        CHECK(b.in.mouseBlocked() == false);
    }
    SUBCASE("drag") {
        b.drag(b.at(kFirst), b.at({Where::Pack, 19}));
        CHECK(b.has(kFirst).empty());
        CHECK(b.has({Where::Pack, 19}).count == 6);
        b.drag(b.at({Where::Pack, 19}), b.at(kPouch)); // one bolt is 1 kg
        CHECK(b.has(kPouch).count == 1);
        CHECK(b.has({Where::Pack, 19}).count == 5);
        CHECK_FALSE(b.reads("put back")); // letting go ends a drag, also when not all fit
    }
    SUBCASE("dragged out of the panel: on the ground") {
        b.drag(b.at(kFirst), {700, 500});
        CHECK(b.has(kFirst).empty());
        REQUIRE(b.loot->ground().size() == 1);
        CHECK(b.loot->ground()[0].stack.count == 6);
    }
    SUBCASE("leaving the window in the middle of a drag: back where it was") {
        bool left = false;
        b.screen.setLeft([&] { return left; });
        b.mouse(b.at(kFirst));
        b.in.onMouseButton(MouseButton::Left, true);
        b.frame();
        b.mouse({700, 500});
        left = true;
        b.in.onMouseButton(MouseButton::Left, false); // what Input does when the focus goes
        b.frame();
        CHECK(b.has(kFirst).count == 6);
        CHECK(b.loot->ground().empty());
        CHECK_FALSE(b.reads("Bolts x6"));
    }
    SUBCASE("let go between the slots: back where it was") {
        b.drag(b.at(kFirst), b.node(kFirst)->screenRect().max() + vec2(4.0f, 4.0f));
        CHECK(b.has(kFirst).count == 6);
        CHECK(b.loot->ground().empty());
    }
    SUBCASE("Escape in the middle of a drag") {
        b.mouse(b.at(kFirst));
        b.in.onMouseButton(MouseButton::Left, true);
        b.frame();
        b.mouse(b.at(kSecond));
        b.key(SDL_SCANCODE_ESCAPE);
        b.in.onMouseButton(MouseButton::Left, false);
        b.frame();
        CHECK(b.screen.visible());
        CHECK(b.has(kFirst).count == 6);
        CHECK_FALSE(b.reads("Bolts x6"));
    }
    SUBCASE("right click takes half, a click outside drops it") {
        b.click(b.at(kFirst), MouseButton::Right);
        CHECK(b.reads("Bolts x3"));
        b.click({700, 500});
        CHECK(b.has(kFirst).count == 3);
        REQUIRE(b.loot->ground().size() == 1);
        CHECK(b.loot->ground()[0].stack.count == 3);
    }
    SUBCASE("keys work on the slot under the mouse") {
        b.loot->pack.bag.slots[3] = {"medicine", 2};
        b.mouse(b.at({Where::Pack, 3}));
        CHECK(b.reads("Medicine"));
        b.key(SDL_SCANCODE_E);
        CHECK(b.has(kPouch) == Stack{"medicine", 2});
        CHECK(b.has(kFirst).count == 6);
    }
    SUBCASE("the game does not see the clicks") {
        b.mouse({700, 500});
        b.in.onMouseButton(MouseButton::Left, true);
        b.ui().update(b.in, b.size, 0.016f);
        CHECK_FALSE(b.in.pressed(MouseButton::Left));
    }
}

TEST_CASE("pack screen: E takes the whole container regardless of hover") {
    Bench b;
    b.loot->pack.bag.slots[0] = {"medicine", 1};
    b.openBag({{"bolts", 4}, {"copper_cable", 2}});
    SUBCASE("over one loot stack") { b.mouse(b.at(kThere)); }
    SUBCASE("over your own items") { b.mouse(b.at(kFirst)); }
    SUBCASE("off both grids") { b.mouse({700, 500}); }
    b.key(SDL_SCANCODE_E);
    CHECK(b.loot->cases()[static_cast<size_t>(b.bag)].holds.empty());
    CHECK(b.loot->pack.count("bolts") == 4);
    CHECK(b.loot->pack.count("copper_cable") == 2);
    CHECK(b.loot->pack.count("medicine") == 1);
}

TEST_CASE("pack screen: a case beside the pack") {
    Bench b;
    b.openBag({{"bolts", 4}, {"copper_cable", 2}, {"medicine", 3}});
    CHECK(b.slots().size() == 30);
    CHECK(b.reads("Your pack"));
    CHECK(b.ui().focused() == b.node(kThere));

    b.drag(b.at({Where::Case, 1}), b.at(kFirst));
    CHECK(b.has(kFirst) == Stack{"copper_cable", 2});
    b.focus(kFirst);
    b.frame();
    CHECK(b.reads("R  to lost bag"));
    b.key(SDL_SCANCODE_R); // with a case open: into the case
    CHECK(b.has(kFirst).empty());
    CHECK(b.has({Where::Case, 1}).count == 2);
    b.focus({Where::Pack, 0});
    b.key(SDL_SCANCODE_LEFT);
    CHECK(b.node({Where::Case, 0})->screenRect().center().x < 500.0f);
    CHECK(b.ui().focused()->screenRect().center().x < 500.0f); // across to the case's side

    UiNode* all = b.ui().find("pack_take_all");
    REQUIRE(all);
    SUBCASE("take all") {
        b.click(all->screenRect().center());
        CHECK(b.loot->cases()[static_cast<size_t>(b.bag)].holds.empty());
        CHECK(b.loot->pack.bag.weight(b.data) == doctest::Approx(4.0f + 4.0f + 0.6f));
        CHECK(b.reads("Empty"));
        b.click(all->screenRect().center());
        CHECK(b.reads("There is nothing left in it"));
    }
    SUBCASE("take all when it is too heavy") {
        for (int i = 0; i < 7; ++i) b.loot->pack.bag.slots[static_cast<size_t>(i)] = {"capacitor_bank", 1}; // 42 kg
        b.click(all->screenRect().center());
        CHECK(b.loot->pack.bag.weight(b.data) <= 45.001f);
        CHECK_FALSE(b.loot->cases()[static_cast<size_t>(b.bag)].holds.empty());
        CHECK(b.reads("The rest does not fit in the pack"));
    }
    SUBCASE("walking away closes the case's side and keeps the pack") {
        b.focus(kThere);
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.reads("Bolts x4"));
        b.walk({0, 0, 8});
        b.frame();
        CHECK(b.screen.visible());
        CHECK(b.screen.openCase() == -1);
        CHECK(b.slots().size() == 22);
        CHECK_FALSE(b.reads("Bolts x4"));
        CHECK(b.ui().focused() == b.node(kFirst));
        CHECK(b.loot->cases()[static_cast<size_t>(b.bag)].holds.slots[0].count == 4);
    }
}

TEST_CASE("pack screen: the wreck of a robot, with its core in the first slot") {
    Bench b;
    REQUIRE(b.loot->machineBroke({.kind = "bulwark", .id = "one", .at = vec3(0, 0, -3.0f)}) > 0); // it always has one
    b.body.forward = glm::normalize(vec3(0, -0.3f, -1));
    b.body.use = true;
    b.frame();
    b.body.use = false;
    for (int i = 0; i < 100; ++i) b.frame(); // into it
    b.screen.open(static_cast<int>(b.loot->cases().size()) - 1);
    b.frame();
    CHECK(b.reads("Bulwark wreck"));
    CHECK(b.reads("Searching"));
    CHECK(b.has(kThere).empty()); // not found yet
    b.body.looking = b.screen.openCase();
    for (int i = 0; i < 400; ++i) b.frame();
    CHECK_FALSE(b.reads("Searching"));
    CHECK(b.reads("R  to pack"));
    CHECK(b.has(kThere) == Stack{"bulwark_core", 1});
    b.focus(kThere);
    b.frame();
    CHECK(b.reads("Robot core"));
    CHECK(b.reads("4.0 kg"));
    CHECK(b.reads("Only from the wreck of a Bulwark."));
    b.key(SDL_SCANCODE_E);
    b.focus(kFirst);
    b.frame();
    CHECK(b.reads("R  to wreck"));
}

TEST_CASE("pack screen: quick move names the kit when a gun has a place") {
    Bench b;
    b.loot->pack.worn = true;
    b.loot->pack.fit(b.data);
    b.loot->pack.bag.slots[0] = {"halyard", 1};
    b.openPack();
    CHECK(b.reads("E  to kit"));
    b.key(SDL_SCANCODE_E);
    CHECK(b.loot->pack.kit.count("halyard") == 1);
    CHECK_FALSE(b.reads("E  to kit"));
}

TEST_CASE("pack screen: a held stack keeps its quick destination when focus moves") {
    Bench b;
    b.openBag({{"bolts", 4}});
    b.button(SDL_GAMEPAD_BUTTON_WEST);
    b.focus(kPouch);
    b.frame();
    CHECK(b.reads("A  to dry pouch"));
    CHECK(b.reads("RB  to pack"));
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    CHECK(b.has(kFirst) == Stack{"bolts", 2});
    CHECK(b.has(kThere) == Stack{"bolts", 2});
    CHECK_FALSE(b.reads("RB  to"));
}

TEST_CASE("pack screen: gamepad") {
    Bench b;
    b.openBag({{"bolts", 5}, {"medicine", 1}});
    b.in.onGamepadAxis(kPad, SDL_GAMEPAD_AXIS_LEFTX, 1.0f); // stick
    b.frame();
    b.in.onGamepadAxis(kPad, SDL_GAMEPAD_AXIS_LEFTX, 0.0f);
    b.frame();
    CHECK(b.ui().focused() == b.node({Where::Case, 1}));
    CHECK(b.reads("RB  to pack"));
    CHECK_FALSE(b.reads("Enter"));
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    CHECK(b.has(kFirst) == Stack{"medicine", 1});
    b.button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    CHECK(b.ui().focused() == b.node(kThere));
    b.button(SDL_GAMEPAD_BUTTON_WEST); // half: three of five
    CHECK(b.reads("Bolts x3"));
    b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    b.button(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(b.has(kThere).count == 2);
    CHECK(b.has({Where::Case, 2}).count == 3);
    b.button(SDL_GAMEPAD_BUTTON_NORTH);
    CHECK(b.has({Where::Case, 2}).empty());
    CHECK(b.loot->ground().size() == 1);
    b.focus(kThere);
    b.button(SDL_GAMEPAD_BUTTON_SOUTH);
    b.button(SDL_GAMEPAD_BUTTON_EAST);
    CHECK(b.screen.visible());
    b.button(SDL_GAMEPAD_BUTTON_EAST);
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
}

TEST_CASE("pack screen: everything stays on the screen and inside its box") {
    for (const vec2 size : {vec2(1920, 1080), vec2(1280, 720), vec2(1280, 800), vec2(2560, 1080)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Bench b;
        b.size = size;
        std::vector<Stack> things;
        for (const auto& d : b.data.items) things.push_back({d.id, d.stack});
        // Every item once, twenty at a time, in a lost pack and in yours.
        for (size_t first = 0; first < things.size(); first += 20) {
            const std::vector<Stack> some(things.begin() + static_cast<long>(first), things.begin() + static_cast<long>(std::min(first + 20, things.size())));
            for (size_t i = 0; i < 20; ++i) b.loot->pack.bag.slots[i] = i < some.size() ? some[i] : Stack{};
            b.openBag(some);
            b.screen.update(b.in, {52.0f, 0.88f}, 0.016f);
            b.frame();
            for (UiNode* s : b.slots()) {
                const UiRect box = s->rect(), seen = s->screenRect();
                CHECK(seen.pos.x >= 0.0f);
                CHECK(seen.pos.y >= 0.0f);
                CHECK(seen.max().x <= size.x + 0.01f);
                CHECK(seen.max().y <= size.y + 0.01f);
                // The name is one line under the picture, whatever it is called.
                const auto* name = dynamic_cast<OneLine*>(s->children()[0].get());
                REQUIRE(name);
                if (name->text().empty()) continue;
                const vec2 room = name->rect().size;
                const TextLayout laid = name->fitted(b.ui(), room.x);
                CAPTURE(name->text());
                CHECK(laid.size.y <= room.y + 0.5f);
                CHECK(laid.size.x <= room.x + 0.01f);
                for (const auto& n : s->children()[1]->children()) CHECK(n->rect().max().x <= box.max().x);
                const UiNode& foot = *s->children()[1];
                if (!foot.children()[0]->text().empty()) CHECK(foot.children()[0]->rect().max().x <= foot.children()[1]->rect().pos.x);
            }
            // The case's side and the pack's leave the middle open.
            const UiNode &left = *b.slots().front()->parent()->parent(), &right = *b.node(kFirst)->parent()->parent();
            CHECK(right.screenRect().pos.x - left.screenRect().max().x > 0.2f * size.x);
            const vec2 gun = b.ui().size() - vec2(36.0f + 286.0f, 36.0f + 102.0f); // the corner of the HUD's block
            CHECK((right.rect().max().y < gun.y || right.rect().max().x < gun.x));
            b.screen.close();
        }
    }
}

TEST_CASE("pack screen: the lines under the slots") {
    Bench b;
    b.loot->pack.bag.slots[0] = {"magnet", 1}; // no longer exists: shown as empty, no crash
    b.loot->pack.bag.slots[1] = {"bolts", 4};
    b.openPack();
    b.focus(kSecond);
    b.screen.update(b.in, {20.0f, 0.96f}, 0.016f);
    CHECK(b.reads("20.0 kg with your guns. Speed 96%."));
    CHECK(b.reads("1.0 kg each, 4.0 kg together"));
    b.screen.update(b.in, {31.0f, 0.88f}, 0.016f);
    CHECK(b.reads("Speed 88%, no slide, slower sprint."));
    b.screen.update(b.in, {46.0f, 0.88f}, 0.016f);
    CHECK(b.reads("Walking only."));

    // Every one-line text fits its line at its longest.
    const std::function<void(UiNode&)> check = [&](UiNode& n) {
        if (!n.visible()) return;
        if (const auto* l = dynamic_cast<UiLabel*>(&n); l && l->layout.height.unit == UiUnit::Px) {
            TextFormat f;
            f.font = l->bold ? b.ui().boldFont() : b.ui().font();
            f.size = l->fontSize;
            f.rich = false;
            CAPTURE(l->text());
            CHECK(layoutText(l->text(), f, l->rect().size.x + 0.5f).size.y <= l->rect().size.y + 1.0f);
        }
        for (const auto& c : n.children()) check(*c);
    };
    for (const auto& [kg, item] : {std::pair{12.0f, "capacitor_bank"}, {44.4f, "scupper_barrel_choke"}, {54.4f, "halyard_sight_magnified"}, {44.4f, "bolts"}}) {
        b.loot->pack.bag.slots[1] = {item, std::string(item) == "bolts" ? 10 : 1};
        b.screen.update(b.in, {kg, 0.88f}, 0.016f);
        b.ui().layout(b.size);
        check(b.ui().root());
    }
    b.in.onGamepadButton(kPad, SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    b.frame();
    check(b.ui().root());
}

namespace {
// As in a raid: a part takes its time, and comes out of the pack when it is on.
struct PartsBench : Bench {
    PartChange change;
    float share = 1.0f;
    int asked = 0;
    PartsBench() {
        screen.useParts({nullptr, nullptr,
                         [this](int gun, GunSlot slot, const std::string& id, std::string*) {
                             ++asked;
                             change.start(gun, slot, id);
                             share = 0.0f;
                             return FitAnswer::Started;
                         },
                         [this]() -> const PartChange& { return change; }, [this] { return share; }});
        GunModCatalog c;
        std::string error;
        REQUIRE_MESSAGE(parseGunMods(c, file("gun_mods.json"), &error), error);
        screen.parts()->setCatalog(c);
        loot->pack.worn = true;
        loot->pack.fit(data);
        gun(0) = {"halyard", 1};
        gun(1) = {"gaff", 1};
        loot->pack.bag.add(data, "halyard_magazine_long", 1);
        loot->pack.bag.add(data, "scupper_barrel_choke", 1);
    }
    Stack& gun(int i) { return loot->pack.kit.slots[static_cast<size_t>(Pack::kGuns + i)]; }
    void done() { // what the raid does when the time is over
        Stack part = loot->pack.bag.take(slotOf(change.id()), 1);
        REQUIRE(part.item == change.id());
        for (int i = 0; i < 2; ++i)
            if (weaponOf(gun(i).item) == change.gun()) gun(i).mods = {part.item};
        change.stop();
        share = 1.0f;
        frame();
    }
    int slotOf(const std::string& item) {
        const auto& all = loot->pack.bag.slots;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].item == item) return static_cast<int>(i);
        return -1;
    }
    UiNode* tile(const std::string& id) {
        UiNode* n = ui().root().find("sheet/" + id);
        return n && n->visible() ? n : nullptr;
    }
    vec2 kit(int i) { // the middle of a gun's place
        int at = 0;
        for (UiNode* n : slots())
            if (n->parent() == slots().front()->parent() && at++ == Pack::kGuns + i) return n->screenRect().center();
        FAIL("no such place");
        return {};
    }
};
} // namespace

TEST_CASE("pack screen: repairing the vest previews the cost and spends once per press") {
    PartsBench b;
    b.loot->pack.kit.slots[Pack::kVest] = {"vest_75", 1};
    float current = 42.0f;
    int plates = 2, spent = 0;
    b.screen.useRepair([&](bool use) {
        const float gain = plates > 0 ? std::min(25.0f, 75.0f - current) : 0.0f;
        const VestRepair before{current, 75.0f, gain, plates};
        if (use) ++spent, --plates, current += gain;
        return before;
    });
    b.openPack();
    b.frame();
    UiNode* repair = b.ui().find("pack_repair");
    REQUIRE(repair);
    REQUIRE(repair->visible());
    REQUIRE(repair->enabled());
    CHECK(b.reads("Vest  42 / 75"));
    CHECK(b.reads("1 Shell plate"));
    CHECK(repair->text() == "Repair +25");
    CHECK(spent == 0);
    REQUIRE(b.slots().size() == Pack::kKitSlots - 1 + b.loot->pack.bag.slots.size() + b.loot->pack.pouch.slots.size());
    UiNode* vest = b.slots()[Pack::kVest - 1]; // no tool slot
    const vec2 at = repair->clipRect().center();
    REQUIRE(b.ui().hitTest(at) == repair);

    SUBCASE("mouse, then a smaller repair") {
        b.click(at);
        CHECK(spent == 1);
        CHECK(b.reads("Vest  67 / 75"));
        CHECK(b.reads("1 Shell plate used"));
        CHECK(repair->text() == "Repair +8");
        b.click(at);
        CHECK(spent == 2);
        CHECK(b.reads("Vest  75 / 75"));
        CHECK_FALSE(repair->visible());
        CHECK(b.ui().focused() == vest);
        b.click(at);
        CHECK(spent == 2);
    }
    SUBCASE("keyboard and pad navigate from the vest") {
        b.ui().setFocus(vest);
        b.key(SDL_SCANCODE_DOWN);
        REQUIRE(b.ui().focused() == repair);
        CHECK(b.reads("repair vest"));
        b.key(SDL_SCANCODE_RETURN);
        CHECK(spent == 1);
        b.ui().setFocus(vest);
        b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        REQUIRE(b.ui().focused() == repair);
        b.button(SDL_GAMEPAD_BUTTON_SOUTH);
        CHECK(spent == 2);
        CHECK(b.ui().focused() == vest);
    }
    SUBCASE("missing plate") {
        plates = 0;
        b.frame();
        CHECK(b.reads("Need 1 Shell plate"));
        CHECK_FALSE(repair->enabled());
        b.click(at);
        CHECK(spent == 0);
    }
    SUBCASE("dragging or holding a stack") {
        b.drag(b.at(kFirst), at);
        CHECK_FALSE(b.has(kFirst).empty());
        b.click(b.at(kFirst));
        CHECK_FALSE(repair->enabled());
        b.click(at);
        CHECK(spent == 0);
    }
    SUBCASE("the gun sheet, a case or a closed pack") {
        b.click(b.kit(0), MouseButton::Right);
        REQUIRE(b.screen.parts()->visible());
        CHECK_FALSE(repair->visible());
        repair->click();
        b.screen.close();
        b.openBag({{"bolts", 1}});
        CHECK_FALSE(repair->visible());
        repair->click();
        b.screen.close();
        b.openPack();
        REQUIRE(repair->visible());
        b.screen.close();
        repair->click();
        CHECK(spent == 0);
    }
}

TEST_CASE("pack screen: the parts of a gun, with the mouse") {
    PartsBench b;
    b.openPack();
    b.click(b.kit(0), MouseButton::Right);
    b.frame();
    REQUIRE(b.screen.parts()->visible());
    CHECK(b.screen.parts()->key() == Pack::kGuns);
    CHECK(b.reads("Standard barrel"));
    REQUIRE(b.tile("part/halyard_magazine_long")); // it opens where there is something to choose
    b.click(b.tile("place/barrel")->screenRect().center());
    CHECK(b.reads("No other barrel with you"));
    b.click(b.tile("place/magazine")->screenRect().center());
    CHECK(b.reads("Takes 4 seconds of standing still"));
    REQUIRE(b.tile("part/halyard_magazine_long"));
    CHECK_FALSE(b.tile("part/halyard_magazine_heavy"));
    b.mouse(b.tile("part/halyard_magazine_long")->screenRect().center());
    b.frame();
    CHECK(b.reads("+ Many more rounds"));
    b.click(b.tile("part/halyard_magazine_long")->screenRect().center());
    REQUIRE(b.change.active());
    CHECK(b.change.gun() == kHalyard);
    CHECK(b.change.slot() == GunSlot::Magazine);
    CHECK(b.reads("Stand still"));
    b.click(b.tile("part/halyard_magazine_long")->screenRect().center()); // hands full
    CHECK(b.asked == 1);
    b.done();
    CHECK(b.reads("Long magazine fitted"));
    // The right button takes it off again.
    b.click(b.tile("place/magazine")->screenRect().center(), MouseButton::Right);
    CHECK(b.change.active());
    CHECK(b.change.id().empty());
    b.change.stop(); // you walked
    b.frame();
    CHECK(b.reads("Stopped: the old part is still on"));
    // The other gun shares that magazine, and the sheet shuts before the pack does.
    b.click(b.ui().root().find("sheet/gun/1")->screenRect().center());
    CHECK(b.screen.parts()->key() == Pack::kGuns + 1);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(b.screen.parts()->visible());
    CHECK(b.screen.visible());
}

TEST_CASE("pack screen: a part dragged onto a gun, or onto its sheet") {
    PartsBench b;
    b.openPack();
    const vec2 magazine = b.at({Where::Pack, b.slotOf("halyard_magazine_long")}), choke = b.at({Where::Pack, b.slotOf("scupper_barrel_choke")});
    b.drag(magazine, b.kit(1));
    REQUIRE(b.screen.parts()->visible());
    CHECK(b.screen.parts()->key() == Pack::kGuns + 1);
    CHECK(b.change.active());
    CHECK(b.change.gun() == kGaff);
    b.done();
    CHECK(b.gun(1).mods == std::vector<std::string>{"halyard_magazine_long"});
    b.asked = 0;
    b.frame();
    b.drag(choke, b.screen.parts()->panel().screenRect().center());
    CHECK(b.asked == 0);
    CHECK(b.reads("That does not go on the GAFF"));
    CHECK(b.loot->pack.count("scupper_barrel_choke") == 1); // and nothing is lost or lies on the ground
    // Something that is no part.
    b.loot->pack.bag.add(b.data, "bolts", 3);
    b.frame();
    b.drag(b.at({Where::Pack, b.slotOf("bolts")}), b.screen.parts()->panel().screenRect().center());
    CHECK(b.asked == 0);
    CHECK(b.loot->pack.count("bolts") == 3);
    CHECK(b.gun(1).mods.size() == 1); // the standard one did not go on for it
}

TEST_CASE("pack screen: G opens and closes the parts, and drops nothing") {
    PartsBench b;
    b.screen.openParts(kGaff);
    b.frame();
    REQUIRE(b.screen.parts()->visible());
    CHECK(b.screen.parts()->key() == Pack::kGuns + 1);
    b.mouse(b.at({Where::Pack, b.slotOf("halyard_magazine_long")}));
    b.key(SDL_SCANCODE_G);
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
    CHECK(b.loot->pack.count("halyard_magazine_long") == 1);
}

TEST_CASE("pack screen: guns whose parts stay as they are") {
    PartsBench b;
    b.gun(0).free = 1;
    b.loot->pack.bag.add(b.data, "scupper", 1);
    b.openPack();
    b.click(b.at({Where::Pack, b.slotOf("scupper")}), MouseButton::Right);
    CHECK_FALSE(b.screen.parts()->visible());
    CHECK(b.reads("two gun places first"));
    b.click(b.kit(0), MouseButton::Right);
    REQUIRE(b.screen.parts()->visible());
    CHECK(b.reads("The free kit's gun keeps its own parts"));
    b.drag(b.at({Where::Pack, b.slotOf("halyard_magazine_long")}), b.kit(0));
    CHECK(b.asked == 0);
    // Put away while its sheet is open.
    b.gun(0) = {};
    b.frame();
    CHECK_FALSE(b.screen.parts()->visible());
}

TEST_CASE("pack screen: the parts of a gun with the pad, and on every window") {
    PartsBench b;
    b.openPack();
    b.focus(kFirst);
    b.screen.openParts(kHalyard);
    b.frame();
    CHECK(b.ui().focused() == b.tile("place/barrel"));
    b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    CHECK(std::string(b.ui().focused()->typeName()) == "gun_part");
    b.button(SDL_GAMEPAD_BUTTON_EAST);
    CHECK_FALSE(b.screen.visible());
    for (const vec2 size : {vec2(1280, 720), vec2(1920, 1080), vec2(1440, 1080), vec2(3440, 1440), vec2(1280, 1024)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        b.size = size;
        b.screen.openParts(kGaff);
        for (int i = 0; i < 4; ++i) b.frame();
        const UiRect& r = b.screen.parts()->panel().screenRect();
        CHECK(r.pos.x >= 0.0f);
        CHECK(r.pos.y >= 0.0f);
        CHECK(r.max().x <= b.at(kFirst).x);
        CHECK(r.max().y <= size.y);
        for (const char* id : {"place/barrel", "place/magazine", "place/sight", "place/stock", "part/standard"}) {
            REQUIRE(b.tile(id));
            const UiRect& t = b.tile(id)->screenRect();
            CHECK(t.pos.x >= r.pos.x);
            CHECK(t.max().x <= r.max().x + 0.5f);
            CHECK(t.max().y <= r.max().y);
        }
        b.screen.close();
        b.frame();
    }
}

TEST_CASE("pack screen: Take all during a search takes what turns up, also after something that does not fit") {
    Bench b;
    REQUIRE(b.loot->machineBroke({.kind = "bulwark", .id = "one", .at = vec3(0, 0, -3.0f)}) > 0);
    const int wreck = static_cast<int>(b.loot->cases().size()) - 1;
    b.body.forward = glm::normalize(vec3(0, -0.3f, -1));
    b.body.use = true;
    b.frame();
    b.body.use = false;
    for (int i = 0; i < 100; ++i) b.frame();
    const Loot::Case& c = b.loot->cases()[static_cast<size_t>(wreck)];
    REQUIRE(b.loot->searching(c));
    const float core = b.loot->data().kg("bulwark_core");
    float rest = 0.0f, least = 100.0f;
    for (size_t i = 1; i < c.holds.slots.size(); ++i)
        if (const Stack& s = c.holds.slots[i]; !s.empty()) rest += b.loot->data().kg(s.item) * static_cast<float>(s.count), least = std::min(least, b.loot->data().kg(s.item));
    bool room = true;
    SUBCASE("there is room") {}
    SUBCASE("the core is too heavy") { room = false; }
    if (!room) { // for the lightest thing, not for the core
        b.data.rules.weightIsLimit = true;
        b.data.rules.packKg = core - 0.1f;
        REQUIRE(least < core - 0.1f);
        b.frame();
    }
    b.screen.open(wreck);
    b.frame();

    // A hidden thing does nothing, whatever you press on it.
    b.focus(kThere);
    for (const Key k : {SDL_SCANCODE_RETURN, SDL_SCANCODE_R, SDL_SCANCODE_F, SDL_SCANCODE_G}) b.key(k);
    CHECK(b.loot->pack.bag.empty());
    CHECK(b.loot->ground().empty());
    CHECK(b.reads("Searching"));

    b.body.looking = wreck;
    b.key(SDL_SCANCODE_E); // the remaining items still have to be discovered
    for (int i = 0; i < 400; ++i) b.frame();
    CHECK_FALSE(b.loot->searching(c));
    CHECK(b.loot->pack.count("bulwark_core") == (room ? 1 : 0));
    CHECK(c.holds.empty() == room);
    if (room) CHECK(b.loot->carried() == doctest::Approx(core + rest));
    else CHECK(b.loot->carried() >= least);
}

// In a window of an ultrawide screen the compass and the clock lay on the pack, and a wreck's panel on your health.
TEST_CASE("pack screen: nothing of the display lies under its panels, and they not on one another, however wide the screen") {
    for (const vec2 size : {vec2(1920, 1080), vec2(1366, 768), vec2(1920, 1200), vec2(1280, 1024), vec2(2560, 1080), vec2(3440, 1440), vec2(3440, 1378), vec2(2576, 1048), vec2(5120, 1440), vec2(3840, 1080)})
        for (const int view : {0, 1, 2}) {
            CAPTURE(size.x);
            CAPTURE(size.y);
            CAPTURE(view);
            const bool wreck = view == 1, equipped = view == 2;
            Bench b;
            b.size = size;
            if (equipped) {
                b.loot->pack.worn = true;
                b.loot->pack.kit.slots[Pack::kPack] = {"big_pack", 1};
                b.loot->pack.kit.slots[Pack::kVest] = {"vest_75", 1};
                b.loot->pack.fit(b.data);
                b.screen.useRepair([](bool) { return VestRepair{40.0f, 75.0f, 25.0f, 1}; });
            }
            if (wreck) b.openBag({{"bolts", 6}, {"copper_cable", 2}});
            else b.openPack();
            for (int i = 0; i < 3; ++i) b.frame();
            std::vector<UiRect> panels;
            const std::function<void(UiNode&)> walk = [&](UiNode& n) {
                if (!n.visible()) return;
                if (dynamic_cast<UiPanel*>(&n) && n.screenRect().size.y > 300.0f) return panels.push_back(n.screenRect());
                for (const auto& c : n.children()) walk(*c);
            };
            walk(b.ui().root());
            REQUIRE(panels.size() == (wreck || equipped ? 2 : 1));
            CHECK(panels.front().intersect(panels.back()).empty() == (wreck || equipped));
            if (equipped) {
                UiNode* repair = b.ui().find("pack_repair");
                REQUIRE(repair);
                CHECK(b.ui().hitTest(repair->screenRect().center()) == repair);
                const UiRect& row = repair->parent()->screenRect();
                CHECK(row.max().x <= panels.front().max().x);
                CHECK(row.max().y <= panels.front().max().y);
                for (UiNode* slot : b.slots()) CHECK(row.intersect(slot->screenRect()).empty());
            }
            for (const UiRect& p : panels) CHECK((p.pos.x >= 0.0f && p.pos.y >= 0.0f && p.max().x <= size.x && p.max().y <= size.y));

            Scene over;
            Hud hud;
            RaidHud top;
            over.ui().setReferenceResolution({1920.0f, 1080.0f}, 0.5f, 1.0f);
            over.ui().setTheme(b.ui().theme());
            hud.build(over), top.build(over);
            HudState s;
            s.screen = size, s.area = wl::Area::Raid, s.packOpen = true, s.showAim = false, s.gadgets = true, s.maxVest = 75.0f, s.vest = 40.0f, s.bandages = 2, s.stims = 1;
            RaidHudState r;
            r.screen = size, r.packOpen = true, r.length = 1500.0, r.seconds = 400.0, r.place = "Between two sites", r.lostPack = true;
            tellBody(r, s);
            Input in;
            UiDrawList list;
            for (int i = 0; i < 90; ++i) { // all of it has moved to where it stays
                hud.update(s, 1.0f / 60.0f), top.update(r, 1.0f / 60.0f);
                over.ui().update(in, size, 1.0f / 60.0f);
            }
            over.ui().draw(list, size);
            const auto& v = list.vertices();
            size_t under = 0;
            bool headingVisible = false, healthVisible = false;
            REQUIRE(v.size() % 6 == 0);
            for (size_t i = 0; i < v.size(); i += 6) {
                if (v[i].params.z > 2.0f || v[i].color.a < 0.1f) continue; // a soft shadow
                vec2 from = v[i].position, to = from;
                for (size_t c = 1; c < 6; ++c) from = glm::min(from, v[i + c].position), to = glm::max(to, v[i + c].position);
                // A compact compass has fewer ticks. Check both occupied HUD regions at every aspect ratio.
                headingVisible |= from.x < size.x * 0.55f && to.x > size.x * 0.45f && to.y < size.y * 0.25f;
                healthVisible |= to.x < size.x * 0.30f && from.y > size.y * 0.75f;
                for (const UiRect& p : panels) {
                    const UiRect overlap = p.intersect({from + vec2(2.0f), glm::max(to - from - vec2(4.0f), vec2(0.0f))});
                    if (!overlap.empty()) {
                        MESSAGE("HUD quad ", i, " from ", from.x, ",", from.y, " to ", to.x, ",", to.y, " behind panel starting at ", p.pos.x, ",", p.pos.y);
                        ++under;
                    }
                }
            }
            CHECK(headingVisible);
            CHECK(healthVisible);
            CHECK(under == 0);
        }
}
