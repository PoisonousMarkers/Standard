// Faults found by playing the joined game with one device at a time and by a monkey (HuntTest.h),
// each as it was made to happen, where no screen is needed for it.
#include "Campaign.h"
#include "TownFiles.h"
#include "input/Input.h"
#include "save/SaveSystem.h"
#include "ui/UiContext.h"
#include "ui/UiWidgets.h"
#include <doctest/doctest.h>
#include <filesystem>

using namespace sd;

namespace {

constexpr u32 kPad = 5;

// A page with buttons, driven as the application does it.
struct Page {
    UiContext ui;
    Input in;
    Page() { in.beginFrame(); }
    void frame() {
        ui.update(in, {1920.0f, 1080.0f}, 1.0f / 60.0f);
        in.beginFrame();
    }
    UiButton& button(const char* text, vec2 at) {
        UiButton& b = ui.root().add<UiButton>(text);
        b.layout.absolute = true;
        b.anchorTo(anchor::TopLeft, at).setSize(px(200.0f), px(60.0f));
        return b;
    }
    void click() {
        in.onMouseButton(MouseButton::Left, true);
        frame();
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }
};

} // namespace

TEST_CASE("a key or a gamepad's button that goes down and up within one frame is a press, then a release") {
    Input in;
    in.beginFrame();
    in.onKey(SDL_SCANCODE_ESCAPE, true);
    in.onKey(SDL_SCANCODE_ESCAPE, false);
    in.onGamepadButton(kPad, SDL_GAMEPAD_BUTTON_START, true);
    in.onGamepadButton(kPad, SDL_GAMEPAD_BUTTON_START, false);
    CHECK(in.pressed(SDL_SCANCODE_ESCAPE));
    CHECK(in.pressed(SDL_GAMEPAD_BUTTON_START));
    in.beginFrame();
    CHECK_FALSE(in.held(SDL_SCANCODE_ESCAPE));
    CHECK_FALSE(in.held(SDL_GAMEPAD_BUTTON_START));
    CHECK(in.released(SDL_SCANCODE_ESCAPE));
    CHECK(in.released(SDL_GAMEPAD_BUTTON_START));
    in.beginFrame();
    CHECK_FALSE(in.released(SDL_SCANCODE_ESCAPE));
    CHECK_FALSE(in.released(SDL_GAMEPAD_BUTTON_START));

    // Up and down again within one frame, while it was held: it goes on being held.
    in.onKey(SDL_SCANCODE_W, true);
    in.beginFrame();
    in.onKey(SDL_SCANCODE_W, false);
    in.onKey(SDL_SCANCODE_W, true);
    in.beginFrame();
    CHECK(in.held(SDL_SCANCODE_W));
}

TEST_CASE("losing the window is no release: X that was held doesn't reload, D-pad down doesn't use a bandage") {
    Input in;
    in.beginFrame();
    in.onGamepadButton(kPad, SDL_GAMEPAD_BUTTON_WEST, true);
    in.onKey(SDL_SCANCODE_4, true);
    in.beginFrame();
    in.onFocusLost();
    CHECK_FALSE(in.held(SDL_GAMEPAD_BUTTON_WEST));
    CHECK_FALSE(in.released(SDL_GAMEPAD_BUTTON_WEST));
    CHECK_FALSE(in.released(SDL_SCANCODE_4));
}

TEST_CASE("with a gamepad in the hand a new page shows what has the focus") {
    Page p;
    p.ui.setFocus(&p.button("Continue", {0, 0}));
    p.frame();
    CHECK_FALSE(p.ui.focusVisible()); // nobody has touched anything yet
    p.in.onGamepadButton(kPad, SDL_GAMEPAD_BUTTON_EAST, true); // as on the page before
    p.frame();
    CHECK(p.ui.focusVisible());
    p.in.onMouseMove({500.0f, 500.0f}, {5.0f, 0.0f});
    p.frame();
    CHECK_FALSE(p.ui.focusVisible());
}

TEST_CASE("the second click of a double click is not for what came up under it") {
    Page p;
    int settings = 0;
    UiButton &under = p.button("Settings", {100, 100}), &over = p.button("Done", {100, 100});
    under.onClick([&] { ++settings; });
    over.onClick([&] { over.setVisible(false); });
    p.in.onMouseMove({150.0f, 130.0f}, {1.0f, 0.0f});
    p.frame();
    p.click();
    REQUIRE_FALSE(over.visible());
    p.click();
    CHECK(settings == 0);
    for (int i = 0; i < 30; ++i) p.frame();
    p.click(); // a press of its own
    CHECK(settings == 1);
    p.click(); // twice on the same thing is twice
    CHECK(settings == 2);
}

TEST_CASE("the game knows that its last save failed, also for the page after") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "wrackline-hunt-unsaved";
    fs::remove_all(dir);
    SaveSystem saves(dir.string());
    wl::TownFiles f = wl::shippedTown();
    wl::Campaign game(saves, {std::move(f.items), std::move(f.data), wl::RaidRules{}});
    REQUIRE(game.startNew());
    CHECK_FALSE(game.unsaved());
    const fs::path temp = saves.pathOf(wl::Campaign::kSlot) + ".tmp"; // where a save is written first: a full disk
    fs::create_directories(temp / "x");
    CHECK_FALSE(game.save());
    CHECK(game.unsaved());
    fs::remove_all(temp);
    CHECK(game.save());
    CHECK_FALSE(game.unsaved());
    fs::remove_all(dir);
}
