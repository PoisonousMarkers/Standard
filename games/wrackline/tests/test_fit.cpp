// The robots against their Stage 03 model files: every bone the game moves sits where the file has
// it, and what bullets hit lies on what you see.
#include "Fight.h"
#include "Skeletons.h"
#include <array>
#include <cmath>
#include <map>

using namespace wl;

namespace {
struct Fitted : Fight {
    ModelData file;
    std::vector<mat4> rest; // bone -> model
    Entity root = kNullEntity;
    Robot* robot = nullptr;

    Fitted(RobotKind kind, const std::string& name, const std::vector<std::string>& without = {}) {
        file = modelFile(name);
        art.drover = art.lark = art.picker = art.bulwark = bonesOf(file, name, without);
        rest = art.drover->restJointMatrices;
        if (kind == RobotKind::Bulwark) widen();
        robot = &add(kind, {0, 0, 0}, 0.0f, Zone{{-20, -20}, {20, 20}});
        for (auto e : world.registry().view<RobotModel>()) root = e;
        REQUIRE(root != kNullEntity);
    }
    ~Fitted() { robots.clear(); }
    mat4 onRobot(Entity e) const { return glm::inverse(world.worldMatrix(root)) * world.worldMatrix(e); }

    // Every triangle's middle and area.
    void eachTriangle(const std::string& mesh, bool startsWith, const std::function<void(const vec3&, float)>& f) const {
        for (const ModelData::Part& p : file.parts) {
            if (startsWith ? !p.name.starts_with(mesh) : p.name != mesh) continue;
            for (size_t i = 0; i + 2 < p.mesh.indices.size(); i += 3) {
                const vec3 a = p.mesh.vertices[p.mesh.indices[i]].position, b = p.mesh.vertices[p.mesh.indices[i + 1]].position, d = p.mesh.vertices[p.mesh.indices[i + 2]].position;
                f((a + b + d) / 3.0f, 0.5f * glm::length(glm::cross(b - a, d - a)));
            }
        }
    }
};

// How far a point is outside a unit box, ball or tube given by its matrix.
float outside(const mat4& box, const vec3& p) {
    const vec3 size{glm::length(vec3(box[0])), glm::length(vec3(box[1])), glm::length(vec3(box[2]))};
    const vec3 in = vec3(glm::inverse(box) * vec4(p, 1.0f)) * size;
    return glm::length(glm::max(glm::abs(in) - 0.5f * size, vec3(0.0f)));
}
} // namespace

TEST_CASE("the Stage 03 models fit the robots: bones, muzzles and hit boxes") {
    struct Row { RobotKind kind; std::string name; std::vector<const char*> still; }; // bones nothing moves
    const Row rows[] = {
        {RobotKind::Drover, "drover", {"eye", "lamp", "vent", "smoke", "steer_FL", "steer_FR", "steer_RL", "steer_RR"}},
        {RobotKind::Lark, "lark", {"eye", "muzzle_L", "muzzle_R"}},
        {RobotKind::Picker, "picker", {"gun", "battery_cell"}},
        {RobotKind::Bulwark, "bulwark", {"eye", "lamp", "vent", "smoke", "smoke_L", "smoke_R"}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.name);
        Fitted f(row.kind, row.name);
        const RobotModel& model = f.world.get<RobotModel>(f.root);
        for (size_t j = 0; j < model.joints.size(); ++j) {
            const std::string& bone = f.file.skeleton.joints[j].name;
            CAPTURE(bone);
            if (model.joints[j] == kNullEntity) {
                const bool known = std::any_of(row.still.begin(), row.still.end(), [&](const char* s) { return bone == s; });
                if (!known) MESSAGE("nothing moves this bone");
                CHECK(known);
                continue;
            }
            const mat4 at = f.onRobot(model.joints[j]);
            CHECK(glm::length(vec3(at[3]) - vec3(f.rest[j][3])) < 0.012f);
            // Same axes too, or the mesh would jump when it is bound.
            for (int k = 0; k < 3; ++k) CHECK(glm::dot(glm::normalize(vec3(at[k])), glm::normalize(vec3(f.rest[j][k]))) > 0.999f);
        }
        const auto& parts = f.robot->body().parts;
        for (size_t part = 0; part < parts.size(); ++part) {
            const std::string& name = parts[part].name;
            CAPTURE(name);
            // Shooting a duct counts as its fan.
            const std::string mesh = name.starts_with("part_fan") ? "body_duct" + name.substr(8) : name;
            std::vector<mat4> boxes;
            for (auto [e, hit] : f.world.registry().view<HitShape>().each())
                if (hit.part == static_cast<int>(part) || name == "body") boxes.push_back(f.onRobot(e));
            REQUIRE_FALSE(boxes.empty());
            // Of the body, all you see has to be hit, whichever part it counts as.
            const bool group = name == "body" || name == "part_gun" || name.starts_with("plate_front") || (name.starts_with("plate_side") || name.starts_with("plate_turret"));
            float area = 0.0f, covered = 0.0f, farthest = 0.0f;
            f.eachTriangle(mesh, group, [&](const vec3& at, float size) {
                float gap = 1.0e9f;
                for (const mat4& b : boxes) gap = std::min(gap, outside(b, at));
                area += size;
                covered += gap < 0.03f ? size : 0.0f;
                farthest = std::max(farthest, gap);
            });
            REQUIRE(area > 0.0f); // the file has a mesh of that name
            MESSAGE(row.name << " " << name << ": " << static_cast<int>(std::lround(100.0f * covered / area)) << "% of it within 3 cm of its hit box, farthest " << std::lround(farthest * 100.0f) << " cm");
            CHECK(covered / area > 0.82f); // what is missing is inside: a gun in its mount, or an aerial
            // And the other way: no box sticks out of what it stands for.
            if (name == "body") continue;
            vec3 lo(1.0e9f), hi(-1.0e9f);
            for (const ModelData::Part& p : f.file.parts)
                if (group ? p.name.starts_with(mesh) : p.name == mesh)
                    for (const auto& v : p.mesh.vertices) lo = glm::min(lo, v.position), hi = glm::max(hi, v.position);
            for (const mat4& b : boxes)
                for (int i = 0; i < 8; ++i) {
                    const vec3 corner = vec3(b * vec4(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f, 1.0f));
                    const float out = glm::length(glm::max(glm::max(lo - corner, corner - hi), vec3(0.0f)));
                    if (out > 0.06f) MESSAGE("its box sticks out " << std::lround(out * 100.0f) << " cm");
                    CHECK(out < 0.10f);
                }
        }
    }
}

TEST_CASE("the Stage 03 Lark and Picker fire from the mouths of their guns") {
    for (const bool lark : {true, false}) {
        CAPTURE(lark);
        Fitted f(lark ? RobotKind::Lark : RobotKind::Picker, lark ? "lark" : "picker");
        const vec3 mouth = vec3(f.rest[static_cast<size_t>(f.file.skeleton.find("muzzle_R"))][3]);
        f.me.feet = {0, 0, -16};
        f.robot->hit(f.ctx, kNullEntity, 1, 0.0f, 1.0f, {0, 0, 0}, {0, 0, 1});
        const auto& fired = lark ? f.shots : f.pulses;
        vec3 at(0.0f); // where it was in the step it fired; it flies on in the same step
        REQUIRE(f.until([&] { if (fired.empty()) at = f.robot->position(); return !fired.empty(); }, 30.0f) >= 0.0f);
        // Both sides are as far from the robot's origin as in the file, however it leans.
        const float want = glm::length(mouth), got = glm::length(fired.front().from - at);
        MESSAGE("fires " << got << " m from its origin, the file has " << want);
        CHECK(got == doctest::Approx(want).epsilon(lark ? 0.02 : 0.05));
    }
}

TEST_CASE("the three guns have the bones the hands and the shots need") {
    struct Row { const char *name, *action; float gripToMuzzle; };
    for (const Row& row : {Row{"halyard", "bolt", 0.703f}, Row{"scupper", "bolt", 0.635f}, Row{"bodkin", "slide", 0.223f}}) {
        CAPTURE(std::string(row.name));
        const auto file = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/" + row.name + ".glb");
        REQUIRE(file);
        std::vector<mat4> rest;
        for (const Joint& j : file->skeleton.joints) rest.push_back((j.parent < 0 ? mat4(1.0f) : rest[static_cast<size_t>(j.parent)]) * j.preTransform * j.rest.matrix());
        const auto at = [&](const char* bone) {
            const int j = file->skeleton.find(bone);
            CAPTURE(std::string(bone));
            REQUIRE(j >= 0);
            return vec3(rest[static_cast<size_t>(j)][3]);
        };
        CHECK(at("grip").z - at("muzzle").z == doctest::Approx(row.gripToMuzzle).epsilon(0.005));
        CHECK(std::abs(at("muzzle").x) < 0.001f);
        CHECK(at("sight").y > at("muzzle").y);
        CHECK(at("grip").y < at("muzzle").y);
        for (const char* bone : {"support", "magazine", row.action}) at(bone);
        // The barrel ends where the file says the shot leaves.
        float front = 1e9f;
        for (const ModelData::Part& p : file->parts) front = std::min(front, p.mesh.bounds().min.z);
        CHECK(at("muzzle").z == doctest::Approx(front).epsilon(0.01));
    }
}

TEST_CASE("nothing of a lost gun or turret stays behind in the air") {
    struct Row { RobotKind kind; std::string name; };
    for (const Row& row : {Row{RobotKind::Drover, "drover"}, Row{RobotKind::Bulwark, "bulwark"}})
        for (const bool whole : {false, true}) { // the gun alone, then the robot with its turret
            CAPTURE(row.name);
            CAPTURE(whole);
            Fitted f(row.kind, row.name);
            const auto left = [&] { // what still hangs on those bones
                std::string names;
                const RobotModel& model = f.world.get<RobotModel>(f.root);
                for (size_t i = 0; i < f.file.parts.size(); ++i) {
                    const ModelData::Part& p = f.file.parts[i];
                    const bool there = std::any_of(p.mesh.skin.begin(), p.mesh.skin.end(), [&](const auto& v) {
                        for (int j = v.joints[0]; j >= 0; j = f.file.skeleton.joints[static_cast<size_t>(j)].parent)
                            if (f.file.skeleton.joints[static_cast<size_t>(j)].name == (whole ? "turret" : "barrel")) return true;
                        return false;
                    });
                    if (there && !model.looks[i].hidden) names += p.name + " ";
                }
                return names;
            };
            CHECK_FALSE(left().empty());
            f.hit(*f.robot, whole ? "body" : "part_gun", 5000.0f);
            f.run(6.0f);
            CHECK(left() == "");
        }
}

TEST_CASE("shots at a Bulwark's turret from the front meet its tiles, and what is behind once they are off") {
    Fitted f(RobotKind::Bulwark, "bulwark");
    f.robot->hold(0.0f, 0.0f, false);
    f.physics.sync();
    const auto at = [&](const vec3& from, const vec3& way) -> std::string {
        const RayHit hit = f.physics.raycast(Ray{f.robot->position() + from, way}, 12.0f, kLayerRobotPart);
        const auto* shape = hit ? f.world.tryGet<HitShape>(hit.entity) : nullptr;
        return shape ? f.robot->body().parts[static_cast<size_t>(shape->part)].name : "nothing";
    };
    for (const float y : {1.76f, 1.85f, 1.94f})
        for (const float x : {0.16f, 0.24f, 0.32f}) {
            CHECK(at({-x, y, -5}, {0, 0, 1}) == "plate_turret_L");
            CHECK(at({x, y, -5}, {0, 0, 1}) == "plate_turret_R");
        }
    CHECK(at({0, 1.86f, -5}, {0, 0, 1}) == "part_gun");
    f.hit(*f.robot, "plate_turret_R", 150);
    f.run(1.5f);
    CHECK(at({0.24f, 1.85f, -5}, {0, 0, 1}) == "body");
    CHECK(at({-0.24f, 1.85f, -5}, {0, 0, 1}) == "plate_turret_L");
}

TEST_CASE("the Drover's barrels turn while it fires, and the shots still leave from their middle") {
    for (const bool rotary : {true, false}) { // Pass 02 of the model has a square rail there, which must not turn
        CAPTURE(rotary);
        Fitted f(RobotKind::Drover, "drover", rotary ? std::vector<std::string>{} : std::vector<std::string>{"part_gun_barrels"});
        const RobotModel& model = f.world.get<RobotModel>(f.root);
        const Entity gun = model.joints[static_cast<size_t>(f.file.skeleton.find("gun"))], barrel = model.joints[static_cast<size_t>(f.file.skeleton.find("barrel"))];
        const vec3 rest = f.world.get<Transform>(barrel).position;
        f.me.feet = {0, 0, -14};
        float turned = 0.0f, back = 0.0f, aside = 0.0f;
        quat before = f.world.get<Transform>(barrel).rotation;
        REQUIRE(f.until([&] {
            const Transform& t = f.world.get<Transform>(barrel);
            turned += 2.0f * std::acos(std::min(std::abs(glm::dot(before, t.rotation)), 1.0f));
            before = t.rotation;
            back = std::max(back, t.position.z - rest.z);
            aside = std::max(aside, glm::length(vec2(t.position - rest)));
            const mat4 inGun = glm::inverse(f.world.worldMatrix(gun)) * f.world.worldMatrix(barrel);
            aside = std::max(aside, 1.0f - glm::dot(-vec3(inGun[2]), vec3(0, 0, -1)));
            return f.shots.size() >= 10;
        }, 30.0f) >= 0.0f);
        MESSAGE("turned " << turned / math::kTau << " times, kicked back " << back << " m");
        CHECK((rotary ? turned > 2.0f * math::kTau : turned < 0.01f));
        CHECK(back > 0.03f);
        CHECK(aside < 1.0e-4f);
    }
}

TEST_CASE("a Bulwark model without tiles on the turret's front has none to shoot either") {
    Fitted f(RobotKind::Bulwark, "bulwark", {"plate_turret_L_2", "plate_turret_R_2"}); // as Pass 02
    CHECK(f.robot->tilesLeft() == 10);
    f.hit(*f.robot, "plate_turret_L", 140);
    CHECK(f.robot->tilesLeft() == 10); // one tile a side: it holds until the last
    f.hit(*f.robot, "plate_turret_L", 10);
    CHECK(f.robot->tilesLeft() == 9);
}

// The Bulwark with the armour under review (assets/models/bulwark-v03).
TEST_CASE("the v03 Bulwark has the bones and pieces of the one in the game, and its tiles lie in the boxes bullets hit") {
    Fitted now(RobotKind::Bulwark, "bulwark"), next(RobotKind::Bulwark, "../bulwark-v03/bulwark");
    REQUIRE(next.rest.size() == now.rest.size());
    for (size_t j = 0; j < now.rest.size(); ++j) {
        CHECK(next.file.skeleton.joints[j].name == now.file.skeleton.joints[j].name);
        CHECK(next.file.skeleton.joints[j].parent == now.file.skeleton.joints[j].parent);
        CHECK(glm::length(vec3(next.rest[j][3] - now.rest[j][3])) < 1.0e-5f);
    }
    REQUIRE(next.file.parts.size() == now.file.parts.size());
    for (size_t i = 0; i < now.file.parts.size(); ++i) CHECK(next.file.parts[i].name == now.file.parts[i].name);
    CHECK(next.robot->tilesLeft() == 12);

    next.robot->hold(0.0f, 0.0f, false);
    int tiles = 0;
    for (const ModelData::Part& p : next.file.parts) {
        if (!p.name.starts_with("plate_side") && p.name != "plate_turret_L_1" && p.name != "plate_turret_R_1") continue; // what is new in it
        ++tiles;
        const std::string group = p.name.substr(0, p.name.rfind('_'));
        float worst = 0.0f;
        for (const Vertex& v : p.mesh.vertices) {
            float least = 1.0e9f;
            for (auto [e, shape, box] : next.world.registry().view<HitShape, CollisionShape>().each())
                if (next.robot->body().parts[static_cast<size_t>(shape.part)].name == group) least = std::min(least, outside(next.onRobot(e), v.position));
            worst = std::max(worst, least);
        }
        CAPTURE(p.name);
        CHECK(worst < 0.002f);
    }
    CHECK(tiles == 8);
}

TEST_CASE("the v03 Bulwark sheds the tile nearest to the hit, from either end, and each side has its own health") {
    for (const bool fromBehind : {false, true}) {
        Fitted f(RobotKind::Bulwark, "../bulwark-v03/bulwark");
        f.run(0.1f);
        const RobotModel& model = f.world.get<RobotModel>(f.root);
        const auto gone = [&](const std::string& name) { return model.looks[static_cast<size_t>(model.partsOf(name).front())].hidden; };
        const char* order[] = {"plate_side_R_3", "plate_side_R_2", "plate_side_R_1"}; // front, middle, rear
        for (int k = 0; k < 3; ++k) {
            const vec3 at = vec3(f.world.worldMatrix(f.root) * vec4(0.65f, 1.265f, fromBehind ? 1.2f : -1.2f, 1.0f));
            f.robot->hit(f.ctx, kNullEntity, f.part(*f.robot, "plate_side_R"), 50.1f, 1.0f, at, {-1, 0, 0});
            CHECK(gone(order[fromBehind ? 2 - k : k]));
            CHECK(f.robot->tilesLeft() == static_cast<size_t>(11 - k));
        }
        for (const char* other : {"plate_side_L", "plate_turret_L", "plate_turret_R"}) CHECK(f.robot->body().parts[static_cast<size_t>(f.part(*f.robot, other))].health == doctest::Approx(150.0f));
    }
}

TEST_CASE("a side tile that drops goes straight down past the arm before it may turn, and the others still swing") {
    Fitted f(RobotKind::Bulwark, "../bulwark-v03/bulwark");
    f.tuning.robots.bulwarkTileRelease = 1;
    f.run(0.1f);
    f.hit(*f.robot, "plate_side_R", 51);
    Entity loose = kNullEntity;
    for (auto e : f.world.registry().view<Hanging>()) loose = e;
    REQUIRE(loose != kNullEntity);
    const Entity hull = f.world.parent(loose);
    const vec3 before = f.world.get<Transform>(loose).position;
    float down = 0.0f;
    int steps = 0;
    while (f.world.has<Hanging>(loose)) {
        f.step();
        if (!f.world.has<Hanging>(loose)) break;
        const Transform& t = f.world.get<Transform>(loose);
        CHECK(f.world.parent(loose) == hull);
        CHECK(glm::length(vec2(t.position.x - before.x, t.position.z - before.z)) < 1.0e-5f);
        CHECK(std::abs(t.rotation.w) > 0.99999f);
        CHECK(t.position.y <= before.y - down);
        down = before.y - t.position.y;
        REQUIRE(++steps < 30);
    }
    CHECK(down > 0.15f);
    f.run(1.5f);
    CHECK(f.debris() == 1);

    f.hit(*f.robot, "plate_front", 101);
    for (auto e : f.world.registry().view<Hanging>()) CHECK(f.world.get<Hanging>(e).slide == vec3(0.0f));
}

TEST_CASE("a tile cut in two is two closed halves that make up the whole") {
    const auto volume = [](const MeshData& m) {
        float all = 0.0f;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
            all += glm::dot(m.vertices[m.indices[i]].position, glm::cross(m.vertices[m.indices[i + 1]].position, m.vertices[m.indices[i + 2]].position)) / 6.0f;
        return all;
    };
    // Edges without one the other way: none in what is closed. Points closer than 0.01 mm are one.
    const auto open = [](const MeshData& m) {
        std::map<std::array<long, 6>, int> edges;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            std::array<std::array<long, 3>, 3> at;
            for (size_t k = 0; k < 3; ++k)
                for (int n = 0; n < 3; ++n) at[k][static_cast<size_t>(n)] = std::lround(m.vertices[m.indices[i + k]].position[n] * 1.0e5f);
            for (size_t k = 0; k < 3; ++k) {
                const auto &a = at[k], &b = at[(k + 1) % 3];
                if (a == b) continue;
                ++edges[{a[0], a[1], a[2], b[0], b[1], b[2]}];
                --edges[{b[0], b[1], b[2], a[0], a[1], a[2]}];
            }
        }
        return std::count_if(edges.begin(), edges.end(), [](const auto& e) { return e.second != 0; });
    };
    for (const char* name : {"bulwark", "../bulwark-v03/bulwark"}) {
        const ModelData file = modelFile(name);
        int cut = 0;
        for (const ModelData::Part& p : file.parts) {
            if (!p.name.starts_with("plate_side_")) continue;
            ++cut;
            const MeshData upper = Art::cutAt(p.mesh, 1.34f, true), lower = Art::cutAt(p.mesh, 1.34f, false);
            CAPTURE(p.name);
            CHECK(upper.skinned());
            CHECK(upper.bounds().min.y == doctest::Approx(1.34f));
            CHECK(lower.bounds().max.y == doctest::Approx(1.34f));
            CHECK(open(upper) == 0);
            CHECK(open(lower) == 0);
            CHECK(volume(upper) > 0.0f);
            CHECK(volume(upper) + volume(lower) == doctest::Approx(volume(p.mesh)).epsilon(0.001));
        }
        CHECK(cut == 6);
    }
}
