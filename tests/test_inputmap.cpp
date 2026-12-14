// Input actions (InputMap), project settings (project.json) and the physics layer matrix.
#include <doctest/doctest.h>
#include "app/ProjectSettings.h"
#include "input/InputMap.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"
#include <SDL3/SDL_gamepad.h>
#include <filesystem>
#include <nlohmann/json.hpp>

using namespace sd;

TEST_CASE("input map: bindings round-trip through their names") {
    InputBinding b;
    CHECK(InputBinding::parse("key:Space", b));
    CHECK(b == InputBinding::key(SDL_SCANCODE_SPACE));
    CHECK(b.toString() == "key:Space");
    CHECK(InputBinding::parse("mouse:Right", b));
    CHECK(b == InputBinding::mouse(MouseButton::Right));
    CHECK(b.displayName() == "Right Mouse");
    CHECK(InputBinding::parse("pad:a", b));
    CHECK(b == InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH));
    CHECK(b.toString() == "pad:a");
    const InputBinding before = b;
    CHECK_FALSE(InputBinding::parse("key:NoSuchKey", b));
    CHECK_FALSE(InputBinding::parse("wheel:Up", b));
    CHECK(b == before);
}

TEST_CASE("input map: actions are down / pressed / released through any binding") {
    InputMap map;
    map.bind("jump", InputBinding::key(SDL_SCANCODE_SPACE));
    map.bind("jump", InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH));
    map.bind("jump", InputBinding::key(SDL_SCANCODE_SPACE)); // once
    map.bind("fire", InputBinding::mouse(MouseButton::Left));
    REQUIRE(map.find("jump"));
    CHECK(map.find("jump")->bindings.size() == 2);

    Input in;
    in.beginFrame();
    CHECK_FALSE(map.down("jump", in));
    in.onKey(SDL_SCANCODE_SPACE, true);
    CHECK(map.isActionDown("jump", in));
    CHECK(map.isActionPressed("jump", in));
    CHECK_FALSE(map.down("fire", in));
    CHECK_FALSE(map.down("unknown", in));

    // The gamepad going down while Space is held is not a second press.
    in.beginFrame();
    in.onGamepadButton(0, SDL_GAMEPAD_BUTTON_SOUTH, true);
    CHECK(map.down("jump", in));
    CHECK_FALSE(map.pressed("jump", in));

    // Released only when the last binding lets go.
    in.beginFrame();
    in.onKey(SDL_SCANCODE_SPACE, false);
    CHECK(map.down("jump", in));
    CHECK_FALSE(map.released("jump", in));
    in.beginFrame();
    in.onGamepadButton(0, SDL_GAMEPAD_BUTTON_SOUTH, false);
    CHECK(map.released("jump", in));
    CHECK_FALSE(map.down("jump", in));

    in.beginFrame();
    in.onMouseButton(MouseButton::Left, true);
    CHECK(map.pressed("fire", in));

    map.unbind("jump", InputBinding::key(SDL_SCANCODE_SPACE));
    CHECK(map.find("jump")->bindings.size() == 1);
    CHECK(map.remove("fire"));
    CHECK_FALSE(map.remove("fire"));
}

TEST_CASE("input map: JSON keeps the action order and skips unknown bindings") {
    InputMap map;
    map.bind("move_left", InputBinding::key(SDL_SCANCODE_A));
    map.bind("move_left", InputBinding::key(SDL_SCANCODE_LEFT));
    map.add("unbound");
    map.bind("interact", InputBinding::key(SDL_SCANCODE_E));
    nlohmann::ordered_json j;
    map.toJson(j);
    CHECK(j.begin().key() == "move_left");
    CHECK(j["move_left"][1] == "key:Left");

    InputMap back;
    back.fromJson(j);
    CHECK(back == map);

    j["interact"].push_back("key:Bogus");
    std::vector<std::string> errors;
    back.fromJson(j, &errors);
    CHECK(errors.size() == 1);
    CHECK(back.find("interact")->bindings.size() == 1);
}

TEST_CASE("project settings: save / load round trip and partial files") {
    ProjectSettings p;
    p.name = "Relief";
    p.startupScene = "scenes/main.scene.json";
    p.input.bind("jump", InputBinding::key(SDL_SCANCODE_SPACE));
    p.input.bind("jump", InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH));
    p.gravity = {0.0f, -4.0f, 0.0f};
    p.fixedHz = 120.0;
    p.layerNames[4] = "Player";
    p.setLayersCollide(4, 3, false);
    p.render = RenderSettings::forQuality(Quality::Low);
    p.render.renderScale = 0.75f;
    p.busVolumes[1] = 0.4f; // music
    p.tags = {"Hero", "Boss"};

    const std::string path = (std::filesystem::temp_directory_path() / "sd_test_project" / "project.json").string();
    REQUIRE(p.save(path));
    ProjectSettings back;
    REQUIRE(back.load(path));
    CHECK(back == p);
    CHECK(back.name == "Relief");
    CHECK(back.gravity.y == doctest::Approx(-4.0f));
    CHECK_FALSE(back.layersCollide(4, 3));
    CHECK_FALSE(back.layersCollide(3, 4));
    CHECK(back.layersCollide(4, 4));
    CHECK(back.render.quality == Quality::Low);
    CHECK(back.render.renderScale == doctest::Approx(0.75f));
    CHECK(back.input.find("jump")->bindings.size() == 2);
    CHECK(back.busVolumes[1] == doctest::Approx(0.4f));
    CHECK(back.busVolumes[0] == doctest::Approx(1.0f));
    CHECK(back.tags == std::vector<std::string>{"Hero", "Boss"});
    std::filesystem::remove_all(std::filesystem::path(path).parent_path());

    // Missing fields keep the defaults; a missing file loads nothing.
    ProjectSettings partial;
    partial.fromJson(nlohmann::ordered_json::parse(R"({"name": "Only a name"})"));
    CHECK(partial.name == "Only a name");
    CHECK(partial.fixedHz == 60.0);
    CHECK(partial.layersCollide(0, 7));
    ProjectSettings none;
    CHECK_FALSE(none.load(path));
}

TEST_CASE("physics: the layer collision matrix keeps two layers apart") {
    auto drop = [](bool separate) {
        World w;
        PhysicsWorld p(w);
        ProjectSettings project;
        project.setLayersCollide(0, 4, !separate);
        p.setLayerCollisionMatrix(project.collisionMatrix());
        Entity floor = w.create(Transform{{0.0f, -0.5f, 0.0f}});
        w.add<RigidBody>(floor, RigidBody::fixed()); // layer 0 (Default)
        w.add<CollisionShape>(floor, CollisionShape::box({5.0f, 0.5f, 5.0f}));
        Entity ball = w.create(Transform{{0.0f, 1.0f, 0.0f}});
        RigidBody rb;
        rb.layer = 1u << 4;
        w.add<RigidBody>(ball, rb);
        w.add<CollisionShape>(ball, CollisionShape::sphere(0.5f));
        for (int i = 0; i < 90; ++i) p.step(1.0f / 60.0f);
        return w.get<Transform>(ball).position.y;
    };
    CHECK(drop(false) == doctest::Approx(0.5f).epsilon(0.05)); // rests on the floor
    CHECK(drop(true) < -2.0f);                                  // falls through it
}
