#include <doctest/doctest.h>
#include "render/MeshLibrary.h"
#include "render/Renderer.h"
#include "scene/SceneFile.h"
#include <cstdio>
#include <filesystem>
#include <nlohmann/json.hpp>

using namespace sd;

namespace {

// A game component that refers to another entity.
struct Follow {
    Entity target = kNullEntity;
    float distance = 2.0f;
};

void registerFollow() { reflect<Follow>("Follow").field("Target", &Follow::target).field("Distance", &Follow::distance); }

// Real meshes need a GPU. Scene files only compare and name the pointers, so a
// MeshRef to storage that is never used as a Mesh is enough.
MeshRef fakeMesh(int slot) {
    alignas(Mesh) static unsigned char storage[2][sizeof(Mesh)];
    return MeshRef(reinterpret_cast<Mesh*>(storage[slot]), [](Mesh*) {});
}

struct Fixture {
    World world;
    Entity root, child, grandchild, follower;

    Fixture() {
        registerFollow();
        // Leave holes and a recycled id, like a world that has been edited for a while.
        Entity junk1 = world.create();
        root = world.create(Transform{{1, 2, 3}}, "Root");
        Entity junk2 = world.create();
        world.destroyImmediate(junk1);
        world.destroyImmediate(junk2);
        child = world.create(Transform{{0, 1, 0}, glm::angleAxis(0.5f, vec3(0, 1, 0)), vec3(2.0f)}, "Child");
        grandchild = world.create("Grandchild");
        follower = world.create("Follower");
        world.setParent(child, root, false);
        world.setParent(grandchild, child, false);
        world.add<Follow>(follower, Follow{grandchild, 3.5f});
        world.add<PointLightComponent>(child).intensity = 4.0f;
    }
};

size_t countEntities(const World& w) {
    size_t n = 0;
    for (Entity e : w.registry().view<Entity>()) n += w.valid(e) ? 1 : 0;
    return n;
}

} // namespace

TEST_CASE("a scene round-trips through JSON with the same entity ids") {
    Fixture f;
    MeshLibrary meshes;
    meshes.add("rock", fakeMesh(0));
    SerializeContext ctx{.meshes = &meshes};
    f.world.add<MeshRenderer>(f.root, meshes.get("rock"), Material{{1.0f, 0.5f, 0.25f, 1.0f}, vec3(0.1f), true}, false);

    Entity doomed = f.world.create("Doomed");
    f.world.destroy(doomed); // pending: must not be saved

    SceneSettings settings;
    settings.sceneType = "LanternLevel";
    settings.environment.fog = true;
    settings.environment.fogColor = {0.2f, 0.3f, 0.4f};
    settings.environment.fogEnd = 80.0f;
    settings.camera.position = {4, 5, 6};
    settings.camera.rotation = glm::angleAxis(0.3f, vec3(1, 0, 0));
    settings.camera.fovY = 1.2f;

    std::string text = sceneToString(f.world, settings, ctx);
    CHECK(text.find("Doomed") == std::string::npos);
    CHECK(text.find("PreviousTransform") == std::string::npos);
    CHECK(text.find("\"Position\": [1, 2, 3]") != std::string::npos); // short arrays stay on one line

    World loaded;
    SceneSettings loadedSettings;
    SceneResult r = sceneFromString(text, loaded, &loadedSettings, ctx);
    REQUIRE_MESSAGE(r.ok(), r.error);
    CHECK(r.entities.size() == 4);
    CHECK(r.roots.size() == 2); // Root and Follower
    CHECK(countEntities(loaded) == 4);

    // Same ids, so handles held by game code and Entity fields still work.
    for (Entity e : {f.root, f.child, f.grandchild, f.follower}) REQUIRE(loaded.valid(e));
    CHECK_FALSE(loaded.valid(doomed));
    CHECK(loaded.get<Name>(f.root).value == "Root");
    CHECK(loaded.parent(f.child) == f.root);
    CHECK(loaded.parent(f.grandchild) == f.child);
    CHECK(loaded.parent(f.root) == kNullEntity);
    CHECK(loaded.get<Follow>(f.follower).target == f.grandchild);
    CHECK(loaded.get<Follow>(f.follower).distance == 3.5f);

    const Transform& t = loaded.get<Transform>(f.child);
    CHECK(t.position == vec3(0, 1, 0));
    CHECK(t.rotation == f.world.get<Transform>(f.child).rotation);
    CHECK(t.scale == vec3(2.0f));
    // Like World::create: a PreviousTransform that matches, so nothing smears on the first frame.
    REQUIRE(loaded.has<PreviousTransform>(f.child));
    CHECK(loaded.get<PreviousTransform>(f.child).value.position == vec3(0, 1, 0));
    CHECK(loaded.get<PointLightComponent>(f.child).intensity == 4.0f);

    const MeshRenderer& mr = loaded.get<MeshRenderer>(f.root);
    CHECK(mr.mesh == meshes.get("rock"));
    CHECK(mr.material.color == vec4(1.0f, 0.5f, 0.25f, 1.0f));
    CHECK(mr.material.emissive == vec3(0.1f));
    CHECK(mr.material.unlit);
    CHECK_FALSE(mr.visible);

    CHECK(loadedSettings.sceneType == "LanternLevel");
    CHECK(loadedSettings.environment.fog);
    CHECK(loadedSettings.environment.fogColor == settings.environment.fogColor);
    CHECK(loadedSettings.environment.fogEnd == 80.0f);
    CHECK(loadedSettings.environment.ambient == settings.environment.ambient);
    CHECK(loadedSettings.camera.position == vec3(4, 5, 6));
    CHECK(loadedSettings.camera.rotation == settings.camera.rotation);
    CHECK(loadedSettings.camera.fovY == 1.2f);

    // Saving what was loaded gives the same text: stable order, nothing lost.
    CHECK(sceneToString(loaded, loadedSettings, ctx) == text);

    SUBCASE("entities are written in id order") {
        Json j = Json::parse(text);
        REQUIRE(j["entities"].size() == 4);
        for (size_t i = 1; i < j["entities"].size(); ++i)
            CHECK(j["entities"][i - 1]["id"].get<unsigned>() < j["entities"][i]["id"].get<unsigned>());
        CHECK(j["format"] == "standard.scene");
        CHECK(j["version"] == 1);
    }

    SUBCASE("a cleared world still takes the saved ids (Play, Stop, Play again)") {
        loaded.clear();
        REQUIRE(sceneFromJson(sceneToJson(f.world, settings, ctx), loaded, nullptr, ctx).ok());
        CHECK(loaded.valid(f.grandchild));
        CHECK(loaded.get<Follow>(f.follower).target == f.grandchild);
    }
}

TEST_CASE("loading into a world that has entities remaps ids and references") {
    Fixture f;
    Json scene = sceneToJson(f.world);

    World target;
    std::vector<Entity> existing;
    for (int i = 0; i < 6; ++i) existing.push_back(target.create("Existing"));

    SceneResult r = sceneFromJson(scene, target);
    REQUIRE_MESSAGE(r.ok(), r.error);
    REQUIRE(r.entities.size() == 4);
    CHECK(countEntities(target) == 10);
    for (Entity e : r.entities)
        CHECK(std::find(existing.begin(), existing.end(), e) == existing.end());
    for (Entity e : existing) CHECK(target.get<Name>(e).value == "Existing");

    Entity root = target.findByName("Root");
    Entity child = target.findByName("Child");
    Entity grandchild = target.findByName("Grandchild");
    Entity follower = target.findByName("Follower");
    REQUIRE(target.valid(root));
    REQUIRE(target.valid(follower));
    CHECK(root != f.root); // that id was taken
    CHECK(target.parent(child) == root);
    CHECK(target.parent(grandchild) == child);
    CHECK(target.get<Follow>(follower).target == grandchild);
    CHECK(r.roots.size() == 2);
    CHECK(target.has<PreviousTransform>(grandchild));
}

TEST_CASE("an entity and its descendants can be copied and instantiated") {
    Fixture f;
    // The follower points into the subtree from outside; the grandchild points out of it.
    f.world.add<Follow>(f.grandchild, Follow{f.follower, 1.0f});
    Entity scenery = f.world.create("Scenery");
    f.world.setParent(f.root, scenery, false);

    Json clip = entitiesToJson(f.world, {f.child, f.grandchild}); // listing a descendant too changes nothing
    REQUIRE(clip["entities"].size() == 2);

    size_t before = countEntities(f.world);
    SceneResult r = instantiate(f.world, clip);
    REQUIRE_MESSAGE(r.ok(), r.error);
    CHECK(countEntities(f.world) == before + 2);
    REQUIRE(r.roots.size() == 1);

    Entity copy = r.roots[0];
    CHECK(copy != f.child);
    CHECK(f.world.get<Name>(copy).value == "Child");
    CHECK(f.world.parent(copy) == f.root); // a duplicate stays under the same parent
    CHECK(f.world.get<PointLightComponent>(copy).intensity == 4.0f);
    CHECK(f.world.get<Transform>(copy).scale == vec3(2.0f));

    std::vector<Entity> kids = f.world.children(copy);
    REQUIRE(kids.size() == 1);
    CHECK(kids[0] != f.grandchild);
    CHECK(f.world.get<Name>(kids[0]).value == "Grandchild");
    CHECK(f.world.get<Follow>(kids[0]).target == f.follower); // outside reference kept
    CHECK(f.world.has<PreviousTransform>(kids[0]));

    // The originals are untouched.
    CHECK(f.world.children(f.child) == std::vector<Entity>{f.grandchild});
    CHECK(f.world.get<Follow>(f.follower).target == f.grandchild);

    SUBCASE("a whole subtree from the top") {
        SceneResult all = instantiateFromString(f.world, entitiesToString(f.world, {f.root}));
        REQUIRE(all.ok());
        CHECK(all.roots.size() == 1);
        CHECK(all.entities.size() == 5); // root, child, grandchild + the copies made above
    }

    SUBCASE("pasting into another world drops references that lead nowhere") {
        World other;
        other.create("Existing");
        SceneResult pasted = instantiate(other, clip);
        REQUIRE(pasted.ok());
        REQUIRE(pasted.roots.size() == 1);
        CHECK(other.parent(pasted.roots[0]) == kNullEntity);
        CHECK_FALSE(other.has<Parent>(pasted.roots[0]));
        Entity kid = other.children(pasted.roots[0]).at(0);
        CHECK(other.get<Follow>(kid).target == kNullEntity);
    }
}

TEST_CASE("components the build doesn't know survive a load and re-save") {
    registerFollow();
    const char* text = R"({
      "format": "standard.scene", "version": 1,
      "entities": [
        {"id": 3, "components": {
          "Name": {"Value": "Chest"},
          "Transform": {"Position": [1, 0, 0]},
          "Inventory": {"slots": 12, "items": ["key", "note"]}
        }},
        {"id": 7, "components": {"Follow": {"Target": 3}}}
      ]
    })";
    World world;
    SceneResult r = sceneFromString(text, world);
    REQUIRE_MESSAGE(r.ok(), r.error);

    Entity chest = static_cast<Entity>(3);
    REQUIRE(world.valid(chest));
    CHECK(world.get<Name>(chest).value == "Chest");
    CHECK(world.get<Transform>(chest).position == vec3(1, 0, 0));
    CHECK(world.get<Transform>(chest).scale == vec3(1.0f)); // missing fields keep defaults
    REQUIRE(world.has<UnknownComponents>(chest));
    CHECK(world.get<UnknownComponents>(chest).json.count("Inventory") == 1);
    // An entity without a Transform in the file still gets one.
    CHECK(world.has<Transform>(static_cast<Entity>(7)));
    CHECK(world.get<Follow>(static_cast<Entity>(7)).target == chest);

    Json saved = sceneToJson(world);
    REQUIRE(saved["entities"].size() == 2);
    const Json& comps = saved["entities"][0]["components"];
    REQUIRE(comps.contains("Inventory"));
    CHECK(comps["Inventory"]["slots"] == 12);
    CHECK(comps["Inventory"]["items"] == Json::array({"key", "note"}));
    CHECK_FALSE(comps.contains("UnknownComponents"));

    // And through a copy for Play mode.
    World play;
    REQUIRE(sceneFromJson(saved, play).ok());
    CHECK(sceneToJson(play) == saved);
}

TEST_CASE("unusable files give an error and leave the world alone") {
    World world;
    Entity keep = world.create("Keep");

    auto fails = [&](const std::string& text) {
        SceneSettings settings;
        settings.sceneType = "Untouched";
        SceneResult r = sceneFromString(text, world, &settings);
        CHECK_FALSE(r.ok());
        CHECK_FALSE(r.error.empty());
        CHECK(r.entities.empty());
        CHECK(settings.sceneType == "Untouched");
        CHECK(countEntities(world) == 1);
        return r.error;
    };

    CHECK(fails("").find("invalid JSON") != std::string::npos);
    CHECK(fails("{\"format\": \"standard.scene\", ").find("invalid JSON") != std::string::npos);
    fails("[1, 2, 3]");
    fails("42");
    fails(R"({"entities": []})");                                   // no format
    fails(R"({"format": "something.else", "entities": []})");
    fails(R"({"format": "standard.scene", "entities": {"a": 1}})"); // not an array
    fails(R"({"format": "standard.scene", "entities": [1, 2]})");
    CHECK(fails(R"({"format": "standard.scene", "version": 99, "entities": []})").find("newer") != std::string::npos);
    CHECK_FALSE(instantiateFromString(world, "not json").ok());
    CHECK_FALSE(loadSceneFile("does/not/exist.scene", world).ok());
    CHECK(world.valid(keep));

    SUBCASE("odd but readable content loads what it can") {
        World w;
        SceneResult r = sceneFromString(R"({"format": "standard.scene", "entities": [
            {"id": 1, "components": {"Transform": {"Position": "left", "Scale": [2, 2, 2]}, "Parent": {"Entity": 99}}},
            {"components": {"Name": 5}},
            {"id": 1}
        ]})", w);
        REQUIRE_MESSAGE(r.ok(), r.error);
        CHECK(r.entities.size() == 3);
        Entity e = static_cast<Entity>(1);
        CHECK(w.get<Transform>(e).position == vec3(0.0f));
        CHECK(w.get<Transform>(e).scale == vec3(2.0f));
        CHECK_FALSE(w.has<Parent>(e)); // the parent doesn't exist
    }
}

TEST_CASE("meshes are saved by name") {
    MeshLibrary meshes;
    meshes.add("rock", fakeMesh(0));
    World world;
    Entity named = world.create("Named");
    Entity unnamed = world.create("Unnamed");
    Entity none = world.create("None");
    world.add<MeshRenderer>(named).mesh = meshes.get("rock");
    world.add<MeshRenderer>(unnamed).mesh = fakeMesh(1); // not in the library
    world.add<MeshRenderer>(none);

    auto meshName = [](const Json& scene, size_t i) {
        return scene["entities"][i]["components"]["MeshRenderer"]["Mesh"].get<std::string>();
    };
    Json withLibrary = sceneToJson(world, {}, {.meshes = &meshes});
    CHECK(meshName(withLibrary, 0) == "rock");
    CHECK(meshName(withLibrary, 1) == "");
    CHECK(meshName(withLibrary, 2) == "");
    CHECK(meshName(sceneToJson(world), 0) == ""); // no library

    SUBCASE("an unknown name loads as no mesh") {
        MeshLibrary empty;
        World loaded;
        REQUIRE(sceneFromJson(withLibrary, loaded, nullptr, {.meshes = &empty}).ok());
        CHECK(loaded.get<MeshRenderer>(named).mesh == nullptr);
        World noLibrary;
        REQUIRE(sceneFromJson(withLibrary, noLibrary).ok());
        CHECK(noLibrary.get<MeshRenderer>(named).mesh == nullptr);
    }
}

TEST_CASE("scenes save to and load from files") {
    Fixture f;
    SceneSettings settings;
    settings.sceneType = "FileTest";
    std::string path = (std::filesystem::temp_directory_path() / "sd_test_scene.scene").string();

    SceneResult saved = saveSceneFile(path, f.world, settings);
    REQUIRE_MESSAGE(saved.ok(), saved.error);
    CHECK_FALSE(std::filesystem::exists(path + ".tmp"));

    World loaded;
    SceneSettings loadedSettings;
    SceneResult r = loadSceneFile(path, loaded, &loadedSettings);
    REQUIRE_MESSAGE(r.ok(), r.error);
    CHECK(loadedSettings.sceneType == "FileTest");
    CHECK(sceneToString(loaded, loadedSettings) == sceneToString(f.world, settings));
    std::remove(path.c_str());

    CHECK_FALSE(saveSceneFile("no/such/folder/x.scene", f.world).ok());
}

TEST_CASE("environment and post-processing round trip; old camelCase keys still load") {
    World w;
    SceneSettings s;
    s.environment.fogDensity = 0.07f;
    s.environment.falloff = LightFalloff::Smooth;
    s.environment.post.exposure = -1.5f;
    s.environment.post.tonemapper = Tonemapper::ACES;
    s.environment.post.shadowTint = {0.1f, 0.2f, 0.3f};
    std::string text = sceneToString(w, s);

    World w2;
    SceneSettings back;
    REQUIRE(sceneFromString(text, w2, &back).ok());
    CHECK(back.environment.fogDensity == doctest::Approx(0.07f));
    CHECK(back.environment.falloff == LightFalloff::Smooth);
    CHECK(back.environment.post.exposure == doctest::Approx(-1.5f));
    CHECK(back.environment.post.tonemapper == Tonemapper::ACES);
    CHECK(back.environment.post.shadowTint.z == doctest::Approx(0.3f));

    World w3;
    SceneSettings old;
    const char* legacy = R"({"format":"standard.scene","version":1,"environment":{"clearColor":[0.1,0.2,0.3],"fog":true,"fogEnd":42},"entities":[]})";
    REQUIRE(sceneFromString(legacy, w3, &old).ok());
    CHECK(old.environment.clearColor.y == doctest::Approx(0.2f));
    CHECK(old.environment.fog);
    CHECK(old.environment.fogEnd == doctest::Approx(42.0f));
}

TEST_CASE("scene files keep the sibling order") {
    World w;
    Entity parent = w.create("parent");
    Entity a = w.create("a"), b = w.create("b"), c = w.create("c");
    for (Entity e : {a, b, c}) w.setParent(e, parent, false);
    w.setSiblingIndex(c, 0);
    w.setSiblingIndex(parent, 0);

    World loaded;
    REQUIRE(sceneFromString(sceneToString(w), loaded));
    std::vector<std::string> names;
    for (Entity e : loaded.children(loaded.findByName("parent"))) names.push_back(loaded.get<Name>(e).value);
    CHECK(names == std::vector<std::string>{"c", "a", "b"});
}

TEST_CASE("the prefab link of an instance root is saved with the scene") {
    World world;
    Entity instance = world.create(Transform{{4, 0, 2}}, "Crate");
    world.add<PrefabInstance>(instance, PrefabInstance{"prefabs/crate.prefab.json"});
    Entity part = world.create("Lid");
    world.setParent(part, instance, false);

    const ComponentInfo* info = components().find<PrefabInstance>();
    REQUIRE(info != nullptr);
    CHECK(info->name == "PrefabInstance");
    CHECK_FALSE(info->inAddMenu); // set by the editor's prefab commands, not by hand

    World loaded;
    REQUIRE(sceneFromString(sceneToString(world), loaded).ok());
    Entity root = loaded.findByName("Crate");
    REQUIRE(root != kNullEntity);
    REQUIRE(loaded.has<PrefabInstance>(root));
    CHECK(loaded.get<PrefabInstance>(root).source == "prefabs/crate.prefab.json");
    CHECK_FALSE(loaded.has<PrefabInstance>(loaded.findByName("Lid")));

    // A copy of the instance (duplicate, paste) is an instance of the same prefab.
    SceneResult copy = instantiate(loaded, entitiesToJson(loaded, {root}));
    REQUIRE(copy.ok());
    REQUIRE(copy.roots.size() == 1);
    CHECK(loaded.get<PrefabInstance>(copy.roots[0]).source == "prefabs/crate.prefab.json");
}

TEST_CASE("prefab instance parts and overrides round trip through scene files") {
    World world;
    Entity other = world.create("Door");
    Entity instance = world.create(Transform{{1, 0, 0}}, "Crate");
    Entity lid = world.create("Lid");
    Entity hinge = world.create("Hinge");
    world.setParent(lid, instance, false);
    world.setParent(hinge, lid, false);
    PrefabInstance link;
    link.source = "prefabs/crate.prefab.json";
    link.parts = {{"0", lid}, {"0/0", hinge}};
    link.overrides = {
        {"0", "MeshRenderer", "Color", "[1,0,0,1]"},
        {"0/0", "Transform", "Position", "[0,2,0]"},
        {"", "PointLight", "", "null"},
        {"0", "Door", "Target", "{\"$entity\":" + std::to_string(entt::to_integral(other)) + "}"},
        {"0", "Door", "Other", "{\"$part\":\"0/0\"}"},
    };
    world.add<PrefabInstance>(instance, link);

    const std::string text = sceneToString(world);
    CHECK(text.find("\"Overrides\"") != std::string::npos);
    CHECK(text.find("\"Parts\"") != std::string::npos);

    // Into an empty world: same ids, same values.
    World loaded;
    REQUIRE(sceneFromString(text, loaded).ok());
    Entity root = loaded.findByName("Crate");
    REQUIRE(root != kNullEntity);
    const PrefabInstance& got = loaded.get<PrefabInstance>(root);
    CHECK(got.source == link.source);
    REQUIRE(got.parts.size() == 2);
    CHECK(got.parts[0].path == "0");
    CHECK(got.parts[0].entity == loaded.findByName("Lid"));
    CHECK(got.parts[1].path == "0/0");
    CHECK(got.parts[1].entity == loaded.findByName("Hinge"));
    REQUIRE(got.overrides.size() == link.overrides.size());
    for (size_t i = 0; i < link.overrides.size(); ++i) {
        CHECK(got.overrides[i].target == link.overrides[i].target);
        CHECK(got.overrides[i].component == link.overrides[i].component);
        CHECK(got.overrides[i].key == link.overrides[i].key);
        CHECK(Json::parse(got.overrides[i].value) == Json::parse(link.overrides[i].value));
    }

    // Saving again gives the same text.
    CHECK(sceneToString(loaded) == text);

    // A copy (paste / duplicate) points its parts at the copies; outside references are kept.
    SceneResult copy = instantiate(loaded, entitiesToJson(loaded, {root}));
    REQUIRE(copy.ok());
    REQUIRE(copy.roots.size() == 1);
    const PrefabInstance& copied = loaded.get<PrefabInstance>(copy.roots[0]);
    REQUIRE(copied.parts.size() == 2);
    CHECK(copied.parts[0].entity != got.parts[0].entity);
    CHECK(loaded.parent(copied.parts[0].entity) == copy.roots[0]);
    CHECK(loaded.parent(copied.parts[1].entity) == copied.parts[0].entity);
    REQUIRE(copied.overrides.size() == link.overrides.size());
    CHECK(Json::parse(copied.overrides[3].value)["$entity"].get<u32>() == entt::to_integral(loaded.findByName("Door")));
    CHECK(copied.overrides[4].value == got.overrides[4].value);

    // Scenes written before overrides existed still load (no parts, no overrides).
    World old;
    REQUIRE(sceneFromString(R"({"format":"standard.scene","version":1,"entities":[{"id":0,"components":{"Name":{"Value":"Old"},"PrefabInstance":{"Source":"a.prefab.json"}}}]})", old).ok());
    const PrefabInstance& oldLink = old.get<PrefabInstance>(old.findByName("Old"));
    CHECK(oldLink.source == "a.prefab.json");
    CHECK(oldLink.parts.empty());
    CHECK(oldLink.overrides.empty());
}

TEST_CASE("MeshRenderer saves its texture maps by path and loads them through the context") {
    World world;
    Entity e = world.create("Wall");
    world.add<MeshRenderer>(e);
    const ComponentInfo* info = components().find<MeshRenderer>();
    REQUIRE(info);
    Json out = Json::object();
    info->toJson(&world.get<MeshRenderer>(e), out, SerializeContext{});
    for (const MaterialMap& map : materialMaps()) {
        REQUIRE(out.contains(map.key));
        CHECK(out[map.key] == ""); // no texture: an empty path
    }
    CHECK(out.contains("Roughness")); // the fields are still there

    // Loading asks the context for each named map, as colour (sRGB) or data.
    std::vector<std::pair<std::string, bool>> asked;
    SerializeContext ctx;
    ctx.loadTexture = [&](const std::string& path, bool srgb) {
        asked.push_back({path, srgb});
        return TextureRef{};
    };
    Json in = out;
    in["Albedo Map"] = "textures/bricks.png";
    in["Normal Map"] = "textures/bricks_normal.png";
    in["Roughness"] = 0.25f;
    MeshRenderer loaded;
    info->fromJson(&loaded, in, ctx);
    CHECK(loaded.material.roughness == doctest::Approx(0.25f));
    REQUIRE(asked.size() == 2);
    CHECK(asked[0] == std::pair<std::string, bool>{"textures/bricks.png", true});
    CHECK(asked[1] == std::pair<std::string, bool>{"textures/bricks_normal.png", false});
    CHECK(!loaded.material.albedo); // the loader found nothing: no texture
}

TEST_CASE("tag and layer components round-trip and can be looked up") {
    World w;
    Entity guard = w.create("Guard");
    Entity crate = w.create("Crate");
    Entity other = w.create("Other");
    w.add<EntityTag>(guard, EntityTag{"Enemy"});
    w.add<EntityLayer>(guard, EntityLayer{5});
    w.add<EntityTag>(other, EntityTag{"Enemy"});
    w.add<EntityLayer>(crate, EntityLayer{2});
    CHECK(w.findAllByTag("Enemy").size() == 2);
    CHECK(w.findAllByTag("Player").empty());
    CHECK(w.get<EntityLayer>(guard).bit() == (1u << 5));

    SceneSettings settings;
    const std::string text = sceneToString(w, settings);
    CHECK(text.find("\"Tag\"") != std::string::npos);
    CHECK(text.find("\"Layer\"") != std::string::npos);
    World loaded;
    SceneSettings s2;
    REQUIRE(sceneFromString(text, loaded, &s2));
    const Entity g = loaded.findByName("Guard");
    REQUIRE(g != kNullEntity);
    REQUIRE(loaded.has<EntityTag>(g));
    CHECK(loaded.get<EntityTag>(g).value == "Enemy");
    CHECK(loaded.get<EntityLayer>(g).index == 5);
    CHECK(loaded.get<EntityLayer>(loaded.findByName("Crate")).index == 2);
    CHECK_FALSE(loaded.has<EntityTag>(loaded.findByName("Crate")));
    CHECK(loaded.findAllByTag("Enemy").size() == 2);
}
