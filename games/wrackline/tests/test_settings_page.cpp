// The settings: the file they are kept in, and the page, driven through the scene's UI as the application does it.
#include "SettingsPage.h"
#include <doctest/doctest.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using namespace wl;

namespace {
constexpr u32 kPad = 5;

struct Bench {
    Scene scene;
    Tuning tuning;
    SettingsPage page;
    UiButton* under = nullptr; // on the page that opens this one
    Input in;
    vec2 size{1920.0f, 1080.0f};
    int changes = 0;

    Bench() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        under = &scene.ui().root().add<UiButton>("Settings");
        under->onClick([this] { open(); });
        in.onGamepadAdded(kPad);
        in.onMouseMove({5, 1075}, {0, 0});
        ui().setFocus(under);
        frame();
    }
    UiContext& ui() { return scene.ui(); }
    void open() {
        page.open(scene, tuning, {.changed = [this] { ++changes; }, .keep = false});
    }
    void frame(int n = 1) {
        for (int i = 0; i < n; ++i) {
            ui().update(in, size, 1.0f / 60.0f);
            if (!ui().focused()) ui().setFocus(under); // as the pages under it do
            in.beginFrame();
        }
    }
    void key(Key k, int times = 1) {
        for (int i = 0; i < times; ++i) {
            in.onKey(k, true);
            frame();
            in.onKey(k, false);
            frame();
        }
    }
    void button(GamepadButton b) {
        in.onGamepadButton(kPad, b, true);
        frame();
        in.onGamepadButton(kPad, b, false);
        frame();
    }
    UiNode& row(const std::string& name) {
        UiNode* n = ui().find("settings/" + name);
        REQUIRE_MESSAGE(n, name);
        return *n;
    }
    void click(UiNode& n) {
        const vec2 p = n.clipRect().center();
        in.onMouseMove(p, p - in.mousePosition() + vec2(0.01f));
        frame();
        in.onMouseButton(MouseButton::Left, true);
        frame();
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }
};
} // namespace

TEST_CASE("settings page: every row changes its own number, at once") {
    Bench b;
    b.key(SDL_SCANCODE_RETURN);
    b.frame(12);
    REQUIRE(b.page.visible());
    const ControlSettings& c = b.tuning.controls;
    const ControlSettings was;
    // The first row has the focus, and the keys go down the page.
    b.key(SDL_SCANCODE_RIGHT, 2);
    CHECK(c.sensitivity == doctest::Approx(was.sensitivity + 0.1f));
    b.key(SDL_SCANCODE_DOWN);
    b.key(SDL_SCANCODE_LEFT);
    CHECK(c.aimSensitivity == doctest::Approx(was.aimSensitivity - 0.05f));
    b.key(SDL_SCANCODE_DOWN);
    b.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    CHECK(c.stickSpeed == doctest::Approx(was.stickSpeed + 10.0f));
    b.key(SDL_SCANCODE_DOWN);
    b.button(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(c.invertY);
    CHECK(b.changes == 5);

    using Flag = bool ControlSettings::*;
    for (const auto& [name, flag] : {std::pair<const char*, Flag>{"Press once to sprint", &ControlSettings::sprintToggle}, {"Press once to aim", &ControlSettings::aimToggle},
                                     {"Press once to crouch", &ControlSettings::crouchHold}, {"Camera shake", &ControlSettings::shake}, {"Hints", &ControlSettings::hints}}) {
        CAPTURE(name);
        b.click(b.row(name));
        CHECK(c.*flag != was.*flag);
        // Crouching is pressed once unless it is held.
        CHECK((b.row(name).value() > 0.5f) == (flag == &ControlSettings::crouchHold ? !(c.*flag) : c.*flag));
        b.click(b.row(name));
        CHECK(c.*flag == was.*flag);
    }

    CHECK(b.tuning.camera.fov == 55.0f);
    b.ui().setFocus(&b.row("Field of view"));
    b.key(SDL_SCANCODE_RIGHT, 30);
    CHECK(b.tuning.camera.fov == 70.0f);
    b.key(SDL_SCANCODE_LEFT, 30);
    CHECK(b.tuning.camera.fov == 50.0f);
    b.ui().setFocus(&b.row("Volume"));
    b.key(SDL_SCANCODE_LEFT);
    CHECK(c.volume == doctest::Approx(was.volume - 0.05f));
}

TEST_CASE("settings page: it opens over another page, keeps the focus, and gives it back") {
    for (const vec2 size : {vec2(1280, 720), vec2(1920, 1080), vec2(2560, 1080)}) {
        Bench b;
        b.size = size;
        b.open();
        // Added later, it would otherwise lie over it.
        UiPanel& late = b.ui().root().add<UiPanel>();
        late.layout.absolute = true;
        late.setSize(percent(100), percent(100));
        for (int turn = 0; turn < 3; ++turn) { // the third time over: nothing of the last is left
            b.page.close();
            b.frame(12);
            CHECK(b.ui().focused() == b.under);
            b.open();
            b.frame(12);
            REQUIRE(b.page.visible());
            CHECK(b.ui().focused() == &b.row("Look speed"));
        }
        for (const char* name : {"Look speed", "Volume", "Press once to crouch", "Field of view", "done"}) { // all of it on the screen
            CAPTURE(name);
            const UiRect r = b.row(name).screenRect();
            CHECK(r.pos.x >= 0.0f);
            CHECK(r.pos.y >= 0.0f);
            CHECK(r.max().x <= size.x);
            CHECK(r.max().y <= size.y);
            CHECK(b.ui().hitTest(r.center()) == &b.row(name));
        }
        // The page under it takes the focus when nobody has it: not from this one.
        b.ui().setFocus(nullptr);
        b.frame(3);
        CHECK(b.ui().focused() == &b.row("Look speed"));
        b.key(SDL_SCANCODE_ESCAPE);
        CHECK_FALSE(b.page.visible());
        b.frame(12);
        CHECK(b.ui().focused() == b.under);
        b.open();
        b.frame(12);
        b.click(b.row("done"));
        CHECK_FALSE(b.page.visible());
        b.open();
        b.frame(12);
        b.button(SDL_GAMEPAD_BUTTON_EAST);
        CHECK_FALSE(b.page.visible());
    }
}

TEST_CASE("settings page: it shows the values there are, and takes more parts") {
    Bench b;
    b.tuning.controls.stickSpeed = 240.0f;
    b.tuning.controls.aimToggle = true;
    float grain = 0.3f;
    b.page.add("show", "Picture", [&grain](SettingsRows& rows) { rows.slider("Grain", "", 0.0f, 1.0f, 0.1f, 0, grain, [&grain](float v) { grain = v; }); });
    b.open();
    b.frame(12);
    CHECK(b.row("Stick speed").value() == 240.0f);
    CHECK(b.row("Press once to aim").value() == 1.0f);
    CHECK(b.row("Press once to sprint").value() == 0.0f);
    CHECK(b.row("Grain").value() == doctest::Approx(0.3f));
    b.ui().setFocus(&b.row("Grain"));
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(grain == doctest::Approx(0.4f));
    CHECK(b.changes == 1);
}

TEST_CASE("settings.json: everything on the page is kept, and nothing else is touched") {
    Tuning a;
    ControlSettings& c = a.controls;
    c = {.sensitivity = 1.4f, .aimSensitivity = 0.5f, .stickSpeed = 260.0f, .invertY = true, .sprintToggle = true, .crouchHold = true, .aimToggle = true, .shake = false, .volume = 0.35f};
    a.camera.fov = 63.0f;
    a.move.jogSpeed = 9.0f; // of the live panel: not a setting
    const std::string text = writeSettings(a, R"({"Graphics": {"Shadows": 2}, "Controls": {"Volume": 1}})");
    CHECK(Json::parse(text)["Graphics"]["Shadows"] == 2); // somebody else's
    CHECK_FALSE(Json::parse(text).contains("Movement"));

    Tuning b;
    REQUIRE(readSettings(b, text));
    CHECK(writeTuning(b, "movement") != writeTuning(a, "movement"));
    CHECK(b.move.jogSpeed == Tuning{}.move.jogSpeed);
    a.move.jogSpeed = b.move.jogSpeed;
    CHECK(writeTuning(b, "movement") == writeTuning(a, "movement"));

    // The file of before there was a page: two numbers.
    Tuning old;
    REQUIRE(readSettings(old, R"({"Controls": {"Mouse Sensitivity": 2, "Volume": 0.5}})"));
    CHECK(old.controls.sensitivity == 2.0f);
    CHECK(old.controls.volume == 0.5f);
    CHECK(old.controls.stickSpeed == Tuning{}.controls.stickSpeed);
    CHECK(old.camera.fov == 55.0f);

    // Out of range, other numbers of the game, and nonsense.
    REQUIRE(readSettings(old, R"({"Camera": {"Field Of View": 120, "Distance": 5}, "Movement": {"Jog Speed": 9}})"));
    CHECK(old.camera.fov == 70.0f);
    CHECK(old.camera.distance == Tuning{}.camera.distance);
    CHECK(old.move.jogSpeed == Tuning{}.move.jogSpeed);
    std::string error;
    for (const char* bad : {"", "{", "[]", "3"}) {
        CHECK_FALSE(readSettings(old, bad, &error));
        CHECK(error.find("settings.json") != std::string::npos);
        Tuning again;
        CHECK(readSettings(again, writeSettings(a, bad))); // written anew
        CHECK(again.camera.fov == 63.0f);
    }
}

TEST_CASE("settings.json: the names are those of movement.json") {
    std::ifstream in(std::string(WL_DATA_DIR) + "/movement.json");
    std::stringstream s;
    s << in.rdbuf();
    const Json j = Json::parse(s.str());
    for (const std::string& name : settingNames()) {
        CAPTURE(name);
        CHECK((j["Controls"].contains(name) || j["Camera"].contains(name)));
    }
    CHECK(settingNames().size() == j["Controls"].size() + 1); // and the field of view
}
