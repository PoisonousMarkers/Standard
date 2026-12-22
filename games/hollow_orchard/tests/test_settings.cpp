#include <doctest/doctest.h>
#include "PlayerSettings.h"

using namespace ho;

TEST_CASE("settings come back as they were written") {
    PlayerSettings s;
    s.music = 0.35f;
    s.mouseSpeed = 1.7f;
    s.flipMouse = true;
    s.viewAngle = 85.0f;
    s.fullScreen = true;
    s.vsync = false;
    s.quality = 0;
    s.interfaceSize = 3;
    CHECK(PlayerSettings::fromJson(s.toJson()) == s);
}

TEST_CASE("a damaged or odd settings file falls back to the defaults") {
    CHECK(PlayerSettings::fromJson("") == PlayerSettings{});
    CHECK(PlayerSettings::fromJson("{\"music\": ") == PlayerSettings{});
    CHECK(PlayerSettings::fromJson("[1, 2]") == PlayerSettings{});
    const PlayerSettings s = PlayerSettings::fromJson(R"({"music": 9, "quality": 1e12, "interfaceSize": -4, "vsync": "no", "mouseSpeed": 0})");
    CHECK(s.music == 1.0f);
    CHECK(s.quality == 3);
    CHECK(s.interfaceSize == 0);
    CHECK(s.vsync);
    CHECK(s.mouseSpeed == 0.2f);
}
