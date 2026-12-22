// The robots against their Stage 03 model files: every bone the game moves sits where the file has
// it, and what bullets hit lies on what you see.
#include "Fight.h"
#include "render/Model.h"

using namespace wl;

namespace {
struct Fitted : Fight {
    ModelData file;
    std::vector<mat4> rest; // bone -> model
    Entity root = kNullEntity;
    Robot* robot = nullptr;

    Fitted(RobotKind kind, const std::string& name) {
        auto data = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/" + name + ".glb");
        REQUIRE(data);
        file = std::move(*data);
        for (const Joint& j : file.skeleton.joints)
            rest.push_back((j.parent < 0 ? mat4(1.0f) : rest[static_cast<size_t>(j.parent)]) * j.preTransform * j.rest.matrix());
        auto model = std::make_shared<Model>(); // bones and names; nothing on a GPU
        model->name = name;
        model->skeleton = file.skeleton;
        for (const ModelData::Part& p : file.parts) model->parts.push_back({p.name, nullptr, p.material, p.transform});
        model->restJointMatrices = rest;
        art.drover = art.lark = art.picker = art.bulwark = art.locker = model;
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
            const bool group = name == "body" || name.starts_with("plate_front") || (name.starts_with("plate_side") || name.starts_with("plate_turret"));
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
