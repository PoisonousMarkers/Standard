// The robots against their Stage 03 model files: every bone the game moves sits where the file has
// it, and what bullets hit lies on what you see.
#include "Fight.h"
#include "Skeletons.h"

using namespace wl;

namespace {
struct Fitted : Fight {
    ModelData file;
    std::vector<mat4> rest; // bone -> model
    Entity root = kNullEntity;
    Robot* robot = nullptr;

    Fitted(RobotKind kind, const std::string& name, const std::vector<std::string>& without = {}) {
        file = modelFile(name);
        art.drover = art.lark = art.picker = art.bulwark = art.locker = art.gantry = bonesOf(file, name, without);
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
        {RobotKind::Locker, "locker", {"core_cell"}},
        {RobotKind::Gantry, "gantry", {}},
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
            // A Gantry's drive counts for all of the leg below the knee.
            std::vector<std::string> also;
            if (name.starts_with("part_leg_")) also = {"body_steer_" + name.substr(9), "part_wheel_" + name.substr(9)};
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
                if (group ? p.name.starts_with(mesh) : p.name == mesh || std::any_of(also.begin(), also.end(), [&](const std::string& a) { return p.name.starts_with(a); }))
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
        if (std::string(row.name) != "bodkin") CHECK(at("eye").y > at("muzzle").y); // a pistol has none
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
