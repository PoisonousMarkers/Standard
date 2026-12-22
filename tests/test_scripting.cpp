#include <doctest/doctest.h>
#include "app/Scene.h"
#include "assets/AssetWatcher.h"
#include "assets/Assets.h"
#include "input/Input.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "scene/Reflection.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

// A temp assets folder with a world, physics and a script engine on top of it.
// No Application, window or GPU.
struct Fixture {
    fs::path dir;
    World world;
    PhysicsWorld physics{world};
    AssetWatcher watcher; // before scripts: the engine removes its watches when it dies
    ScriptEngine scripts{world, physics};

    Fixture() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_scripting_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir / "scripts");
        assets::setRoot(dir.string());
        scripts.setAssetWatcher(&watcher);
    }
    ~Fixture() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    // Writes scripts/<name> and returns its asset path.
    std::string write(const std::string& file, const std::string& text) const {
        const std::string rel = "scripts/" + file;
        std::ofstream(dir / rel, std::ios::binary) << text;
        return rel;
    }
    // Rewrite a file and make sure the watcher sees a new modification time, even
    // on file systems with coarse timestamps.
    void rewrite(const std::string& file, const std::string& text, int bumpSeconds) {
        const fs::path full = dir / write(file, text);
        fs::last_write_time(full, fs::last_write_time(full) + std::chrono::seconds(bumpSeconds));
        watcher.poll();
    }
    Entity spawn(const std::string& entityName, const std::string& script) {
        Entity e = world.create(entityName);
        world.add<Script>(e, Script{script});
        return e;
    }
    const std::string& name(Entity e) { return world.get<Name>(e).value; }
    // One frame the way the Application runs it.
    void frame() {
        scripts.fixedUpdate(kDt);
        physics.step(kDt);
        scripts.dispatchContacts();
        scripts.update(kDt);
        scripts.collectDestroyed();
        world.flushDestroyed();
    }
};

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// Appends one letter per hook to the entity's name.
const char* kLifecycle = R"lua(
local M = {}
local function mark(self, c) self.entity:setName(self.entity:name() .. c) end
function M.start(self) mark(self, "S") end
function M.fixedUpdate(self, dt) mark(self, "F") end
function M.update(self, dt) mark(self, "U") end
function M.destroy(self) mark(self, "D") end
return M
)lua";
} // namespace

TEST_SUITE("scripting") {

TEST_CASE("a compile error is reported with file and line, and nothing runs") {
    Fixture f;
    const std::string path = f.write("bad.luau", "local M = {}\nfunction M.update(self, dt)\n    local x = = 3\nend\nreturn M\n");
    Entity e = f.spawn("Bad", path);
    f.frame();
    CHECK(f.scripts.errorCount() == 1);
    CHECK(contains(f.scripts.lastError(), "scripts/bad.luau:3:"));
    CHECK_FALSE(f.scripts.loaded(path));
    CHECK(f.scripts.hasInstance(e));
    f.frame(); // not compiled again, not reported again
    CHECK(f.scripts.errorCount() == 1);

    // A missing file and a script that returns no table are errors too.
    f.spawn("Missing", "scripts/nope.luau");
    f.frame();
    CHECK(f.scripts.errorCount() == 2);
    CHECK(contains(f.scripts.lastError(), "scripts/nope.luau"));
    f.spawn("NoTable", f.write("notable.luau", "return 42\n"));
    f.frame();
    CHECK(f.scripts.errorCount() == 3);
    CHECK(contains(f.scripts.lastError(), "must return a table"));
}

TEST_CASE("a runtime error is reported, stops that instance only, and does not crash") {
    Fixture f;
    const std::string boom = f.write("boom.luau", "local M = {}\n"
                                                  "function M.update(self, dt)\n"
                                                  "    local t = nil\n"
                                                  "    t.x = 1\n"
                                                  "end\n"
                                                  "return M\n");
    const std::string fine = f.write("fine.luau", "local M = {}\n"
                                                  "function M.update(self, dt) self.n = (self.n or 0) + 1; self.entity:setName(tostring(self.n)) end\n"
                                                  "return M\n");
    Entity a = f.spawn("A", boom);
    Entity b = f.spawn("B", fine);
    f.frame();
    CHECK(f.scripts.errorCount() == 1);
    CHECK(contains(f.scripts.lastError(), "scripts/boom.luau:4:"));
    CHECK(f.scripts.failed(a));
    CHECK_FALSE(f.scripts.failed(b));
    f.frame();
    f.frame();
    CHECK(f.scripts.errorCount() == 1); // the failed instance is not called again
    CHECK(f.name(b) == "3");

    // error() with a message, and an error raised in start.
    Entity c = f.spawn("C", f.write("start.luau", "return { start = function(self) error('no good') end,\n"
                                                  "  update = function(self) self.entity:setName('ran') end }\n"));
    f.frame();
    CHECK(f.scripts.errorCount() == 2);
    CHECK(contains(f.scripts.lastError(), "scripts/start.luau:1: no good"));
    CHECK(f.scripts.failed(c));
    CHECK(f.name(c) == "C");
}

TEST_CASE("an endless loop is interrupted by the call budget") {
    Fixture f;
    f.scripts.setCallBudget(0.05);
    CHECK(f.scripts.callBudget() == doctest::Approx(0.05));
    Entity e = f.spawn("Loop", f.write("loop.luau", "local M = {}\n"
                                                    "function M.fixedUpdate(self, dt)\n"
                                                    "    while true do end\n"
                                                    "end\n"
                                                    "return M\n"));
    const auto t0 = std::chrono::steady_clock::now();
    f.frame();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    CHECK(seconds < 5.0);
    CHECK(f.scripts.errorCount() == 1);
    CHECK(contains(f.scripts.lastError(), "scripts/loop.luau:3:"));
    CHECK(contains(f.scripts.lastError(), "budget"));
    CHECK(f.scripts.failed(e));

    // pcall inside the script cannot swallow the interruption, and neither can a coroutine.
    CHECK_FALSE(f.scripts.run("while true do pcall(function() while true do end end) end", "swallow"));
    CHECK(contains(f.scripts.lastError(), "budget"));
    CHECK_FALSE(f.scripts.run("while true do coroutine.wrap(function() while true do end end)() end", "co"));
    // Endless recursion ends as an error as well.
    CHECK_FALSE(f.scripts.run("local function r() return 1 + r() end r()", "recurse"));
    // The engine still works afterwards.
    CHECK(f.scripts.run("assert(1 + 1 == 2)"));
}

TEST_CASE("lifecycle hooks run in order: start, fixedUpdate, update, destroy") {
    Fixture f;
    const std::string path = f.write("life.luau", kLifecycle);
    Entity e = f.spawn("", path);
    CHECK_FALSE(f.scripts.hasInstance(e));
    f.scripts.fixedUpdate(kDt);
    CHECK(f.name(e) == "SF");
    CHECK(f.scripts.hasInstance(e));
    f.scripts.update(kDt);
    CHECK(f.name(e) == "SFU");
    f.scripts.fixedUpdate(kDt);
    f.scripts.fixedUpdate(kDt);
    f.scripts.update(kDt);
    CHECK(f.name(e) == "SFUFFU"); // start only once

    // An entity whose first hook is update still starts first.
    Entity late = f.spawn("", path);
    f.scripts.update(kDt);
    CHECK(f.name(late) == "SU");

    // destroy(self) runs while the entity is still valid (destroy is deferred).
    f.world.destroy(e);
    f.scripts.collectDestroyed();
    CHECK(f.world.valid(e));
    CHECK(f.name(e) == "SFUFFUUD");
    CHECK_FALSE(f.scripts.hasInstance(e));
    f.world.flushDestroyed();
    CHECK(f.scripts.instanceCount() == 1);

    // Removing the Script component ends the instance too.
    f.world.remove<Script>(late);
    f.scripts.update(kDt);
    CHECK(f.name(late) == "SUD");
    CHECK(f.scripts.instanceCount() == 0);
    CHECK(f.scripts.errorCount() == 0);
}

TEST_CASE("destroying the engine calls destroy on live instances") {
    World world;
    PhysicsWorld physics(world);
    Fixture f; // only for the assets folder
    const std::string path = f.write("life.luau", kLifecycle);
    Entity e = world.create("");
    world.add<Script>(e, Script{path});
    {
        ScriptEngine scripts(world, physics);
        scripts.update(kDt);
        CHECK(world.get<Name>(e).value == "SU");
    }
    CHECK(world.get<Name>(e).value == "SUD");
}

TEST_CASE("self persists between calls and belongs to one entity") {
    Fixture f;
    const std::string path = f.write("count.luau", "local M = {}\n"
                                                   "function M.start(self) self.count = 0; self.step = #self.entity:name() end\n"
                                                   "function M.update(self, dt)\n"
                                                   "    self.count += self.step\n"
                                                   "    self:show()\n" // functions of the returned table are methods of self
                                                   "end\n"
                                                   "function M.show(self) self.entity:setName(self.entity:name():sub(1, self.step) .. self.count) end\n"
                                                   "return M\n");
    Entity a = f.spawn("a", path);
    Entity b = f.spawn("bb", path);
    for (int i = 0; i < 3; ++i) f.frame();
    CHECK(f.name(a) == "a3");
    CHECK(f.name(b) == "bb6");
    CHECK(f.scripts.errorCount() == 0);
    CHECK_FALSE(f.scripts.bytecode(path).empty()); // compiled once, shared by both
}

TEST_CASE("transform binding round trip") {
    Fixture f;
    Entity e = f.spawn("T", f.write("move.luau", R"lua(
local M = {}
local function near(a, b) return vector.magnitude(a - b) < 1e-4 end
function M.start(self)
    local e = self.entity
    assert(near(e:position(), vec3(1, 2, 3)), "position read")
    e:setPosition(e:position() + vec3(10, 0, -1))
    assert(near(e:position(), vec3(11, 2, 2)), "position round trip")
    e:setScale(vec3(1, 2, 3))
    assert(near(e:scale(), vec3(1, 2, 3)), "scale round trip")
    e:setScale(2)
    e:setEuler(vec3(15, 60, -30))
    assert(near(e:euler(), vec3(15, 60, -30)), "euler round trip")
    e:setEuler(vec3(0, 90, 0))
    local q = e:rotation()
    assert(near(q * vec3(0, 0, -1), vec3(-1, 0, 0)), "yaw 90 turns forward to -X")
    e:setRotation(quat.angleAxis(90, vec3(1, 0, 0)))
    assert(near(quat.rotate(e:rotation(), vec3(0, 0, -1)), vec3(0, 1, 0)), "pitch 90 turns forward up")
    assert(tostring(e):find("Entity") == 1)
    assert(typeof(e) == "Entity")
    assert(e == self.entity and e:valid())
end
return M
)lua"));
    f.world.get<Transform>(e).position = {1, 2, 3};
    f.frame();
    CHECK(f.scripts.lastError() == "");
    const Transform& t = f.world.get<Transform>(e);
    CHECK(t.position.x == doctest::Approx(11.0f));
    CHECK(t.position.y == doctest::Approx(2.0f));
    CHECK(t.position.z == doctest::Approx(2.0f));
    CHECK(t.scale.x == doctest::Approx(2.0f));
    const vec3 forward = t.rotation * vec3(0, 0, -1);
    CHECK(forward.y == doctest::Approx(1.0f));
}

TEST_CASE("vec3 and quat helpers") {
    Fixture f;
    CHECK(f.scripts.run(R"lua(
local function near(a, b) return vector.magnitude(a - b) < 1e-4 end
local v = vec3(1, 2, 3)
assert(type(v) == "vector" and v.x == 1 and v.y == 2 and v.z == 3)
assert(near(v + vec3(1, 1, 1) * 2, vec3(3, 4, 5)))
assert(near(vector.cross(vec3(1, 0, 0), vec3(0, 1, 0)), vec3(0, 0, 1)))
assert(near(vector.normalize(vec3(0, 3, 4)), vec3(0, 0.6, 0.8)))
assert(vec3() == vector.zero)
local yaw = quat.euler(0, 90, 0)
assert(near(quat.toEuler(quat.euler(10, 40, -20)), vec3(10, 40, -20)))
assert(near(quat.toEuler(quat.euler(vec3(0, -30, 0))), vec3(0, -30, 0)))
assert(near(yaw * vec3(0, 0, -1), vec3(-1, 0, 0)))
assert(near((yaw * yaw) * vec3(0, 0, -1), vec3(0, 0, 1)))
assert(near(quat.mul(yaw, quat.inverse(yaw)) * v, v))
assert(near(quat.slerp(quat.identity(), yaw, 0.5) * vec3(0, 0, -1), vector.normalize(vec3(-1, 0, -1))))
assert(near(quat.look(vec3(1, 0, 0)) * vec3(0, 0, -1), vec3(1, 0, 0)))
assert(near(quat.look(vec3(0, 1, 0)) * vec3(0, 0, -1), vec3(0, 1, 0)))
assert(tostring(yaw):find("quat") == 1)
assert(not pcall(quat.rotate, {}, v))           -- not a quat
assert(not pcall(quat.angleAxis, 90, vec3()))   -- zero axis
print("vec3", v, "quat", yaw)                   -- goes to the log
log.info("info", 1, true) log.warn("warn") log.error("error (expected in the test log)")
)lua"));
    CHECK(f.scripts.lastError() == "");
}

TEST_CASE("find by name, create and destroy entities") {
    Fixture f;
    Entity target = f.world.create("Target");
    Entity e = f.spawn("Finder", f.write("find.luau", R"lua(
local M = {}
function M.start(self)
    local t = world.find("Target")
    assert(t and t:name() == "Target")
    t:setPosition(vec3(0, 7, 0))
    assert(world.find("Nobody") == nil)
    assert(world.find("Finder") == self.entity)

    local made = world.create("Made", vec3(1, 2, 3))
    assert(made:valid() and made:position() == vec3(1, 2, 3))
    made:addRigidBody("dynamic", {mass = 3, restitution = 0.5, lockRotation = true})
    made:addSphereShape(0.25)
    assert(made:addMesh("cube") == false) -- no mesh library in a headless test
    self.made = made
    local floor = world.create("Floor")
    floor:addRigidBody("static")
    floor:addBoxShape(vec3(5, 0.5, 5))
    local zone = world.create("Zone")
    zone:addRigidBody("sensor")
    zone:addCapsuleShape(0.5, 1)
    assert(not pcall(made.addRigidBody, made, "bouncy"))
    world.create("Doomed"):destroy()
    world.destroy(world.create("Doomed2"))
end
return M
)lua"));
    f.scripts.update(kDt);
    CHECK(f.scripts.lastError() == "");
    CHECK(f.world.get<Transform>(target).position.y == doctest::Approx(7.0f));
    (void)e;

    Entity made = f.world.findByName("Made");
    REQUIRE(made != kNullEntity);
    CHECK(f.world.get<Transform>(made).position.z == doctest::Approx(3.0f));
    REQUIRE(f.world.has<RigidBody>(made));
    CHECK(f.world.get<RigidBody>(made).mass == doctest::Approx(3.0f));
    CHECK(f.world.get<RigidBody>(made).restitution == doctest::Approx(0.5f));
    CHECK(f.world.get<RigidBody>(made).lockRotation);
    CHECK(f.world.get<RigidBody>(made).type == RigidBody::Type::Dynamic);
    CHECK(f.world.get<CollisionShape>(made).type == CollisionShape::Type::Sphere);
    CHECK(f.world.get<CollisionShape>(made).radius == doctest::Approx(0.25f));
    Entity floor = f.world.findByName("Floor");
    REQUIRE(floor != kNullEntity);
    CHECK(f.world.get<RigidBody>(floor).type == RigidBody::Type::Static);
    CHECK(f.world.get<CollisionShape>(floor).halfExtents.x == doctest::Approx(5.0f));
    Entity zone = f.world.findByName("Zone");
    REQUIRE(zone != kNullEntity);
    CHECK(f.world.get<RigidBody>(zone).isSensor);
    CHECK(f.world.get<CollisionShape>(zone).type == CollisionShape::Type::Capsule);

    Entity doomed = f.world.findByName("Doomed");
    REQUIRE(doomed != kNullEntity);
    CHECK(f.world.pendingDestroy(doomed)); // deferred, like World::destroy
    CHECK(f.world.pendingDestroy(f.world.findByName("Doomed2")));
    f.world.flushDestroyed();
    CHECK(f.world.findByName("Doomed") == kNullEntity);
}

TEST_CASE("a script can attach a script to an entity it creates") {
    Fixture f;
    const std::string child = f.write("child.luau", "return { start = function(self) self.entity:setName('child started') end }\n");
    (void)child;
    f.spawn("Parent", f.write("parent.luau", "return { start = function(self)\n"
                                             "  self.kid = world.create('kid')\n"
                                             "  self.kid:addScript('scripts/child.luau')\n"
                                             "end }\n"));
    f.frame();
    f.frame();
    CHECK(f.world.findByName("child started") != kNullEntity);
    CHECK(f.scripts.instanceCount() == 2);
    CHECK(f.scripts.errorCount() == 0);
}

TEST_CASE("an invalid entity handle raises a script error instead of crashing") {
    Fixture f;
    Entity other = f.world.create("Other");
    Entity e = f.spawn("Holder", f.write("stale.luau", R"lua(
local M = {}
function M.start(self) self.other = world.find("Other") end
function M.update(self, dt)
    if not self.other:valid() then self.entity:setName("stale") end
    self.other:setPosition(vec3(1, 1, 1))
end
return M
)lua"));
    f.scripts.update(kDt);
    CHECK(f.scripts.errorCount() == 0);
    CHECK(f.world.get<Transform>(other).position.x == doctest::Approx(1.0f));

    f.world.destroyImmediate(other);
    f.scripts.update(kDt);
    CHECK(f.name(e) == "stale"); // valid() never raises
    CHECK(f.scripts.errorCount() == 1);
    CHECK(contains(f.scripts.lastError(), "scripts/stale.luau:6:"));
    CHECK(contains(f.scripts.lastError(), "invalid entity handle"));
    CHECK(f.scripts.failed(e));

    // Every entry point checks: methods, world.destroy, physics; wrong types too.
    CHECK(f.scripts.run(R"lua(
local e = world.create("temp")
assert(e:valid())
)lua"));
    Entity temp = f.world.findByName("temp");
    REQUIRE(temp != kNullEntity);
    f.world.destroyImmediate(temp);
    // A handle made up from a number or a table is not an entity.
    CHECK(f.scripts.run(R"lua(
local methods = {"name", "position", "rotation", "euler", "scale", "destroy"}
local holder = world.create("holder")
for _, m in methods do
    assert(not pcall(holder[m], 12345), m .. " accepted a number")
    assert(not pcall(holder[m], {}), m .. " accepted a table")
    assert(not pcall(holder[m]), m .. " accepted nothing")
end
assert(not pcall(holder.setPosition, holder, "here"))
assert(not pcall(physics.addImpulse, nil, vec3(1, 0, 0)))
assert(not pcall(world.destroy, 5))
)lua"));
    // A stale handle kept across the destroy: every entry point raises.
    CHECK(f.scripts.run("world.create('x')"));
    Entity x = f.world.findByName("x");
    f.spawn("Stale2", f.write("stale2.luau", R"lua(
local M = {}
function M.start(self) self.x = world.find("x") end
function M.update(self)
    local x = self.x
    if x:valid() then return end
    assert(not pcall(x.position, x))
    assert(not pcall(x.setScale, x, 2))
    assert(not pcall(x.destroy, x))
    assert(not pcall(x.addRigidBody, x))
    assert(not pcall(x.addScript, x, "scripts/stale2.luau"))
    assert(not pcall(physics.linearVelocity, x))
    assert(not pcall(physics.setLinearVelocity, x, vec3(1, 0, 0)))
    assert(not pcall(world.destroy, x))
    assert(tostring(x) ~= nil)
    self.entity:setName("checked")
end
return M
)lua"));
    f.scripts.update(kDt);
    f.world.destroyImmediate(x);
    const size_t before = f.scripts.errorCount();
    f.scripts.update(kDt);
    CHECK(f.scripts.errorCount() == before);
    CHECK(f.world.findByName("checked") != kNullEntity);
}

TEST_CASE("physics bindings: raycast against a static body, velocity and impulse") {
    Fixture f;
    Entity floor = f.world.create(Transform{{0, -0.5f, 0}}, "Floor");
    f.world.add<RigidBody>(floor, RigidBody::fixed());
    f.world.add<CollisionShape>(floor, CollisionShape::box({20, 0.5f, 20}));
    Entity ball = f.world.create(Transform{{0, 5, 0}}, "Ball");
    RigidBody rb;
    rb.gravityScale = 0.0f;
    f.world.add<RigidBody>(ball, rb);
    f.world.add<CollisionShape>(ball, CollisionShape::sphere(0.5f));

    Entity e = f.spawn("Caster", f.write("ray.luau", R"lua(
local M = {}
function M.start(self)
    local ball = world.find("Ball")
    local hit = physics.raycast(vec3(3, 4, 0), vec3(0, -2, 0), 100) -- direction need not be normalized
    assert(hit, "the ray should hit the floor")
    assert(hit.entity == world.find("Floor"))
    assert(math.abs(hit.distance - 4) < 1e-3)
    assert(vector.magnitude(hit.point - vec3(3, 0, 0)) < 1e-3)
    assert(vector.magnitude(hit.normal - vec3(0, 1, 0)) < 1e-3)
    assert(physics.raycast(vec3(3, 4, 0), vec3(0, 1, 0), 100) == nil, "nothing above")
    assert(physics.raycast(vec3(3, 4, 0), vec3(0, -1, 0), 2) == nil, "too short")
    assert(physics.raycast(vec3(0, 9, 0), vec3(0, -1, 0)).entity == ball)
    assert(physics.raycast(vec3(0, 9, 0), vec3(0, -1, 0), 100, ball).entity == hit.entity, "ignore the ball")
    assert(not pcall(physics.raycast, vec3(), vec3()))
    self.entity:setPosition(hit.point)

    physics.setLinearVelocity(ball, vec3(2, 0, 0))
    assert(vector.magnitude(physics.linearVelocity(ball) - vec3(2, 0, 0)) < 1e-4)
    physics.addImpulse(ball, vec3(0, 0, 3)) -- 1 kg: +3 m/s
end
return M
)lua"));
    f.frame();
    CHECK(f.scripts.lastError() == "");
    CHECK(f.world.get<Transform>(e).position.x == doctest::Approx(3.0f));
    CHECK(f.world.get<Transform>(e).position.y == doctest::Approx(0.0f).epsilon(0.01));
    const vec3 v = f.physics.linearVelocity(ball);
    CHECK(v.x == doctest::Approx(2.0f).epsilon(0.02));
    CHECK(v.z == doctest::Approx(3.0f).epsilon(0.02));
    CHECK(f.world.get<Transform>(ball).position.x > 0.01f); // it moved in the step that followed
}

TEST_CASE("contact events reach onContact of both entities") {
    Fixture f;
    const std::string path = f.write("contact.luau", R"lua(
local M = {}
function M.onContact(self, other, event)
    if event.type == "begin" then
        assert(typeof(event.point) == "vector" and typeof(event.normal) == "vector" and event.speed >= 0)
        self.entity:setName(self.entity:name() .. ">" .. other:name():match("^%a+") .. (event.normal.y < 0 and "(below)" or "(above)"))
    end
end
return M
)lua");
    Entity floor = f.world.create(Transform{{0, -0.5f, 0}}, "Floor");
    f.world.add<RigidBody>(floor, RigidBody::fixed());
    f.world.add<CollisionShape>(floor, CollisionShape::box({20, 0.5f, 20}));
    f.world.add<Script>(floor, Script{path});
    Entity ball = f.world.create(Transform{{0, 1.0f, 0}}, "Ball");
    f.world.add<RigidBody>(ball);
    f.world.add<CollisionShape>(ball, CollisionShape::sphere(0.5f));
    f.world.add<Script>(ball, Script{path});
    for (int i = 0; i < 120 && f.name(ball) == "Ball"; ++i) f.frame();
    CHECK(f.name(ball) == "Ball>Floor(below)"); // the normal points from self toward other
    CHECK(f.name(floor) == "Floor>Ball(above)");
    CHECK(f.scripts.errorCount() == 0);
}

TEST_CASE("hot reload swaps code, keeps data, and falls back on a syntax error") {
    Fixture f;
    const char* v1 = "local M = {}\n"
                     "function M.start(self) self.count = self.count or 0; self.starts = (self.starts or 0) + 1 end\n"
                     "function M.update(self, dt) self.count += 1; self.entity:setName('v1:' .. self.count) end\n"
                     "return M\n";
    const std::string path = f.write("live.luau", v1);
    Entity e = f.spawn("", path);
    f.frame();
    f.frame();
    CHECK(f.name(e) == "v1:2");

    f.watcher.poll(); // nothing changed
    f.frame();
    CHECK(f.name(e) == "v1:3");

    // New code; self.count survives, start runs again on the new instance.
    f.rewrite("live.luau",
              "local M = {}\n"
              "function M.start(self) self.count = self.count or 0; self.starts = (self.starts or 0) + 1 end\n"
              "function M.update(self, dt) self.count += 10; self.entity:setName('v2:' .. self.count .. ':' .. self.starts) end\n"
              "return M\n",
              2);
    f.frame();
    CHECK(f.name(e) == "v2:13:2");
    CHECK(f.scripts.errorCount() == 0);

    // A syntax error: reported, and the old version keeps running.
    f.rewrite("live.luau", "local M = {}\nfunction M.update(self, dt) self.count += end\nreturn M\n", 4);
    CHECK(f.scripts.errorCount() == 1);
    CHECK(contains(f.scripts.lastError(), "scripts/live.luau:2:"));
    CHECK(f.scripts.loaded(path));
    f.frame();
    CHECK(f.name(e) == "v2:23:2");
    CHECK_FALSE(f.scripts.failed(e));

    // So does a file that compiles but fails when it runs.
    f.rewrite("live.luau", "error('top level')\n", 6);
    CHECK(f.scripts.errorCount() == 2);
    f.frame();
    CHECK(f.name(e) == "v2:33:2");

    // Fixed again.
    f.rewrite("live.luau",
              "local M = {}\n"
              "function M.update(self, dt) self.entity:setName('v3:' .. self.count) end\n"
              "return M\n",
              8);
    f.frame();
    CHECK(f.name(e) == "v3:33");
    CHECK(f.scripts.errorCount() == 2);
}

TEST_CASE("hot reload revives a file that never compiled and an instance that failed") {
    Fixture f;
    const std::string path = f.write("late.luau", "return {");
    Entity e = f.spawn("", path);
    f.frame();
    CHECK(f.scripts.errorCount() == 1);
    f.rewrite("late.luau", "return { start = function(self) self.entity:setName('started') end,\n"
                           "  update = function(self) error('oops') end }\n", 2);
    f.frame();
    CHECK(f.name(e) == "started");
    CHECK(f.scripts.failed(e));
    CHECK(f.scripts.errorCount() == 2);

    // reload() by hand does the same as the watcher.
    f.write("late.luau", "return { update = function(self) self.entity:setName('fixed') end }\n");
    CHECK(f.scripts.reload(path));
    CHECK_FALSE(f.scripts.failed(e));
    f.frame();
    CHECK(f.name(e) == "fixed");
    CHECK_FALSE(f.scripts.reload("scripts/unused.luau"));
}

TEST_CASE("scripts are sandboxed") {
    Fixture f;
    CHECK(f.scripts.run(R"lua(
assert(io == nil, "no io library")
assert(os.execute == nil and os.remove == nil and os.rename == nil and os.exit == nil and os.getenv == nil)
assert(loadstring == nil and load == nil and dofile == nil and loadfile == nil)
assert(not pcall(require, "../outside.luau") and not pcall(require, "/etc/passwd")) -- require stays in the assets folder
assert(package == nil and debug.getregistry == nil and debug.sethook == nil)
-- The libraries and the entity API are read-only.
assert(not pcall(function() string.rep = nil end))
assert(not pcall(function() world.find = nil end))
assert(not pcall(function() math.huge = 1 end))
assert(not pcall(function() getmetatable("").__index = {} end))
local e = world.create("sandbox")
assert(getmetatable(e) == "locked")
assert(not pcall(setmetatable, e, {}))
assert(getmetatable(quat.identity()) == "locked")
)lua"));
    CHECK(f.scripts.lastError() == "");

    // Globals written by one chunk are not seen by another, nor by script files.
    CHECK(f.scripts.run("leak = 5; assert(leak == 5)"));
    CHECK(f.scripts.run("assert(leak == nil)"));
    CHECK(f.scripts.run("print = nil")); // only shadows it in this chunk
    CHECK(f.scripts.run("assert(type(print) == 'function')"));
    Entity e = f.spawn("", f.write("globals.luau", "return { start = function(self) self.entity:setName(tostring(leak)) end }\n"));
    f.frame();
    CHECK(f.name(e) == "nil");

    // run() reports compile and runtime errors with chunk name and line.
    CHECK_FALSE(f.scripts.run("local = 1", "console"));
    CHECK(contains(f.scripts.lastError(), "console:1:"));
    CHECK_FALSE(f.scripts.run("\nerror('bad')", "console"));
    CHECK(contains(f.scripts.lastError(), "console:2: bad"));
    CHECK_FALSE(f.scripts.run("error({})", "console")); // a non-string error value
}

TEST_CASE("input, time and audio bindings without and with their services") {
    Fixture f;
    // No Input / Audio attached: everything reads as idle.
    CHECK(f.scripts.run(R"lua(
assert(input.down("Space") == false and input.pressed("W") == false and input.mouseDown("left") == false)
local dx, dy = input.mouseDelta()
assert(dx == 0 and dy == 0)
assert(audio.play("sounds/none.wav") == false)
assert(not pcall(input.down, "NoSuchKey"))
assert(not pcall(input.mouseDown, "fourth"))
assert(time.now() == 0)
)lua"));
    CHECK(f.scripts.lastError() == "");

    Input in;
    f.scripts.setInput(&in);
    in.beginFrame();
    in.onKey(SDL_SCANCODE_SPACE, true);
    in.onMouseButton(MouseButton::Right, true);
    in.onMouseMove({10, 10}, {3, -2});
    Entity e = f.spawn("", f.write("input.luau", R"lua(
local M = {}
function M.fixedUpdate(self, dt)
    assert(math.abs(time.dt() - dt) < 1e-6)
    self.fixed = (self.fixed or "") .. (input.pressed("Space") and "P" or "-")
end
function M.update(self, dt)
    local dx, dy = input.mouseDelta()
    self.entity:setName(string.format("%s %s %s %s %d,%d %.3f", self.fixed, tostring(input.down("space")),
        tostring(input.pressed("Space")), tostring(input.mouseDown("right")), dx, dy, time.now()))
end
return M
)lua"));
    f.scripts.fixedUpdate(kDt);
    in.consumeStepEdges(); // what the Application does after each fixed step
    f.scripts.fixedUpdate(kDt);
    f.scripts.update(kDt);
    CHECK(f.scripts.lastError() == "");
    CHECK(f.name(e) == "P- true true true 3,-2 0.033"); // the tap is seen by exactly one fixed step
    in.beginFrame();
    f.scripts.update(kDt);
    CHECK(f.name(e) == "P- true false true 0,0 0.033"); // held, but no longer "pressed"
}

TEST_CASE("the README door example works") {
    Fixture f;
    Input in;
    f.scripts.setInput(&in);
    Entity door = f.world.create(Transform{{1, 0, 0}}, "Door");
    f.world.add<Script>(door, Script{f.write("door.luau", R"lua(
local Door = {}

function Door.start(self)                 -- once, before the first update
    self.closed = self.entity:position()
    self.open = 0                         -- 0 closed .. 1 open
    self.wanted = 0
end

function Door.fixedUpdate(self, dt)       -- every fixed step (60 Hz)
    if input.pressed("E") then self.wanted = 1 - self.wanted end
    self.open = math.clamp(self.open + (self.wanted * 2 - 1) * dt, 0, 1)
    self.entity:setPosition(self.closed + vec3(0, 2.5 * self.open, 0))
end

function Door.onContact(self, other, event)   -- needs a RigidBody + CollisionShape
    if event.type == "begin" then log.info(`{other:name()} hit the door at {event.speed} m/s`) end
end

return Door
)lua")});
    f.frame();
    CHECK(f.world.get<Transform>(door).position.y == doctest::Approx(0.0f));
    in.beginFrame();
    in.onKey(SDL_SCANCODE_E, true);
    for (int i = 0; i < 90; ++i) {
        f.frame();
        in.consumeStepEdges();
    }
    CHECK(f.world.get<Transform>(door).position.y == doctest::Approx(2.5f));
    CHECK(f.world.get<Transform>(door).position.x == doctest::Approx(1.0f));
    CHECK(f.scripts.errorCount() == 0);
}

TEST_CASE("Script is a reflected component and a Scene creates its engine lazily") {
    const ComponentInfo* info = components().find("Script");
    REQUIRE(info != nullptr);
    REQUIRE(info->findField("Path") != nullptr);
    CHECK(info->findField("Path")->type == FieldType::String);
    CHECK(info->saved);

    Fixture f; // assets folder for the script file
    const std::string path = f.write("life.luau", kLifecycle);
    Scene scene;
    scene.scriptFixedUpdate(kDt);
    scene.scriptUpdate(kDt);
    scene.scriptContacts();
    scene.scriptCollectDestroyed();
    CHECK_FALSE(scene.hasScripts()); // no Script component: nothing is created

    Entity e = scene.world().create("");
    info->add(scene.world(), e);
    info->findField("Path")->as<std::string>(info->get(scene.world(), e)) = path;
    scene.scriptFixedUpdate(kDt);
    CHECK(scene.hasScripts());
    scene.physics().step(kDt);
    scene.scriptContacts();
    scene.scriptUpdate(kDt);
    CHECK(scene.world().get<Name>(e).value == "SFU");
    scene.world().destroy(e);
    scene.scriptCollectDestroyed();
    CHECK(scene.world().get<Name>(e).value == "SFUD");
    scene.world().flushDestroyed();
    CHECK(scene.scripts().instanceCount() == 0);
    CHECK(scene.scripts().errorCount() == 0);
}

} // TEST_SUITE
