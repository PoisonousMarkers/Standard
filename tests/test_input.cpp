#include <doctest/doctest.h>
#include "input/Input.h"

using namespace sd;

TEST_CASE("key edges: pressed and released last exactly one frame") {
    Input in;
    in.beginFrame();
    in.onKey(SDL_SCANCODE_W, true);
    CHECK(in.pressed(SDL_SCANCODE_W));
    CHECK(in.held(SDL_SCANCODE_W));

    in.beginFrame();
    CHECK_FALSE(in.pressed(SDL_SCANCODE_W));
    CHECK(in.held(SDL_SCANCODE_W));

    in.beginFrame();
    in.onKey(SDL_SCANCODE_W, false);
    CHECK(in.released(SDL_SCANCODE_W));
    CHECK_FALSE(in.held(SDL_SCANCODE_W));

    in.beginFrame();
    CHECK_FALSE(in.released(SDL_SCANCODE_W));
}

TEST_CASE("a tap between fixed steps is latched until consumed") {
    Input in;
    in.beginFrame();
    in.onKey(SDL_SCANCODE_SPACE, true);
    in.beginFrame();
    in.onKey(SDL_SCANCODE_SPACE, false);
    CHECK(in.pressedSinceLastStep(SDL_SCANCODE_SPACE));
    in.consumeStepEdges();
    CHECK_FALSE(in.pressedSinceLastStep(SDL_SCANCODE_SPACE));
}

TEST_CASE("a click shorter than a frame is latched until consumed, unless the UI has the mouse") {
    Input in;
    in.beginFrame();
    in.onMouseButton(MouseButton::Left, true);
    in.onMouseButton(MouseButton::Left, false);
    CHECK(in.pressedSinceLastStep(MouseButton::Left));
    CHECK_FALSE(in.pressedSinceLastStep(MouseButton::Right));
    in.beginFrame();
    CHECK(in.pressedSinceLastStep(MouseButton::Left));
    in.blockMouse();
    CHECK_FALSE(in.pressedSinceLastStep(MouseButton::Left));
    in.beginFrame();
    in.consumeStepEdges();
    CHECK_FALSE(in.pressedSinceLastStep(MouseButton::Left));
}

TEST_CASE("a mouse click within one frame is a press, then a release") {
    Input in;
    in.beginFrame();
    in.onMouseButton(MouseButton::Left, true);
    in.onMouseButton(MouseButton::Left, false);
    CHECK(in.pressed(MouseButton::Left));
    CHECK(in.held(MouseButton::Left));

    in.beginFrame();
    CHECK_FALSE(in.pressed(MouseButton::Left));
    CHECK_FALSE(in.held(MouseButton::Left));
    CHECK(in.released(MouseButton::Left));

    in.beginFrame();
    CHECK_FALSE(in.released(MouseButton::Left));

    // Losing the window's focus drops a click that is waiting for its release.
    in.onMouseButton(MouseButton::Left, true);
    in.onMouseButton(MouseButton::Left, false);
    in.onFocusLost();
    in.beginFrame();
    CHECK_FALSE(in.held(MouseButton::Left));
}

TEST_CASE("the mouse scale changes the delta, not the position") {
    Input in;
    in.beginFrame();
    in.onMouseMove({40, 30}, {4, 6});
    in.setMouseScale({2.0f, -0.5f});
    CHECK(in.mouseDelta() == vec2(8, -3));
    CHECK(in.mousePosition() == vec2(40, 30));
}

TEST_CASE("axis combines two keys") {
    Input in;
    in.onKey(SDL_SCANCODE_D, true);
    CHECK(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) == 1.0f);
    in.onKey(SDL_SCANCODE_A, true);
    CHECK(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) == 0.0f);
    in.onFocusLost();
    CHECK_FALSE(in.held(SDL_SCANCODE_D));
}
