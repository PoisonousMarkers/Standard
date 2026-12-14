#include <doctest/doctest.h>
#include "app/Scene.h"
#include "scene/Reflection.h"
#include "scene/SceneRegistry.h"
#include <nlohmann/json.hpp>

using namespace sd;

namespace {

enum class Kind : unsigned char { Key, Note, Tool };

struct Inner {
    vec4 tint{1.0f};
};

struct Everything {
    bool flag = false;
    int count = 0;
    float weight = 1.0f;
    std::string id;
    vec2 uv{0.0f};
    vec3 offset{0.0f};
    Inner inner;
    quat spin{1.0f, 0.0f, 0.0f, 0.0f};
    Entity target = kNullEntity;
    MeshRef mesh;
    Kind kind = Kind::Key;
    int mode = 0;
    std::vector<std::string> tags;
};

struct Marker {}; // empty tag component

struct NoCopy {
    NoCopy() = default;
    NoCopy(const NoCopy&) = delete;
    NoCopy(NoCopy&&) = default;
    NoCopy& operator=(NoCopy&&) = default;
    int value = 0;
};

struct Waypoints {
    std::vector<vec3> points;
};

void registerTestComponents() {
    reflect<Everything>("Everything")
        .category("Test")
        .field("Flag", &Everything::flag)
        .field("Count", &Everything::count)
        .field("Weight", &Everything::weight, {.min = 0, .max = 10, .speed = 0.5f, .tooltip = "In kilograms"})
        .field("Id", &Everything::id, {.hint = Hint::Multiline})
        .field("Uv", &Everything::uv)
        .field("Offset", &Everything::offset)
        .field<vec4>("Tint", [](Everything& c) -> vec4& { return c.inner.tint; }, {.hint = Hint::Color})
        .field("Spin", &Everything::spin, {.hint = Hint::Angle})
        .field("Target", &Everything::target)
        .field("Mesh", &Everything::mesh)
        .field("Kind", &Everything::kind, enumNames({"Key", "Note", "Tool"}))
        .field("Mode", &Everything::mode, enumNames({"Off", "On"}))
        .field("Tags", &Everything::tags);
    reflect<Marker>("Marker").notSaved();
    reflect<NoCopy>("NoCopy").field("Value", &NoCopy::value);
    reflect<Waypoints>("Waypoints")
        .json(
            [](const Waypoints& w, Json& j, const SerializeContext&) {
                j["points"] = Json::array();
                for (const vec3& p : w.points) j["points"].push_back(toJson(p));
            },
            [](Waypoints& w, const Json& j, const SerializeContext&) {
                for (const Json& p : j.at("points")) fromJson(p, w.points.emplace_back());
            });
}

struct TestScene : Scene {
    int marker = 7;
};

} // namespace

TEST_CASE("built-in components are registered once, in order") {
    const ComponentRegistry& reg = components();
    REQUIRE(reg.size() >= 5);
    CHECK(reg.all()[0].name == "Name");
    CHECK(reg.all()[1].name == "Transform");
    CHECK(reg.find<PreviousTransform>() == nullptr);

    const ComponentInfo* transform = reg.find("Transform");
    REQUIRE(transform);
    CHECK(transform == reg.find<Transform>());
    CHECK(transform == reg.find(entt::type_hash<Transform>::value()));
    CHECK_FALSE(transform->removable);
    CHECK_FALSE(transform->inAddMenu);
    REQUIRE(transform->fields.size() == 3);
    CHECK(transform->fields[1].type == FieldType::Quat);
    CHECK(transform->fields[1].hint == Hint::Angle);

    const ComponentInfo* parent = reg.find("Parent");
    REQUIRE(parent);
    CHECK_FALSE(parent->inAddMenu);
    CHECK(parent->removable);
    CHECK(parent->fields[0].type == FieldType::Entity);

    const ComponentInfo* mr = reg.find<MeshRenderer>();
    REQUIRE(mr);
    CHECK(mr->category == "Rendering");
    CHECK(mr->fields[0].type == FieldType::Mesh);
    REQUIRE(mr->findField("Color"));
    CHECK(mr->findField("Color")->hint == Hint::Color);
    MeshRenderer renderer;
    mr->findField("Color")->as<vec4>(&renderer) = vec4(0.5f);
    CHECK(renderer.material.color.g == doctest::Approx(0.5f));
    CHECK(reg.find("PointLight") == reg.find<PointLightComponent>());

    size_t before = reg.size();
    registerBuiltinComponents();
    CHECK(reg.size() == before);
}

TEST_CASE("a game component describes every field type") {
    registerTestComponents();
    size_t count = components().size();
    registerTestComponents(); // registering again replaces, it doesn't duplicate
    CHECK(components().size() == count);

    const ComponentInfo* info = components().find("Everything");
    REQUIRE(info);
    CHECK(info->category == "Test");
    CHECK(info->inAddMenu);
    CHECK(info->removable);
    CHECK(info->saved);

    const FieldType expected[] = {FieldType::Bool, FieldType::Int,    FieldType::Float, FieldType::String, FieldType::Vec2,
                                  FieldType::Vec3, FieldType::Vec4,   FieldType::Quat,  FieldType::Entity, FieldType::Mesh,
                                  FieldType::Enum, FieldType::Enum,   FieldType::StringList};
    REQUIRE(info->fields.size() == std::size(expected));
    for (size_t i = 0; i < std::size(expected); ++i) CHECK(info->fields[i].type == expected[i]);

    const Field& weight = *info->findField("Weight");
    CHECK(weight.hasRange());
    CHECK(weight.max == doctest::Approx(10.0f));
    CHECK(weight.speed == doctest::Approx(0.5f));
    CHECK(weight.tooltip == "In kilograms");
    CHECK_FALSE(info->findField("Count")->hasRange());
    CHECK(info->findField("Id")->hint == Hint::Multiline);

    // Fields are edited through pointers into the instance.
    Everything c;
    weight.as<float>(&c) = 4.0f;
    CHECK(c.weight == doctest::Approx(4.0f));
    *static_cast<bool*>(info->findField("Flag")->ptr(&c)) = true;
    CHECK(c.flag);
    info->findField("Tint")->as<vec4>(&c).r = 0.25f;
    CHECK(c.inner.tint.r == doctest::Approx(0.25f));
    info->findField("Tags")->as<std::vector<std::string>>(&c).push_back("a");
    CHECK(c.tags.size() == 1);

    // Enums go through int, whatever their size.
    const Field& kind = *info->findField("Kind");
    CHECK(kind.enumNames.size() == 3);
    kind.setEnumValue(&c, 2);
    CHECK(c.kind == Kind::Tool);
    CHECK(kind.enumValue(&c) == 2);
    const Field& mode = *info->findField("Mode");
    mode.setEnumValue(&c, 1);
    CHECK(c.mode == 1);
    CHECK(mode.as<int>(&c) == 1);
}

TEST_CASE("type-erased has / get / add / remove / copy") {
    registerTestComponents();
    const ComponentInfo* info = components().find<Everything>();
    REQUIRE(info);
    World w;
    Entity a = w.create();
    Entity b = w.create();

    CHECK_FALSE(info->has(w, a));
    CHECK(info->get(w, a) == nullptr);
    auto* added = static_cast<Everything*>(info->add(w, a));
    REQUIRE(added);
    CHECK(added->weight == doctest::Approx(1.0f));
    CHECK(info->has(w, a));
    CHECK(info->get(w, a) == &w.get<Everything>(a));
    added->id = "lamp";
    CHECK(info->add(w, a) == info->get(w, a)); // adding again keeps the data
    CHECK(w.get<Everything>(a).id == "lamp");

    info->copy(w, a, b);
    REQUIRE(w.has<Everything>(b));
    CHECK(w.get<Everything>(b).id == "lamp");
    info->copy(w, w.create(), b); // the source doesn't have it: nothing happens
    CHECK(w.get<Everything>(b).id == "lamp");

    info->remove(w, a);
    CHECK_FALSE(w.has<Everything>(a));

    SUBCASE("empty tag components") {
        const ComponentInfo* marker = components().find("Marker");
        REQUIRE(marker);
        CHECK_FALSE(marker->saved);
        CHECK(marker->get(w, a) == nullptr);
        CHECK(marker->add(w, a) != nullptr);
        CHECK(marker->has(w, a));
        marker->copy(w, a, b);
        CHECK(marker->has(w, b));
        marker->remove(w, a);
        CHECK_FALSE(marker->has(w, a));
    }

    SUBCASE("components that can't be copy-constructed are copied through JSON") {
        const ComponentInfo* noCopy = components().find("NoCopy");
        REQUIRE(noCopy);
        static_cast<NoCopy*>(noCopy->add(w, a))->value = 42;
        noCopy->copy(w, a, b);
        REQUIRE(w.has<NoCopy>(b));
        CHECK(w.get<NoCopy>(b).value == 42);
    }
}

TEST_CASE("components convert to and from JSON through their fields") {
    registerTestComponents();
    const ComponentInfo* info = components().find("Everything");
    REQUIRE(info);

    Everything c;
    c.flag = true;
    c.count = -3;
    c.weight = 0.1f;
    c.id = "brass key";
    c.uv = {0.5f, 0.25f};
    c.offset = {1, 2, 3};
    c.inner.tint = {0.1f, 0.2f, 0.3f, 0.4f};
    c.spin = glm::angleAxis(1.0f, vec3(0, 1, 0));
    c.target = static_cast<Entity>(5);
    c.kind = Kind::Note;
    c.mode = 1;
    c.tags = {"a", "b"};

    Json j;
    info->toJson(&c, j, {});
    CHECK(j.dump() == R"({"Flag":true,"Count":-3,"Weight":0.1,"Id":"brass key","Uv":[0.5,0.25],"Offset":[1,2,3],)"
                      R"("Tint":[0.1,0.2,0.3,0.4],"Spin":[0,0.47942555,0,0.87758255],"Target":5,"Mesh":"",)"
                      R"("Kind":"Note","Mode":"On","Tags":["a","b"]})");

    Everything d;
    info->fromJson(&d, j, {});
    CHECK(d.flag);
    CHECK(d.count == -3);
    CHECK(d.weight == 0.1f); // exact: the short form still reads back as the same float
    CHECK(d.id == "brass key");
    CHECK(d.uv == c.uv);
    CHECK(d.offset == c.offset);
    CHECK(d.inner.tint == c.inner.tint);
    CHECK(d.spin == c.spin);
    CHECK(d.target == c.target);
    CHECK(d.kind == Kind::Note);
    CHECK(d.mode == 1);
    CHECK(d.tags == c.tags);

    SUBCASE("missing and malformed fields keep their defaults") {
        Everything e;
        info->fromJson(&e, Json::parse(R"({"Count":"many","Weight":2,"Kind":"Sword","Mode":1,"Target":null,"Extra":1})"), {});
        CHECK(e.count == 0);
        CHECK(e.weight == doctest::Approx(2.0f));
        CHECK(e.kind == Kind::Key);
        CHECK(e.mode == 1);
        CHECK(e.target == kNullEntity);
        CHECK(e.id.empty());
    }

    SUBCASE("custom json functions replace the fields") {
        const ComponentInfo* wp = components().find("Waypoints");
        REQUIRE(wp);
        Waypoints a;
        a.points = {{1, 2, 3}, {4, 5, 6}};
        Json out;
        wp->toJson(&a, out, {});
        CHECK(out.dump() == R"({"points":[[1,2,3],[4,5,6]]})");
        Waypoints b;
        wp->fromJson(&b, out, {});
        REQUIRE(b.points.size() == 2);
        CHECK(b.points[1] == vec3(4, 5, 6));
    }
}

TEST_CASE("scenes are created by name") {
    CHECK(createScene("NoSuchScene") == nullptr);
    registerScene<TestScene>("TestScene");
    registerScene("Plain", [] { return std::make_unique<Scene>(); });
    registerScene<TestScene>("TestScene"); // again: replaced, not duplicated
    CHECK(isSceneRegistered("TestScene"));
    CHECK_FALSE(isSceneRegistered("NoSuchScene"));

    std::vector<std::string> names = sceneNames();
    CHECK(std::count(names.begin(), names.end(), "TestScene") == 1);
    CHECK(std::count(names.begin(), names.end(), "Plain") == 1);

    std::unique_ptr<Scene> scene = createScene("TestScene");
    REQUIRE(scene);
    auto* typed = dynamic_cast<TestScene*>(scene.get());
    REQUIRE(typed);
    CHECK(typed->marker == 7);
    CHECK(createScene("Plain") != nullptr);
}
