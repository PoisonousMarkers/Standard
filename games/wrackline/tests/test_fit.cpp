// The robots against their Stage 03 model files: every bone the game moves sits where the file has
// it, and what bullets hit lies on what you see.
#include "Fight.h"
#include "Gantry.h"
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
        {RobotKind::Picker, "picker", {"battery_cell"}},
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
        CHECK(got == doctest::Approx(want).epsilon(lark ? 0.02 : 0.08));
    }
}

TEST_CASE("the first set fires the way its barrels point") {
    struct Row { RobotKind kind; const char* name; float most; }; // degrees; a Drover's spread and its small corrections, a Lark that comes down as it fires
    for (const Row& row : {Row{RobotKind::Drover, "drover", 6.0f}, Row{RobotKind::Lark, "lark", 12.0f}, Row{RobotKind::Picker, "picker", 1.5f}}) {
        CAPTURE(std::string(row.name));
        Fitted f(row.kind, row.name);
        f.me.feet = {0, 0, -14};
        f.robot->hit(f.ctx, kNullEntity, 1, 0.0f, 1.0f, {0, 0, 0}, {0, 0, 1});
        const RobotModel& model = f.world.get<RobotModel>(f.root);
        const auto& fired = row.kind == RobotKind::Picker ? f.pulses : f.shots;
        size_t seen = 0;
        float worst = 0.0f, sum = 0.0f;
        f.until([&] {
            for (; seen < fired.size(); ++seen) {
                float near = 1.0e9f, off = 0.0f;
                for (size_t j = 0; j < model.joints.size(); ++j)
                    if (f.file.skeleton.joints[j].name.starts_with("muzzle") && model.joints[j] != kNullEntity) {
                        const mat4 m = f.world.worldMatrix(model.joints[j]);
                        if (const float d = glm::length(vec3(m[3]) - fired[seen].from); d < near) near = d, off = math::degrees(std::acos(math::clamp(glm::dot(-glm::normalize(vec3(m[2])), glm::normalize(fired[seen].direction)), -1.0f, 1.0f)));
                    }
                worst = std::max(worst, off), sum += off;
            }
            return seen >= 24;
        }, 40.0f);
        REQUIRE(seen >= 24);
        MESSAGE("up to " << worst << " degrees off its barrel, " << sum / static_cast<float>(seen) << " on average");
        CHECK(worst < row.most);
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
                            if (f.file.skeleton.joints[static_cast<size_t>(j)].name == (whole ? "turret" : "gun")) return true;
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
    const size_t turret = static_cast<size_t>(f.file.skeleton.find("turret"));
    const auto at = [&](const vec3& from, const vec3& way) -> std::string { // seen from the turret, which looks round once it is hit
        const mat4 turned = f.world.worldMatrix(f.world.get<RobotModel>(f.root).joints[turret]) * glm::inverse(f.rest[turret]);
        const RayHit hit = f.physics.raycast(Ray{vec3(turned * vec4(from, 1.0f)), mat3(turned) * way}, 12.0f, kLayerRobotPart);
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

TEST_CASE("before a burst the Drover's gun draws back and its mouth lights up, and the shots still leave from its middle") {
    Fitted f(RobotKind::Drover, "drover");
    const RobotModel& model = f.world.get<RobotModel>(f.root);
    const auto node = [&](const char* bone) { return model.joints[static_cast<size_t>(f.file.skeleton.find(bone))]; };
    const Entity gun = node("gun"), muzzle = node("muzzle");
    const vec3 rest = f.world.get<Transform>(gun).position;
    f.me.feet = {0, 0, -14};
    float drawn = 0.0f, charge = 0.0f, kicked = 0.0f, aside = 0.0f;
    bool climbs = true;
    REQUIRE(f.until([&] {
        const Transform& t = f.world.get<Transform>(gun);
        const vec3 off = glm::inverse(t.rotation) * (t.position - rest); // along the gun, however it points
        aside = std::max(aside, glm::length(vec2(off)));
        if (const float now = f.robot->gunCharge(); now > 0.0f) {
            climbs = climbs && now >= charge;
            charge = now;
            drawn = std::max(drawn, off.z);
        } else if (!f.shots.empty()) {
            kicked = std::max(kicked, off.z);
        }
        return f.shots.size() >= 10;
    }, 30.0f) >= 0.0f);
    MESSAGE("draws back " << drawn << " m, kicks " << kicked << " m, charged to " << charge);
    CHECK(climbs);
    CHECK(charge > 0.9f);
    CHECK(drawn == doctest::Approx(0.10f).epsilon(0.05));
    CHECK(kicked > 0.03f);
    CHECK(kicked < 0.09f);
    CHECK(aside < 1.0e-4f);
    const vec3 mouth = vec3(f.world.worldMatrix(muzzle)[3]);
    CHECK(glm::length(f.shots.back().from - mouth) < 0.15f);
}

TEST_CASE("a Picker's head rises clear of its hull before it turns, and looks ahead when it fires") {
    Fitted f(RobotKind::Picker, "picker");
    f.robot->hit(f.ctx, kNullEntity, 1, 0.0f, 1.0f, {0, 0, 0}, {0, 0, 1});
    const RobotModel& model = f.world.get<RobotModel>(f.root);
    const Entity head = model.joints[static_cast<size_t>(f.file.skeleton.find("gun"))];
    const vec3 rest = f.world.get<Transform>(head).position;
    f.me.feet = {9, 0, 6};
    float most = 0.0f, lowest = 1.0f, fires = 10.0f, off = 10.0f;
    size_t shots = 0;
    f.until([&] {
        const float yaw = std::abs(f.robot->headYaw()), up = f.world.get<Transform>(head).position.y - rest.y;
        if (yaw > math::radians(3.0f)) lowest = std::min(lowest, up);
        most = std::max(most, yaw);
        if (f.pulses.size() > shots) shots = f.pulses.size(), fires = std::min(fires, 10.0f), off = shots <= 6 ? yaw : std::max(off, yaw);
        if (f.robot->mood() == Mood::Hostile && f.robot->headUp() >= 1.0f && !f.robot->leaving()) {
            const vec3 to = f.me.feet - f.robot->position();
            const vec3 looks = -vec3(f.world.worldMatrix(head)[2]);
            fires = std::min(fires, 1.0f - glm::dot(glm::normalize(vec3(looks.x, 0, looks.z)), glm::normalize(vec3(to.x, 0, to.z))));
        }
        return f.pulses.size() >= 12;
    }, 40.0f);
    REQUIRE(f.pulses.size() >= 12);
    MESSAGE("turns up to " << math::degrees(most) << " degrees, never lower than " << lowest * 1000.0f << " mm past 3 degrees; " << math::degrees(off) << " degrees off when it fires");
    CHECK(most > math::radians(60.0f));
    CHECK(lowest > 0.0299f);
    CHECK(fires < 0.01f); // it did look at you
    CHECK(off < math::radians(3.0f));
}

TEST_CASE("a Gantry's turret looks after you, but never as far as the arms of its bridge") {
    Fitted f(RobotKind::Gantry, "gantry");
    f.me.feet = {-14, 0, -14};
    float most = 0.0f;
    for (int i = 0; i < 40; ++i) {
        const float a = 0.35f * static_cast<float>(i);
        f.me.feet = {-20.0f * std::sin(a), 0, -20.0f * std::cos(a)};
        f.run(0.5f);
        most = std::max(most, std::abs(f.robot->gantry()->look()));
    }
    MESSAGE("turned up to " << math::degrees(most) << " degrees");
    CHECK(most > math::radians(6.0f));
    CHECK(most <= math::radians(12.01f)); // from 15 on its core would stand in them
}

TEST_CASE("a Bulwark model without tiles on the turret's front has none to shoot either") {
    Fitted f(RobotKind::Bulwark, "bulwark", {"plate_turret_L_2", "plate_turret_R_2"}); // as Pass 02
    CHECK(f.robot->tilesLeft() == 10);
    f.hit(*f.robot, "plate_turret_L", 140);
    CHECK(f.robot->tilesLeft() == 10); // one tile a side: it holds until the last
    f.hit(*f.robot, "plate_turret_L", 10);
    CHECK(f.robot->tilesLeft() == 9);
}

TEST_CASE("a Locker's mount rises with its highest wheel, and comes down again") {
    Fitted f(RobotKind::Locker, "locker");
    const auto bone = [&](const char* name) { return static_cast<size_t>(f.file.skeleton.find(name)); };
    const std::vector<Entity> joints = f.world.get<RobotModel>(f.root).joints;
    // How far a bone is above where the file has it, seen from the hull.
    const auto above = [&](const char* name) {
        const mat4 on = glm::inverse(f.world.worldMatrix(joints[bone("case")])) * f.world.worldMatrix(joints[bone(name)]);
        return on[3].y - (glm::inverse(f.rest[bone("case")]) * f.rest[bone(name)])[3].y;
    };
    f.run(0.5f);
    CHECK(std::abs(above("turret")) < 0.004f);
    const vec3 hub = vec3(f.world.worldMatrix(joints[bone("wheel_FR")])[3]);
    const Entity block = f.world.create(Transform{vec3(hub.x, f.robot->position().y + 0.025f, hub.z), quat(1, 0, 0, 0), vec3(0.6f, 0.05f, 0.6f)});
    f.world.add<RigidBody>(block, RigidBody::fixed(kLayerWorld));
    f.world.add<CollisionShape>(block, CollisionShape::box(vec3(0.5f)));
    f.physics.sync();
    f.run(0.4f);
    const auto highest = [&] { return std::max({0.0f, above("wheel_FL"), above("wheel_FR"), above("wheel_RL"), above("wheel_RR")}); };
    const float wheel = highest();
    MESSAGE("the highest wheel is up " << 100.0f * wheel << " cm, the mount " << 100.0f * above("turret") << " cm");
    CHECK(wheel > 0.010f);
    CHECK(above("turret") > wheel - 0.004f);
    f.world.destroy(block);
    f.physics.sync();
    f.run(2.0f); // it may have seen you by now, and crouch on its wheels
    CHECK(std::abs(above("turret") - highest()) < 0.006f);
}

TEST_CASE("what is under the pieces of a robot: each damage file fits, a mount shows once its piece is off, a wreck once it blew up") {
    const auto bones = [](const ModelData& d) {
        std::vector<int> on;
        for (const ModelData::Part& p : d.parts) on.push_back(p.mesh.skin.empty() ? -1 : static_cast<int>(p.mesh.skin.front().joints[0]));
        return on;
    };
    struct Row { RobotKind kind; std::string name, part, blows; };
    const std::vector<Row> rows{
        Row{RobotKind::Locker, "locker", "part_pod_R", "weak_core"},
        Row{RobotKind::Drover, "drover", "part_gun", "body_turret"},
        Row{RobotKind::Lark, "lark", "part_fan_L", ""},
        Row{RobotKind::Picker, "picker", "part_emitter_R", "weak_battery"},
        Row{RobotKind::Gantry, "gantry", "part_leg_FR", "weak_core"},
        Row{RobotKind::Bulwark, "bulwark", "part_gun", "body_turret"},
    };
    for (const Row& row : rows) {
        CAPTURE(row.name);
        Fitted f(row.kind, row.name);
        RobotModel& model = f.world.get<RobotModel>(f.root);
        const ModelData damage = modelFile(row.name + "_damage");
        REQUIRE(damage.skeleton.joints.size() == f.file.skeleton.joints.size());
        for (size_t j = 0; j < damage.skeleton.joints.size(); ++j) CHECK(damage.skeleton.joints[j].name == f.file.skeleton.joints[j].name);
        std::vector<std::string> names;
        for (const ModelData::Part& p : damage.parts) names.push_back(p.name);
        model.ruins = ruinsOf(model, bones(f.file), names, bones(damage));
        const auto shows = [&](bool thrown) {
            std::vector<std::string> now;
            for (const int i : model.ruined(thrown)) now.push_back(names[static_cast<size_t>(i)]);
            return now;
        };
        for (size_t i = 0; i < names.size(); ++i) {
            CAPTURE(names[i]);
            CHECK(!model.ruins[i].body.empty()); // on something that is left
            CHECK((model.ruins[i].is == RobotModel::Ruin::Is::Turret || !model.ruins[i].of.empty()));
        }
        CHECK(shows(false).empty());
        model.hide(row.part);
        CHECK(shows(false) == std::vector<std::string>{"scar_" + row.part});
        CHECK(model.scarred(model.partsOf(row.part).front()));
        if (row.blows.empty()) continue;
        if (row.kind == RobotKind::Drover) {
            CHECK(shows(true) == std::vector<std::string>{"wreck_turret"});
            model.hide("part_mast"); // its wreck has one
            CHECK(shows(true) == std::vector<std::string>{"scar_part_gun", "scar_part_mast"});
        }
        if (row.kind == RobotKind::Bulwark) {
            CHECK(shows(true) == std::vector<std::string>{"wreck_turret"});
            const std::vector<int>& under = model.ruins[static_cast<size_t>(std::find(names.begin(), names.end(), "wreck_hull") - names.begin())].of;
            const int roof = model.partsOf("weak_radiator_roof").front(); // it would glow through the wreck
            CHECK(std::find(under.begin(), under.end(), roof) != under.end());
        }
        model.hide(row.blows);
        const std::vector<std::string> wreck = shows(false);
        CHECK(std::count(wreck.begin(), wreck.end(), "wreck_hull") == 1);
        for (const std::string& name : wreck) CHECK((name == "wreck_hull" || name.starts_with("scar_part_leg") || name.starts_with("scar_part_wheel")));
    }
}

TEST_CASE("a Bulwark's roof louvre stays out of the turret, and shut while the gun is over it") {
    Fitted f(RobotKind::Bulwark, "bulwark");
    const std::vector<Entity> joints = f.world.get<RobotModel>(f.root).joints;
    const auto on = [&](const char* name) {
        const mat4 m = glm::inverse(f.world.worldMatrix(joints[static_cast<size_t>(f.file.skeleton.find("hull"))])) * f.world.worldMatrix(joints[static_cast<size_t>(f.file.skeleton.find(name))]);
        return glm::degrees(std::acos(math::clamp(glm::normalize(vec3(m[2])).z, -1.0f, 1.0f)));
    };
    float most = 0.0f, over = 0.0f, back = 0.0f;
    for (int i = 0; i < 90 * 60; ++i) { // you run round it
        const float a = 0.012f * static_cast<float>(i);
        f.me.feet = f.robot->position() + 14.0f * vec3(std::sin(a), 0.0f, -std::cos(a));
        f.run(1.0f / 60.0f);
        const float roof = on("louvre_roof"), turret = on("turret");
        most = std::max(most, roof);
        back = std::max(back, turret);
        if (turret > 150.5f) over = std::max(over, roof);
    }
    MESSAGE("opens to " << most << " degrees, " << over << " with the gun over it; the turret turns up to " << back);
    CHECK(most > 55.0f);
    CHECK(most < 60.1f);
    CHECK(over < 0.5f);
}
