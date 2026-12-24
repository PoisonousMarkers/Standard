#include "scripting/ScriptEngine.h"
#include "assets/AssetWatcher.h"
#include "assets/Assets.h"
#include "audio/Audio.h"
#include "audio/AudioComponents.h"
#include "cinematic/Cutscene.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "core/WallClock.h"
#include "input/Input.h"
#include "math/BigNum.h"
#include "navigation/Navigation.h"
#include "particles/Particles.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/MeshLibrary.h"
#include "save/SaveSystem.h"
#include "fluid/FluidSystem.h"
#include "terrain/Terrain.h"
#include "terrain/TerrainTools.h"
#include "scene/Components.h"
#include "ui/Text.h"
#include "ui/UiContext.h"
#include "ui/UiDocument.h"
#include <SDL3/SDL_keyboard.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <functional>
#include <limits>
#include <optional>
#include <lua.h>
#include <luacode.h>
#include <lualib.h>
#include <type_traits>
#include <set>
#include <unordered_map>
#include <variant>
#include <vector>

namespace sd {

namespace {

// Entities are tagged light userdata: no allocation, compare with ==, usable as
// table keys. The pointer value is the entity id + 1.
constexpr int kEntityTag = 1;

// One loaded .luau file, shared by every entity that uses it.
struct Module {
    std::string path;
    std::string bytecode;      // of the version that is running
    int ref = LUA_NOREF;       // the table the file returned
    int metaRef = LUA_NOREF;   // {__index = that table}: metatable of every self
    WatchId watch = kNullWatch;
    bool hasStart = false;
    bool hasUpdate = false;
    bool hasFixedUpdate = false;
    bool hasContact = false;
    bool hasDestroy = false;
    bool hasSave = false;
    bool hasLoad = false;
    bool hasQuit = false;
    double budget = -1.0; // script.setBudget: this file's call budget (< 0: the engine's)
};

// A file loaded with require(path): its return value, cached until the file changes.
struct Required {
    std::string path;
    int ref = LUA_NOREF; // the value the file returned
    bool loading = false; // running its chunk now (a require cycle if it is asked for again)
    WatchId watch = kNullWatch;
};

// One entity's running script.
struct Instance {
    Entity entity = kNullEntity;
    Module* module = nullptr;
    int selfRef = LUA_NOREF;
    bool started = false;
    bool failed = false; // raised an error: not called again until the file reloads
};

} // namespace

struct ScriptEngine::Impl {
    Impl(World& w, PhysicsWorld& p) : world(w), physics(p) {}

    World& world;
    PhysicsWorld& physics;
    const Input* input = nullptr;
    Audio* audio = nullptr;
    MeshLibrary* meshes = nullptr;
    AssetWatcher* watcher = nullptr;
    Navigation* nav = nullptr;
    SaveSystem* saves = nullptr;
    UiContext* ui = nullptr;
    Environment* env = nullptr;
    bool movedWallClock = false; // time.setWallClockOffset was called: reset when the engine goes
    // Expires when the engine shuts down, so UI callbacks into Luau become no-ops.
    std::shared_ptr<bool> uiAlive = std::make_shared<bool>(true);

    lua_State* L = nullptr;
    int quatMetaRef = LUA_NOREF;

    // Time budget of the outermost call into a script.
    double budget = 0.1;
    double activeBudget = 0.1; // of the call running now (script.setBudget may change it)
    double callStart = 0.0;
    double deadline = 0.0;
    int callDepth = 0;
    unsigned interruptCount = 0;
    bool overBudget = false;

    // What the `time` and `input` libraries report.
    double now = 0.0;
    float dt = 0.0f;
    bool inFixedUpdate = false;

    std::unordered_map<std::string, std::unique_ptr<Module>> modules;
    std::vector<std::unique_ptr<Instance>> instances; // in creation order
    std::unordered_map<Entity, Instance*> byEntity;
    std::unordered_map<std::string, SoundRef> sounds;
    // require(): loaded files, and for every file the files that required it (hot reload
    // of a dependency reloads its dependents).
    std::unordered_map<std::string, std::unique_ptr<Required>> required;
    std::unordered_map<std::string, std::set<std::string>> dependents;
    Instance* current = nullptr; // whose hook is running (script.setBudget)
    std::function<void(int)> quitHandler; // app.quit; without one the request is only recorded
    std::optional<int> quitRequest;

    size_t errors = 0;
    std::string lastError;

    void open();
    void report(const std::string& message, const char* note = "");
    // budgetOverride >= 0: the budget of this call if it is the outermost one.
    bool pcall(lua_State* T, int nargs, int nresults, double budgetOverride = -1.0);
    bool compile(std::string_view source, const std::string& displayName, std::string& bytecode);
    // error != nullptr: a failure is stored there instead of being reported (require
    // raises it in the calling script, which reports it once).
    bool pcall(lua_State* T, int nargs, int nresults, double budgetOverride, std::string* error);
    bool compile(std::string_view source, const std::string& displayName, std::string& bytecode, std::string* error);
    // Runs bytecode in a fresh sandboxed thread; leaves `nresults` values on L.
    bool execute(const std::string& bytecode, const std::string& displayName, int nresults,
                 std::string* error = nullptr);

    Module& module(const std::string& path);
    bool load(Module& m);
    bool reload(Module& m);
    void watch(Module& m);
    void unwatch(Module& m);
    // require(path): pushes the file's value onto T, or raises a script error on T.
    void require(lua_State* T, const std::string& path, const std::string& requirer);
    void watchRequired(Required& r);
    // A watched file changed: reload it and everything that (transitively) required it.
    bool fileChanged(const std::string& path);

    int newSelf(Entity e, const Module& m);
    bool alive(const Instance& inst) const;
    void reap();
    void createInstances();
    void sync();
    template <typename PushArgs> void call(Instance& inst, const char* hook, int nargs, PushArgs&& pushArgs);
    void call(Instance& inst, const char* hook) {
        call(inst, hook, 0, [] {});
    }
};

namespace {

using Impl = ScriptEngine::Impl;

Impl& state(lua_State* L) {
    return *static_cast<Impl*>(lua_callbacks(L)->userdata);
}

// --- Values -------------------------------------------------------------------

void pushEntity(lua_State* L, Entity e) {
    const uintptr_t id = static_cast<uintptr_t>(entt::to_integral(e)) + 1;
    lua_pushlightuserdatatagged(L, reinterpret_cast<void*>(id), kEntityTag);
}

bool isEntity(lua_State* L, int idx) {
    return lua_type(L, idx) == LUA_TLIGHTUSERDATA && lua_lightuserdatatag(L, idx) == kEntityTag;
}

// The handle at idx, which may name a destroyed entity. Raises if it is not a handle.
Entity toEntity(lua_State* L, int idx) {
    if (!isEntity(L, idx)) luaL_typeerror(L, idx, "Entity");
    const uintptr_t id = reinterpret_cast<uintptr_t>(lua_tolightuserdatatagged(L, idx, kEntityTag));
    return static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(id - 1));
}

// The live entity at idx. A stale handle is a script error, never a crash.
Entity checkEntity(lua_State* L, int idx) {
    const Entity e = toEntity(L, idx);
    if (!state(L).world.valid(e)) luaL_error(L, "invalid entity handle (the entity was destroyed)");
    return e;
}

Transform& checkTransform(lua_State* L, int idx) {
    const Entity e = checkEntity(L, idx);
    Transform* t = state(L).world.tryGet<Transform>(e);
    if (!t) luaL_error(L, "entity has no Transform");
    return *t;
}

vec3 checkVec3(lua_State* L, int idx) {
    const float* v = luaL_checkvector(L, idx);
    return {v[0], v[1], v[2]};
}

void pushVec3(lua_State* L, const vec3& v) {
    lua_pushvector(L, v.x, v.y, v.z);
}

// Quaternions are tables {x, y, z, w} (named fields) with a shared metatable.
void pushQuat(lua_State* L, const quat& q) {
    lua_createtable(L, 0, 4);
    lua_pushnumber(L, q.x);
    lua_rawsetfield(L, -2, "x");
    lua_pushnumber(L, q.y);
    lua_rawsetfield(L, -2, "y");
    lua_pushnumber(L, q.z);
    lua_rawsetfield(L, -2, "z");
    lua_pushnumber(L, q.w);
    lua_rawsetfield(L, -2, "w");
    lua_getref(L, state(L).quatMetaRef);
    lua_setmetatable(L, -2);
}

quat checkQuat(lua_State* L, int idx) {
    if (!lua_istable(L, idx)) luaL_typeerror(L, idx, "quat");
    float c[4];
    static const char* const kNames[4] = {"x", "y", "z", "w"};
    for (int i = 0; i < 4; ++i) {
        lua_rawgetfield(L, idx, kNames[i]);
        if (!lua_isnumber(L, -1)) luaL_typeerror(L, idx, "quat");
        c[i] = static_cast<float>(lua_tonumber(L, -1));
        lua_pop(L, 1);
    }
    return quat(c[3], c[0], c[1], c[2]); // glm: w first
}

// Optional field of an options table at idx (which may be absent).
float optField(lua_State* L, int idx, const char* name, float fallback) {
    if (!lua_istable(L, idx)) return fallback;
    lua_rawgetfield(L, idx, name);
    const float v = lua_isnumber(L, -1) ? static_cast<float>(lua_tonumber(L, -1)) : fallback;
    lua_pop(L, 1);
    return v;
}

bool optField(lua_State* L, int idx, const char* name, bool fallback) {
    if (!lua_istable(L, idx)) return fallback;
    lua_rawgetfield(L, idx, name);
    const bool v = lua_isnil(L, -1) ? fallback : lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return v;
}

// All arguments converted like print does, separated by spaces.
std::string joinArgs(lua_State* L) {
    std::string out;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len); // pushes the string
        if (i > 1) out += ' ';
        out.append(s, len);
        lua_pop(L, 1);
    }
    return out;
}

// --- vec3 / quat --------------------------------------------------------------

int l_vec3(lua_State* L) {
    const double x = luaL_optnumber(L, 1, 0.0);
    const double y = luaL_optnumber(L, 2, 0.0);
    const double z = luaL_optnumber(L, 3, 0.0);
    lua_pushvector(L, static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
    return 1;
}

int l_quatIdentity(lua_State* L) {
    pushQuat(L, quat(1.0f, 0.0f, 0.0f, 0.0f));
    return 1;
}

// quat.euler(vec3(pitch, yaw, roll)) or quat.euler(pitch, yaw, roll), degrees.
int l_quatEuler(lua_State* L) {
    vec3 deg;
    if (lua_isvector(L, 1)) deg = checkVec3(L, 1);
    else
        deg = vec3(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_optnumber(L, 2, 0.0)),
                   static_cast<float>(luaL_optnumber(L, 3, 0.0)));
    pushQuat(L, quat(glm::radians(deg)));
    return 1;
}

int l_quatToEuler(lua_State* L) {
    pushVec3(L, glm::degrees(glm::eulerAngles(checkQuat(L, 1))));
    return 1;
}

int l_quatAngleAxis(lua_State* L) {
    const float deg = static_cast<float>(luaL_checknumber(L, 1));
    const vec3 axis = checkVec3(L, 2);
    const float len = glm::length(axis);
    if (len < 1e-6f) luaL_argerror(L, 2, "axis must not be zero");
    pushQuat(L, glm::angleAxis(glm::radians(deg), axis / len));
    return 1;
}

int l_quatMul(lua_State* L) {
    const quat a = checkQuat(L, 1);
    if (lua_isvector(L, 2)) pushVec3(L, a * checkVec3(L, 2));
    else pushQuat(L, glm::normalize(a * checkQuat(L, 2)));
    return 1;
}

int l_quatRotate(lua_State* L) {
    pushVec3(L, checkQuat(L, 1) * checkVec3(L, 2));
    return 1;
}

int l_quatInverse(lua_State* L) {
    pushQuat(L, glm::inverse(checkQuat(L, 1)));
    return 1;
}

int l_quatSlerp(lua_State* L) {
    const quat a = checkQuat(L, 1);
    const quat b = checkQuat(L, 2);
    pushQuat(L, glm::slerp(a, b, static_cast<float>(luaL_checknumber(L, 3))));
    return 1;
}

// Rotation whose forward (-Z) points along `direction`.
int l_quatLook(lua_State* L) {
    const vec3 dir = checkVec3(L, 1);
    vec3 up = lua_isnoneornil(L, 2) ? vec3(0.0f, 1.0f, 0.0f) : checkVec3(L, 2);
    const float len = glm::length(dir);
    if (len < 1e-6f) luaL_argerror(L, 1, "direction must not be zero");
    const vec3 d = dir / len;
    if (std::abs(glm::dot(d, glm::normalize(up))) > 0.9999f) up = vec3(1.0f, 0.0f, 0.0f); // looking straight up/down
    pushQuat(L, glm::quatLookAt(d, up));
    return 1;
}

int l_quatToString(lua_State* L) {
    const quat q = checkQuat(L, 1);
    lua_pushfstring(L, "quat(%f, %f, %f, %f)", q.x, q.y, q.z, q.w);
    return 1;
}

// --- Entity methods -----------------------------------------------------------

int l_entityValid(lua_State* L) {
    lua_pushboolean(L, state(L).world.valid(toEntity(L, 1)));
    return 1;
}

int l_entityToString(lua_State* L) {
    const Entity e = toEntity(L, 1);
    lua_pushfstring(L, "Entity(%d)", static_cast<int>(entt::to_entity(e)));
    return 1;
}

int l_entityName(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const Name* n = state(L).world.tryGet<Name>(e);
    lua_pushstring(L, n ? n->value.c_str() : "");
    return 1;
}

int l_entitySetName(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).world.add<Name>(e, Name{luaL_checkstring(L, 2)});
    return 0;
}

int l_entityPosition(lua_State* L) {
    pushVec3(L, checkTransform(L, 1).position);
    return 1;
}

int l_entitySetPosition(lua_State* L) {
    Transform& t = checkTransform(L, 1);
    t.position = checkVec3(L, 2);
    return 0;
}

int l_entityRotation(lua_State* L) {
    pushQuat(L, checkTransform(L, 1).rotation);
    return 1;
}

int l_entitySetRotation(lua_State* L) {
    Transform& t = checkTransform(L, 1);
    t.rotation = glm::normalize(checkQuat(L, 2));
    return 0;
}

int l_entityEuler(lua_State* L) {
    pushVec3(L, glm::degrees(glm::eulerAngles(checkTransform(L, 1).rotation)));
    return 1;
}

int l_entitySetEuler(lua_State* L) {
    Transform& t = checkTransform(L, 1);
    t.rotation = quat(glm::radians(checkVec3(L, 2)));
    return 0;
}

int l_entityScale(lua_State* L) {
    pushVec3(L, checkTransform(L, 1).scale);
    return 1;
}

int l_entitySetScale(lua_State* L) {
    Transform& t = checkTransform(L, 1);
    t.scale = lua_isnumber(L, 2) ? vec3(static_cast<float>(lua_tonumber(L, 2))) : checkVec3(L, 2);
    return 0;
}

int l_entityDestroy(lua_State* L) {
    state(L).world.destroy(checkEntity(L, 1)); // deferred to the end of the frame
    return 0;
}

// entity:addMesh(name, color?) -> true if the mesh library has it.
int l_entityAddMesh(lua_State* L) {
    Impl& s = state(L);
    const Entity e = checkEntity(L, 1);
    const char* name = luaL_checkstring(L, 2);
    const vec3 color = lua_isnoneornil(L, 3) ? vec3(1.0f) : checkVec3(L, 3);
    if (!s.meshes) { // headless (tests, tools): nothing to draw with
        lua_pushboolean(L, 0);
        return 1;
    }
    MeshRef mesh = s.meshes->get(name);
    if (!mesh) luaL_error(L, "unknown mesh '%s'", name);
    Material material;
    material.color = vec4(color, 1.0f);
    s.world.add<MeshRenderer>(e, MeshRenderer{std::move(mesh), material, true});
    lua_pushboolean(L, 1);
    return 1;
}

int l_entitySetColor(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const vec3 color = checkVec3(L, 2);
    if (MeshRenderer* mr = state(L).world.tryGet<MeshRenderer>(e)) mr->material.color = vec4(color, mr->material.color.a);
    return 0;
}

// entity:setPaintLoss(loss, options?): paint flaking off the entity (PaintLayer, added if
// missing). options: flakeSize, seed, seamGlow, underGrid.
int l_entitySetPaintLoss(lua_State* L) {
    Impl& s = state(L);
    const Entity e = checkEntity(L, 1);
    const float loss = std::clamp(static_cast<float>(luaL_checknumber(L, 2)), 0.0f, 1.0f);
    if (!lua_isnoneornil(L, 3)) luaL_checktype(L, 3, LUA_TTABLE);
    PaintLayer* paint = s.world.tryGet<PaintLayer>(e);
    if (!paint) paint = &s.world.add<PaintLayer>(e, PaintLayer{});
    paint->loss = loss;
    paint->flakeSize = optField(L, 3, "flakeSize", paint->flakeSize);
    paint->seed = optField(L, 3, "seed", paint->seed);
    paint->seamGlow = optField(L, 3, "seamGlow", paint->seamGlow);
    paint->underGrid = optField(L, 3, "underGrid", paint->underGrid);
    return 0;
}

// entity:paintLoss() -> the entity's PaintLayer loss (0 without one).
int l_entityPaintLoss(lua_State* L) {
    const PaintLayer* paint = state(L).world.tryGet<PaintLayer>(checkEntity(L, 1));
    lua_pushnumber(L, paint ? paint->loss : 0.0);
    return 1;
}

// entity:addRigidBody(kind = "dynamic", options?)
int l_entityAddRigidBody(lua_State* L) {
    static const char* const kKinds[] = {"dynamic", "static", "kinematic", "sensor", nullptr};
    const Entity e = checkEntity(L, 1);
    const int kind = luaL_checkoption(L, 2, "dynamic", kKinds);
    if (!lua_isnoneornil(L, 3)) luaL_checktype(L, 3, LUA_TTABLE);
    RigidBody rb;
    switch (kind) {
    case 1: rb = RigidBody::fixed(); break;
    case 2: rb = RigidBody::kinematic(); break;
    case 3: rb = RigidBody::sensor(); break;
    default: break;
    }
    rb.mass = optField(L, 3, "mass", rb.mass);
    rb.friction = optField(L, 3, "friction", rb.friction);
    rb.restitution = optField(L, 3, "restitution", rb.restitution);
    rb.linearDamping = optField(L, 3, "linearDamping", rb.linearDamping);
    rb.angularDamping = optField(L, 3, "angularDamping", rb.angularDamping);
    rb.gravityScale = optField(L, 3, "gravityScale", rb.gravityScale);
    rb.isSensor = optField(L, 3, "sensor", rb.isSensor);
    rb.continuous = optField(L, 3, "continuous", rb.continuous);
    rb.lockRotation = optField(L, 3, "lockRotation", rb.lockRotation);
    state(L).world.add<RigidBody>(e, rb);
    return 0;
}

int l_entityAddBoxShape(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const vec3 half = lua_isnoneornil(L, 2) ? vec3(0.5f) : checkVec3(L, 2);
    state(L).world.add<CollisionShape>(e, CollisionShape::box(half));
    return 0;
}

int l_entityAddSphereShape(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).world.add<CollisionShape>(e, CollisionShape::sphere(static_cast<float>(luaL_optnumber(L, 2, 0.5))));
    return 0;
}

int l_entityAddCapsuleShape(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const float radius = static_cast<float>(luaL_optnumber(L, 2, 0.5));
    const float halfHeight = static_cast<float>(luaL_optnumber(L, 3, 0.5));
    state(L).world.add<CollisionShape>(e, CollisionShape::capsule(radius, halfHeight));
    return 0;
}

int l_entityAddScript(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).world.add<Script>(e, Script{luaL_checkstring(L, 2)}); // starts at the next update
    return 0;
}

// entity:addParticles(preset?) -> adds (or replaces) a ParticleEmitter from a built-in
// preset ("fire", "smoke", "sparks", "dust", "rain", "magic"; none = the default emitter).
int l_entityAddParticles(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    ParticleEmitter emitter;
    if (!lua_isnoneornil(L, 2)) {
        const std::string name = luaL_checkstring(L, 2);
        const auto names = ParticleEmitter::presetNames();
        if (std::find(names.begin(), names.end(), name) == names.end())
            luaL_error(L, "unknown particle preset '%s' (fire, smoke, sparks, dust, rain, magic)", name.c_str());
        emitter = ParticleEmitter::preset(name);
    }
    state(L).world.add<ParticleEmitter>(e, std::move(emitter));
    return 0;
}

// --- particles --------------------------------------------------------------------

ParticleEmitter& checkEmitter(lua_State* L, int idx) {
    const Entity e = checkEntity(L, idx);
    ParticleEmitter* emitter = state(L).world.tryGet<ParticleEmitter>(e);
    if (!emitter) luaL_error(L, "the entity has no particle emitter (entity:addParticles adds one)");
    return *emitter;
}

// particles.emit(e, n): n particles at the next update.
int l_particlesEmit(lua_State* L) {
    ParticleEmitter& emitter = checkEmitter(L, 1);
    const int n = luaL_checkinteger(L, 2);
    emitter.emit(n);
    return 0;
}

int l_particlesPlay(lua_State* L) {
    checkEmitter(L, 1).play();
    return 0;
}

// particles.stop(e, clear?): stop emitting; clear = true also removes living particles.
int l_particlesStop(lua_State* L) {
    ParticleEmitter& emitter = checkEmitter(L, 1);
    emitter.stop(lua_toboolean(L, 2) != 0);
    return 0;
}

int l_particlesCount(lua_State* L) {
    lua_pushinteger(L, static_cast<int>(checkEmitter(L, 1).particleCount()));
    return 1;
}

int l_particlesPlaying(lua_State* L) {
    lua_pushboolean(L, checkEmitter(L, 1).playing());
    return 1;
}

// --- cutscene (cinematic/Cutscene.h) ----------------------------------------------

CutscenePlayer& checkCutscene(lua_State* L, int idx) {
    const Entity e = checkEntity(L, idx);
    CutscenePlayer* p = state(L).world.tryGet<CutscenePlayer>(e);
    if (!p) luaL_error(L, "the entity has no CutscenePlayer");
    return *p;
}

// cutscene.play(e): from the start, at the next frame.
int l_cutscenePlay(lua_State* L) {
    checkCutscene(L, 1).play();
    return 0;
}

int l_cutsceneStop(lua_State* L) {
    checkCutscene(L, 1).stop();
    return 0;
}

// cutscene.pause(e, paused?) (default true)
int l_cutscenePause(lua_State* L) {
    checkCutscene(L, 1).pause(lua_isnoneornil(L, 2) ? true : lua_toboolean(L, 2) != 0);
    return 0;
}

// cutscene.playing(e): true from play() (or the next frame) until it ends or stops.
int l_cutscenePlaying(lua_State* L) {
    const CutscenePlayer& p = checkCutscene(L, 1);
    lua_pushboolean(L, p.playing() || p.m_playRequested);
    return 1;
}

int l_cutsceneTime(lua_State* L) {
    lua_pushnumber(L, checkCutscene(L, 1).time());
    return 1;
}

int l_cutsceneSetTime(lua_State* L) {
    checkCutscene(L, 1).setTime(static_cast<float>(luaL_checknumber(L, 2)));
    return 0;
}

int l_cutsceneDuration(lua_State* L) {
    lua_pushnumber(L, checkCutscene(L, 1).duration());
    return 1;
}

// cutscene.active(): any cutscene playing (e.g. to ignore player input meanwhile).
int l_cutsceneActive(lua_State* L) {
    lua_pushboolean(L, cutsceneActive(state(L).world));
    return 1;
}

// --- world ----------------------------------------------------------------------

int l_worldFind(lua_State* L) {
    const Entity e = state(L).world.findByName(luaL_checkstring(L, 1));
    if (e == kNullEntity) lua_pushnil(L);
    else pushEntity(L, e);
    return 1;
}

// world.create(name?, position?)
int l_worldCreate(lua_State* L) {
    const char* name = luaL_optstring(L, 1, "");
    Transform t;
    if (!lua_isnoneornil(L, 2)) t.position = checkVec3(L, 2);
    pushEntity(L, state(L).world.create(t, name));
    return 1;
}

// --- input ----------------------------------------------------------------------

Key checkKey(lua_State* L, int idx) {
    const char* name = luaL_checkstring(L, idx);
    // SDL compares the name with every key's, and scripts ask several times a frame.
    static std::unordered_map<std::string, Key> known;
    if (auto it = known.find(name); it != known.end()) return it->second;
    const Key key = SDL_GetScancodeFromName(name);
    if (key == SDL_SCANCODE_UNKNOWN) luaL_error(L, "unknown key '%s'", name);
    return known[name] = key;
}

int l_inputDown(lua_State* L) {
    const Key key = checkKey(L, 1);
    const Input* in = state(L).input;
    lua_pushboolean(L, in && in->held(key));
    return 1;
}

int l_inputPressed(lua_State* L) {
    const Key key = checkKey(L, 1);
    const Impl& s = state(L);
    // In fixedUpdate a tap is latched until a step has seen it, so none is missed
    // or seen twice when frames and steps don't line up.
    const bool pressed = s.input && (s.inFixedUpdate ? s.input->pressedSinceLastStep(key) : s.input->pressed(key));
    lua_pushboolean(L, pressed);
    return 1;
}

int l_inputMouseDown(lua_State* L) {
    static const char* const kButtons[] = {"left", "middle", "right", nullptr};
    const int button = luaL_checkoption(L, 1, "left", kButtons);
    const Input* in = state(L).input;
    lua_pushboolean(L, in && in->held(static_cast<MouseButton>(button)));
    return 1;
}

int l_inputMouseDelta(lua_State* L) {
    const Input* in = state(L).input;
    const vec2 d = in ? in->mouseDelta() : vec2(0.0f);
    lua_pushnumber(L, d.x);
    lua_pushnumber(L, d.y);
    return 2;
}

// --- time -----------------------------------------------------------------------

int l_timeNow(lua_State* L) {
    lua_pushnumber(L, state(L).now);
    return 1;
}

int l_timeDt(lua_State* L) {
    lua_pushnumber(L, state(L).dt);
    return 1;
}

// --- fluid, water ---------------------------------------------------------------
// The scene's FluidSystem (fluid/FluidSystem.h). A world without one (a bare World in a
// tool) has no liquids: the queries then answer 0 / false / nil and the rest does nothing.

FluidSystem* fluidSystem(lua_State* L) {
    FluidSystem* const* found = state(L).world.registry().ctx().find<FluidSystem*>();
    return found ? *found : nullptr;
}

// An optional entity argument: nil (or nothing) = every liquid.
Entity optFluid(lua_State* L, int idx) { return lua_isnoneornil(L, idx) ? kNullEntity : checkEntity(L, idx); }

AABB checkBox(lua_State* L, int idx) {
    const vec3 a = checkVec3(L, idx), b = checkVec3(L, idx + 1);
    return AABB{glm::min(a, b), glm::max(a, b)};
}

// fluid.create(position, preset?) -> a new entity with an empty Fluid ("water", "oil",
// "honey", "slime", "lava", "milk", "mud", "blood"); fill it with fluid.spawnBox / spawnSphere
int l_fluidCreate(lua_State* L) {
    const vec3 position = checkVec3(L, 1);
    const char* preset = luaL_optstring(L, 2, "water");
    World& world = state(L).world;
    const Entity e = world.create(Transform{position}, "Fluid");
    world.add<Fluid>(e, Fluid::preset(preset));
    if (FluidSystem* fluids = fluidSystem(L)) fluids->sync(); // ready for spawns in the same call
    pushEntity(L, e);
    return 1;
}

// fluid.count(fluid?) -> particles of that liquid, or of all
int l_fluidCount(lua_State* L) {
    FluidSystem* fluids = fluidSystem(L);
    const Entity e = optFluid(L, 1);
    lua_pushnumber(L, !fluids ? 0.0 : static_cast<double>(e == kNullEntity ? fluids->totalParticles() : fluids->particleCount(e)));
    return 1;
}

// fluid.spawnBox(fluid, cornerA, cornerB, velocity?) -> particles added
int l_fluidSpawnBox(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const AABB box = checkBox(L, 2);
    const vec3 velocity = lua_isnoneornil(L, 4) ? vec3(0.0f) : checkVec3(L, 4);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->spawnBox(e, box, velocity)) : 0.0);
    return 1;
}

// fluid.spawnSphere(fluid, centre, radius, velocity?) -> particles added
int l_fluidSpawnSphere(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const vec3 centre = checkVec3(L, 2);
    const float radius = static_cast<float>(luaL_checknumber(L, 3));
    const vec3 velocity = lua_isnoneornil(L, 4) ? vec3(0.0f) : checkVec3(L, 4);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->spawnSphere(e, centre, radius, velocity)) : 0.0);
    return 1;
}

// fluid.clear(fluid): removes all of its particles
int l_fluidClear(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    if (FluidSystem* fluids = fluidSystem(L)) fluids->clear(e);
    return 0;
}

// fluid.countInBox(cornerA, cornerB, fluid?) -> particles inside
int l_fluidCountInBox(lua_State* L) {
    const AABB box = checkBox(L, 1);
    const Entity e = optFluid(L, 3);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->countInBox(box, e)) : 0.0);
    return 1;
}

// fluid.litresInBox(cornerA, cornerB, fluid?) -> litres of liquid inside
int l_fluidLitresInBox(lua_State* L) {
    const AABB box = checkBox(L, 1);
    const Entity e = optFluid(L, 3);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->litresInBox(box, e)) : 0.0);
    return 1;
}

// fluid.countInSphere(centre, radius, fluid?) -> particles inside
int l_fluidCountInSphere(lua_State* L) {
    const vec3 centre = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    const Entity e = optFluid(L, 3);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->countInSphere(centre, radius, e)) : 0.0);
    return 1;
}

// fluid.wet(point, radius?) -> true when particle liquid is that close
int l_fluidWet(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_optnumber(L, 2, 0.1));
    FluidSystem* fluids = fluidSystem(L);
    lua_pushboolean(L, fluids && fluids->wet(point, radius));
    return 1;
}

// fluid.push(centre, radius, velocity, fluid?): adds the velocity, fading out to the radius
int l_fluidPush(lua_State* L) {
    const vec3 centre = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    const vec3 velocity = checkVec3(L, 3);
    const Entity e = optFluid(L, 4);
    if (FluidSystem* fluids = fluidSystem(L)) fluids->addVelocity(centre, radius, velocity, e);
    return 0;
}

// fluid.blast(centre, radius, speed, fluid?): pushes the liquid away from the centre
int l_fluidBlast(lua_State* L) {
    const vec3 centre = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    const float speed = static_cast<float>(luaL_checknumber(L, 3));
    const Entity e = optFluid(L, 4);
    if (FluidSystem* fluids = fluidSystem(L)) fluids->addBlast(centre, radius, speed, e);
    return 0;
}

// fluid.asleep(fluid) -> true while the liquid rests and is not simulated
int l_fluidAsleep(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushboolean(L, fluids && fluids->asleep(e));
    return 1;
}

// fluid.setEmitting(emitter, on): turns a FluidEmitter on or off
int l_fluidSetEmitting(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    World& world = state(L).world;
    if (!world.has<FluidEmitter>(e)) luaL_error(L, "fluid.setEmitting: the entity has no FluidEmitter");
    world.get<FluidEmitter>(e).enabled = lua_toboolean(L, 2) != 0;
    return 0;
}

// fluid.emitted(emitter) -> particles it has poured so far
int l_fluidEmitted(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->emitted(e)) : 0.0);
    return 1;
}

// fluid.drained(drain) -> particles it has removed so far
int l_fluidDrained(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? static_cast<double>(fluids->drained(e)) : 0.0);
    return 1;
}

// fluid.reset(): every liquid back to its initial fill, all water calm
int l_fluidReset(lua_State* L) {
    if (FluidSystem* fluids = fluidSystem(L)) fluids->reset();
    return 0;
}

// water.create(position, sizeX, sizeZ, depth) -> a new entity with a WaterVolume whose
// surface is centred on the position
int l_waterCreate(lua_State* L) {
    const vec3 position = checkVec3(L, 1);
    WaterVolume water;
    water.size = vec2(static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_checknumber(L, 3)));
    water.depth = static_cast<float>(luaL_checknumber(L, 4));
    if (water.size.x <= 0.0f || water.size.y <= 0.0f || water.depth <= 0.0f) luaL_error(L, "water.create: size and depth must be above 0");
    World& world = state(L).world;
    const Entity e = world.create(Transform{position}, "Water");
    world.add<WaterVolume>(e, water);
    pushEntity(L, e);
    return 1;
}

// water.sample(point) -> nil, or {entity, height, depth, normal, flow} of the water volume there
int l_waterSample(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    const WaterSample s = fluids ? fluids->sampleWater(point) : WaterSample{};
    if (!s) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 5);
    pushEntity(L, s.volume);
    lua_setfield(L, -2, "entity");
    lua_pushnumber(L, s.surfaceHeight);
    lua_setfield(L, -2, "height");
    lua_pushnumber(L, s.depth);
    lua_setfield(L, -2, "depth");
    pushVec3(L, s.normal);
    lua_setfield(L, -2, "normal");
    pushVec3(L, s.flow);
    lua_setfield(L, -2, "flow");
    return 1;
}

// water.height(point) -> world y of the water surface above or below the point, or nil
int l_waterHeight(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    const WaterSample s = fluids ? fluids->sampleWater(point) : WaterSample{};
    if (s) lua_pushnumber(L, s.surfaceHeight);
    else lua_pushnil(L);
    return 1;
}

// water.depth(point) -> metres the point is under water (0 when it is not)
int l_waterDepth(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushnumber(L, fluids ? fluids->waterDepth(point) : 0.0);
    return 1;
}

// water.underwater(point) -> boolean
int l_waterUnderwater(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    FluidSystem* fluids = fluidSystem(L);
    lua_pushboolean(L, fluids && fluids->underwater(point));
    return 1;
}

// water.splash(point, strength?, radius?): rings on the water volume at the point
int l_waterSplash(lua_State* L) {
    const vec3 point = checkVec3(L, 1);
    const float strength = static_cast<float>(luaL_optnumber(L, 2, 0.1));
    const float radius = static_cast<float>(luaL_optnumber(L, 3, 0.4));
    if (FluidSystem* fluids = fluidSystem(L)) fluids->splash(point, strength, radius);
    return 0;
}

// --- terrain --------------------------------------------------------------------
// Positions are world space; either a vec3 (y ignored) or x, z numbers.

// Reads "pos" or "x, z" starting at idx; returns the index after it.
int checkTerrainXZ(lua_State* L, int idx, float& x, float& z) {
    if (lua_isvector(L, idx)) {
        const vec3 p = checkVec3(L, idx);
        x = p.x;
        z = p.z;
        return idx + 1;
    }
    x = static_cast<float>(luaL_checknumber(L, idx));
    z = static_cast<float>(luaL_checknumber(L, idx + 1));
    return idx + 2;
}

// The terrain under a position and a brush in its local space; false if there is none.
bool terrainBrushAt(lua_State* L, float x, float z, float radius, float strength, TerrainData*& data, TerrainBrush& brush, vec3& origin) {
    World& world = state(L).world;
    const Entity e = terrain::findAt(world, x, z);
    if (e == kNullEntity) return false;
    origin = terrain::origin(world, e);
    data = &world.get<Terrain>(e).ensureData();
    brush.center = vec2(x - origin.x, z - origin.z);
    brush.radius = radius;
    brush.strength = strength;
    return true;
}

// terrain.height(pos) / terrain.height(x, z) -> ground height (world y), or nil off the terrain
int l_terrainHeight(lua_State* L) {
    float x = 0.0f, z = 0.0f;
    checkTerrainXZ(L, 1, x, z);
    World& world = state(L).world;
    if (terrain::findAt(world, x, z) == kNullEntity) lua_pushnil(L);
    else lua_pushnumber(L, terrain::height(world, x, z));
    return 1;
}

// terrain.normal(pos) / terrain.normal(x, z) -> surface normal (straight up off the terrain)
int l_terrainNormal(lua_State* L) {
    float x = 0.0f, z = 0.0f;
    checkTerrainXZ(L, 1, x, z);
    pushVec3(L, terrain::normal(state(L).world, x, z));
    return 1;
}

// terrain.layer(pos) / terrain.layer(x, z) -> index of the material layer that dominates there, or nil
int l_terrainLayer(lua_State* L) {
    float x = 0.0f, z = 0.0f;
    checkTerrainXZ(L, 1, x, z);
    World& world = state(L).world;
    const Entity e = terrain::findAt(world, x, z);
    if (e == kNullEntity) {
        lua_pushnil(L);
        return 1;
    }
    const vec3 o = terrain::origin(world, e);
    lua_pushinteger(L, world.get<Terrain>(e).ensureData().dominantLayer(x - o.x, z - o.z));
    return 1;
}

// terrain.raycast(origin, direction, maxDistance?) -> nil, or {entity, point, normal, distance}
int l_terrainRaycast(lua_State* L) {
    const vec3 origin = checkVec3(L, 1);
    vec3 dir = checkVec3(L, 2);
    if (glm::length(dir) < 1.0e-6f) luaL_error(L, "terrain.raycast: direction is zero");
    dir = glm::normalize(dir);
    const terrain::TerrainHit hit = terrain::raycast(state(L).world, {origin, dir}, static_cast<float>(luaL_optnumber(L, 3, 1000.0)));
    if (!hit) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 4);
    pushEntity(L, hit.entity);
    lua_setfield(L, -2, "entity");
    pushVec3(L, hit.point);
    lua_setfield(L, -2, "point");
    pushVec3(L, hit.normal);
    lua_setfield(L, -2, "normal");
    lua_pushnumber(L, hit.distance);
    lua_setfield(L, -2, "distance");
    return 1;
}

// terrain.raise(pos, radius, amount) -> true if a terrain was changed. amount in metres (negative digs).
int l_terrainRaise(lua_State* L) {
    const vec3 p = checkVec3(L, 1);
    TerrainData* data = nullptr;
    TerrainBrush brush;
    vec3 origin;
    const bool ok = terrainBrushAt(L, p.x, p.z, static_cast<float>(luaL_checknumber(L, 2)), 1.0f, data, brush, origin);
    if (ok) terrain::raise(*data, brush, static_cast<float>(luaL_checknumber(L, 3)));
    lua_pushboolean(L, ok);
    return 1;
}

// terrain.smooth(pos, radius, strength?)
int l_terrainSmooth(lua_State* L) {
    const vec3 p = checkVec3(L, 1);
    TerrainData* data = nullptr;
    TerrainBrush brush;
    vec3 origin;
    const bool ok = terrainBrushAt(L, p.x, p.z, static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_optnumber(L, 3, 1.0)), data, brush, origin);
    if (ok) terrain::smooth(*data, brush);
    lua_pushboolean(L, ok);
    return 1;
}

// terrain.flatten(pos, radius, strength?) : toward the height of pos.y (world)
int l_terrainFlatten(lua_State* L) {
    const vec3 p = checkVec3(L, 1);
    TerrainData* data = nullptr;
    TerrainBrush brush;
    vec3 origin;
    const bool ok = terrainBrushAt(L, p.x, p.z, static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_optnumber(L, 3, 1.0)), data, brush, origin);
    if (ok) terrain::flatten(*data, brush, p.y - origin.y);
    lua_pushboolean(L, ok);
    return 1;
}

// terrain.paint(pos, radius, layer, strength?) : layer is the material layer index (from 0)
int l_terrainPaint(lua_State* L) {
    const vec3 p = checkVec3(L, 1);
    TerrainData* data = nullptr;
    TerrainBrush brush;
    vec3 origin;
    const bool ok = terrainBrushAt(L, p.x, p.z, static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_optnumber(L, 4, 1.0)), data, brush, origin);
    if (ok) terrain::paint(*data, brush, static_cast<int>(luaL_checkinteger(L, 3)));
    lua_pushboolean(L, ok);
    return 1;
}

// --- nav ------------------------------------------------------------------------

Navigation& checkNav(lua_State* L) {
    Navigation* nav = state(L).nav;
    if (!nav) luaL_error(L, "navigation is not available");
    return *nav;
}

int pushVec3OrNil(lua_State* L, const std::optional<vec3>& v) {
    if (v) pushVec3(L, *v);
    else lua_pushnil(L);
    return 1;
}

// entity:addNavAgent(options?) -> adds (or replaces) a NavAgent; options: radius,
// height, maxSpeed, acceleration, stoppingDistance, avoidance, faceMovement.
int l_entityAddNavAgent(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    if (!lua_isnoneornil(L, 2)) luaL_checktype(L, 2, LUA_TTABLE);
    NavAgent a;
    a.radius = optField(L, 2, "radius", a.radius);
    a.height = optField(L, 2, "height", a.height);
    a.maxSpeed = optField(L, 2, "maxSpeed", a.maxSpeed);
    a.acceleration = optField(L, 2, "acceleration", a.acceleration);
    a.stoppingDistance = optField(L, 2, "stoppingDistance", a.stoppingDistance);
    a.avoidance = optField(L, 2, "avoidance", a.avoidance);
    a.faceMovement = optField(L, 2, "faceMovement", a.faceMovement);
    state(L).world.add<NavAgent>(e, a);
    return 0;
}

// nav.findPath(from, to) -> array of vec3 corners (empty when there is no path)
int l_navFindPath(lua_State* L) {
    const std::vector<vec3> path = checkNav(L).findPath(checkVec3(L, 1), checkVec3(L, 2));
    lua_createtable(L, static_cast<int>(path.size()), 0);
    for (size_t i = 0; i < path.size(); ++i) {
        pushVec3(L, path[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

// nav.isReachable(from, to) -> boolean
int l_navIsReachable(lua_State* L) {
    lua_pushboolean(L, checkNav(L).isReachable(checkVec3(L, 1), checkVec3(L, 2)));
    return 1;
}

// nav.nearest(point) -> vec3 on the navmesh, or nil
int l_navNearest(lua_State* L) { return pushVec3OrNil(L, checkNav(L).nearestPoint(checkVec3(L, 1))); }

// nav.randomPoint(center?, radius?) -> vec3 reachable within radius of center
// (anywhere on the navmesh without a center), or nil
int l_navRandomPoint(lua_State* L) {
    Navigation& nav = checkNav(L);
    if (lua_isnoneornil(L, 1)) return pushVec3OrNil(L, nav.randomPoint());
    return pushVec3OrNil(L, nav.randomPoint(checkVec3(L, 1), static_cast<float>(luaL_optnumber(L, 2, 10.0))));
}

// nav.raycast(from, to) -> nil if the straight walk is clear, else {point, normal, t}
int l_navRaycast(lua_State* L) {
    const NavRayHit hit = checkNav(L).raycast(checkVec3(L, 1), checkVec3(L, 2));
    if (!hit) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 3);
    pushVec3(L, hit.point);
    lua_rawsetfield(L, -2, "point");
    pushVec3(L, hit.normal);
    lua_rawsetfield(L, -2, "normal");
    lua_pushnumber(L, hit.t);
    lua_rawsetfield(L, -2, "t");
    return 1;
}

// nav.setDestination(entity, point) -> false if it has no NavAgent or the point is off the navmesh
int l_navSetDestination(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    lua_pushboolean(L, checkNav(L).setDestination(e, checkVec3(L, 2)));
    return 1;
}

int l_navArrived(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    lua_pushboolean(L, checkNav(L).arrived(e));
    return 1;
}

int l_navStop(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    checkNav(L).stop(e);
    return 0;
}

int l_navVelocity(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    pushVec3(L, checkNav(L).velocity(e));
    return 1;
}

// --- physics --------------------------------------------------------------------

int pushHitOrNil(lua_State* L, const RayHit& hit);

// physics.raycast(origin, direction, maxDistance = 1000, ignore?) -> hit table or nil
int l_physicsRaycast(lua_State* L) {
    Impl& s = state(L);
    const vec3 origin = checkVec3(L, 1);
    const vec3 dir = checkVec3(L, 2);
    const float maxDistance = static_cast<float>(luaL_optnumber(L, 3, 1000.0));
    const Entity ignore = lua_isnoneornil(L, 4) ? kNullEntity : toEntity(L, 4);
    const float len = glm::length(dir);
    if (len < 1e-6f) luaL_argerror(L, 2, "direction must not be zero");
    const RayHit hit = s.physics.raycast(Ray{origin, dir / len}, maxDistance, kLayerAll, ignore);
    return pushHitOrNil(L, hit);
}

// Hit table for a RayHit (raycast, raycastAll, shape casts).
void pushHit(lua_State* L, const RayHit& hit) {
    lua_createtable(L, 0, 4);
    pushEntity(L, hit.entity);
    lua_rawsetfield(L, -2, "entity");
    pushVec3(L, hit.point);
    lua_rawsetfield(L, -2, "point");
    pushVec3(L, hit.normal);
    lua_rawsetfield(L, -2, "normal");
    lua_pushnumber(L, hit.distance);
    lua_rawsetfield(L, -2, "distance");
}

vec3 checkDirection(lua_State* L, int idx) {
    const vec3 dir = checkVec3(L, idx);
    const float len = glm::length(dir);
    if (len < 1e-6f) luaL_argerror(L, idx, "direction must not be zero");
    return dir / len;
}

Entity optEntity(lua_State* L, int idx) { return lua_isnoneornil(L, idx) ? kNullEntity : toEntity(L, idx); }

u32 optMask(lua_State* L, int idx) {
    return lua_isnoneornil(L, idx) ? kLayerAll : static_cast<u32>(static_cast<long long>(luaL_checknumber(L, idx)));
}

int pushHitOrNil(lua_State* L, const RayHit& hit) {
    if (hit) pushHit(L, hit);
    else lua_pushnil(L);
    return 1;
}

int pushEntityList(lua_State* L, const std::vector<Entity>& list) {
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        pushEntity(L, list[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

// physics.raycastAll(origin, direction, maxDistance = 1000, ignore?) -> array of hits, nearest first
int l_physicsRaycastAll(lua_State* L) {
    const vec3 origin = checkVec3(L, 1);
    const vec3 dir = checkDirection(L, 2);
    const float maxDistance = static_cast<float>(luaL_optnumber(L, 3, 1000.0));
    const std::vector<RayHit> hits = state(L).physics.raycastAll(Ray{origin, dir}, maxDistance, kLayerAll, optEntity(L, 4));
    lua_createtable(L, static_cast<int>(hits.size()), 0);
    for (size_t i = 0; i < hits.size(); ++i) {
        pushHit(L, hits[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

// physics.sphereCast(origin, radius, direction, maxDistance = 1000, ignore?) -> hit or nil
int l_physicsSphereCast(lua_State* L) {
    const vec3 origin = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    const vec3 dir = checkDirection(L, 3);
    const float maxDistance = static_cast<float>(luaL_optnumber(L, 4, 1000.0));
    return pushHitOrNil(L, state(L).physics.sphereCast(origin, radius, dir, maxDistance, kLayerAll, optEntity(L, 5)));
}

// physics.boxCast(origin, halfExtents, direction, maxDistance = 1000, ignore?, rotation?) -> hit or nil
int l_physicsBoxCast(lua_State* L) {
    const vec3 origin = checkVec3(L, 1);
    const vec3 half = checkVec3(L, 2);
    const vec3 dir = checkDirection(L, 3);
    const float maxDistance = static_cast<float>(luaL_optnumber(L, 4, 1000.0));
    const Entity ignore = optEntity(L, 5);
    const quat rotation = lua_isnoneornil(L, 6) ? quat(1, 0, 0, 0) : checkQuat(L, 6);
    return pushHitOrNil(L, state(L).physics.boxCast(origin, half, rotation, dir, maxDistance, kLayerAll, ignore));
}

// physics.capsuleCast(origin, radius, halfHeight, direction, maxDistance = 1000, ignore?) -> hit or nil
int l_physicsCapsuleCast(lua_State* L) {
    const vec3 origin = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    const float halfHeight = static_cast<float>(luaL_checknumber(L, 3));
    const vec3 dir = checkDirection(L, 4);
    const float maxDistance = static_cast<float>(luaL_optnumber(L, 5, 1000.0));
    return pushHitOrNil(L, state(L).physics.capsuleCast(origin, radius, halfHeight, quat(1, 0, 0, 0), dir, maxDistance,
                                                        kLayerAll, optEntity(L, 6)));
}

// physics.overlapSphere(centre, radius, layerMask?) -> array of entities
int l_physicsOverlapSphere(lua_State* L) {
    const vec3 centre = checkVec3(L, 1);
    const float radius = static_cast<float>(luaL_checknumber(L, 2));
    return pushEntityList(L, state(L).physics.overlapSphere(centre, radius, optMask(L, 3)));
}

// physics.overlapBox(centre, halfExtents, layerMask?, rotation?) -> array of entities
int l_physicsOverlapBox(lua_State* L) {
    const vec3 centre = checkVec3(L, 1);
    const vec3 half = checkVec3(L, 2);
    const u32 mask = optMask(L, 3);
    const quat rotation = lua_isnoneornil(L, 4) ? quat(1, 0, 0, 0) : checkQuat(L, 4);
    return pushEntityList(L, state(L).physics.overlapBox(centre, half, rotation, mask));
}

// Options shared by the joint constructors (all optional):
//   anchor, axis, otherAnchor (vectors), min, max (limits; setting either turns them on),
//   motorSpeed (turns the motor on), motorForce, minDistance, maxDistance, spring, damping,
//   coneAngle, breakForce, collide
void readJointOptions(lua_State* L, int idx, PhysicsJoint& j) {
    if (!lua_istable(L, idx)) return;
    auto vecField = [&](const char* name, vec3& out) {
        lua_rawgetfield(L, idx, name);
        if (lua_isvector(L, -1)) {
            const float* v = lua_tovector(L, -1);
            out = vec3(v[0], v[1], v[2]);
        }
        lua_pop(L, 1);
    };
    auto has = [&](const char* name) {
        lua_rawgetfield(L, idx, name);
        const bool present = !lua_isnil(L, -1);
        lua_pop(L, 1);
        return present;
    };
    vecField("anchor", j.anchor);
    vecField("axis", j.axis);
    vecField("otherAnchor", j.otherAnchor);
    if (has("min") || has("max")) j.limited = true;
    j.minLimit = optField(L, idx, "min", j.minLimit);
    j.maxLimit = optField(L, idx, "max", j.maxLimit);
    if (has("motorSpeed")) j.motor = true;
    j.motorSpeed = optField(L, idx, "motorSpeed", j.motorSpeed);
    j.motorForce = optField(L, idx, "motorForce", j.motorForce);
    j.minDistance = optField(L, idx, "minDistance", j.minDistance);
    j.maxDistance = optField(L, idx, "maxDistance", j.maxDistance);
    j.springFrequency = optField(L, idx, "spring", j.springFrequency);
    j.springDamping = optField(L, idx, "damping", j.springDamping);
    j.coneAngle = optField(L, idx, "coneAngle", j.coneAngle);
    j.breakForce = optField(L, idx, "breakForce", j.breakForce);
    j.collideConnected = optField(L, idx, "collide", j.collideConnected);
}

void setJoint(lua_State* L, Entity e, Entity other, PhysicsJoint j, int optionsIdx) {
    if (other != kNullEntity && !state(L).world.valid(other)) luaL_error(L, "invalid entity handle (the entity was destroyed)");
    j.other = other;
    readJointOptions(L, optionsIdx, j);
    state(L).world.add<PhysicsJoint>(e, j);
}

// physics.joint(kind, entity, other|nil, options?) with kind "fixed", "hinge", "slider",
// "distance", "point" or "cone". Replaces the entity's joint.
int l_physicsJoint(lua_State* L) {
    static const char* const kKinds[] = {"fixed", "hinge", "slider", "distance", "point", "cone", nullptr};
    const int kind = luaL_checkoption(L, 1, nullptr, kKinds);
    const Entity e = checkEntity(L, 2);
    PhysicsJoint j;
    j.type = static_cast<PhysicsJoint::Type>(kind);
    setJoint(L, e, optEntity(L, 3), j, 4);
    return 0;
}

// physics.hinge(entity, other|nil, anchor, axis, options?)
int l_physicsHinge(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    setJoint(L, e, optEntity(L, 2), PhysicsJoint::hinge(kNullEntity, checkVec3(L, 3), checkVec3(L, 4)), 5);
    return 0;
}

// physics.fixed(entity, other|nil, options?)
int l_physicsFixed(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    setJoint(L, e, optEntity(L, 2), PhysicsJoint::fixed(), 3);
    return 0;
}

// physics.distance(entity, other|nil, min = current, max = current, options?)
int l_physicsDistance(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const float mn = static_cast<float>(luaL_optnumber(L, 3, -1.0));
    const float mx = static_cast<float>(luaL_optnumber(L, 4, -1.0));
    setJoint(L, e, optEntity(L, 2), PhysicsJoint::distance(kNullEntity, mn, mx), 5);
    return 0;
}

// physics.setMotor(entity, speed|nil, maxForce = 0): speed in degrees/s (hinge) or m/s
// (slider); nil turns the motor off. maxForce 0 = unlimited.
int l_physicsSetMotor(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    PhysicsJoint* j = state(L).world.tryGet<PhysicsJoint>(e);
    if (!j) luaL_error(L, "entity has no joint");
    j->motor = !lua_isnoneornil(L, 2);
    if (j->motor) j->motorSpeed = static_cast<float>(luaL_checknumber(L, 2));
    j->motorForce = static_cast<float>(luaL_optnumber(L, 3, 0.0));
    return 0;
}

int l_physicsRemoveJoint(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).world.remove<PhysicsJoint>(e);
    return 0;
}

// physics.jointBroken(entity) -> true once the joint broke (breakForce)
int l_physicsJointBroken(lua_State* L) {
    const PhysicsJoint* j = state(L).world.tryGet<PhysicsJoint>(checkEntity(L, 1));
    lua_pushboolean(L, j && j->broken);
    return 1;
}

// physics.jointPosition(entity) -> hinge angle (degrees) or slider position (metres)
int l_physicsJointPosition(lua_State* L) {
    lua_pushnumber(L, state(L).physics.jointPosition(checkEntity(L, 1)));
    return 1;
}

int l_physicsAddImpulse(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).physics.addImpulse(e, checkVec3(L, 2));
    return 0;
}

int l_physicsSetLinearVelocity(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    state(L).physics.setLinearVelocity(e, checkVec3(L, 2));
    return 0;
}

int l_physicsLinearVelocity(lua_State* L) {
    pushVec3(L, state(L).physics.linearVelocity(checkEntity(L, 1)));
    return 1;
}

// --- audio / log ----------------------------------------------------------------

// A sound by asset path, loaded once per engine (null, remembered, if it can't be loaded).
SoundRef scriptSound(Impl& s, const std::string& path, const char* fn) {
    auto it = s.sounds.find(path);
    if (it == s.sounds.end()) {
        SoundRef sound = s.audio ? s.audio->load(path) : nullptr;
        if (!sound && s.audio) SD_WARN("[script] {}: cannot load '{}'", fn, path);
        it = s.sounds.emplace(path, std::move(sound)).first;
    }
    return it->second;
}

Bus checkBus(lua_State* L, int idx) {
    const char* name = luaL_checkstring(L, idx);
    Bus bus = Bus::Sfx;
    if (!busFromName(name, bus) || bus == Bus::Count)
        luaL_error(L, "unknown bus '%s' (master, music, ambience, sfx, voice)", name);
    return bus;
}

// Fields of an audio options table at idx (absent = defaults): volume, pitch, bus,
// loop, priority, volumeVariation, pitchVariation, cooldown, maxInstances, fadeIn,
// spatial, minDistance, maxDistance, rolloff, spread, doppler, airAbsorption,
// occlusion, reverbSend.
PlayParams checkPlayParams(lua_State* L, int idx) {
    PlayParams p;
    if (lua_isnoneornil(L, idx)) return p;
    luaL_checktype(L, idx, LUA_TTABLE);
    p.volume = optField(L, idx, "volume", p.volume);
    p.pitch = optField(L, idx, "pitch", p.pitch);
    p.loop = optField(L, idx, "loop", p.loop);
    p.priority = static_cast<int>(optField(L, idx, "priority", static_cast<float>(p.priority)));
    p.volumeVariation = optField(L, idx, "volumeVariation", p.volumeVariation);
    p.pitchVariation = optField(L, idx, "pitchVariation", p.pitchVariation);
    p.cooldown = optField(L, idx, "cooldown", p.cooldown);
    p.maxInstances = static_cast<int>(optField(L, idx, "maxInstances", static_cast<float>(p.maxInstances)));
    p.fadeIn = optField(L, idx, "fadeIn", p.fadeIn);
    p.spatial = optField(L, idx, "spatial", p.spatial);
    p.minDistance = optField(L, idx, "minDistance", p.minDistance);
    p.maxDistance = optField(L, idx, "maxDistance", p.maxDistance);
    p.spread = optField(L, idx, "spread", p.spread);
    p.dopplerFactor = optField(L, idx, "doppler", p.dopplerFactor);
    p.airAbsorption = optField(L, idx, "airAbsorption", p.airAbsorption);
    p.occlusion = optField(L, idx, "occlusion", p.occlusion);
    p.reverbSend = optField(L, idx, "reverbSend", p.reverbSend);
    lua_rawgetfield(L, idx, "bus");
    if (!lua_isnil(L, -1)) p.bus = checkBus(L, -1);
    lua_pop(L, 1);
    lua_rawgetfield(L, idx, "rolloff");
    if (!lua_isnil(L, -1)) {
        const char* name = lua_tostring(L, -1);
        const std::string r = name ? name : "";
        if (r == "inverse") p.rolloff = Rolloff::Inverse;
        else if (r == "linear") p.rolloff = Rolloff::Linear;
        else if (r == "exponential") p.rolloff = Rolloff::Exponential;
        else luaL_error(L, "unknown rolloff '%s' (inverse, linear, exponential)", r.c_str());
    }
    lua_pop(L, 1);
    return p;
}

VoiceId checkVoice(lua_State* L, int idx) {
    const double v = luaL_checknumber(L, idx);
    return v > 0.0 ? static_cast<VoiceId>(v) : kNoVoice;
}

// audio.play(path, volume = 1, pitch = 1) -> true if a sound started
int l_audioPlay(lua_State* L) {
    Impl& s = state(L);
    const std::string path = luaL_checkstring(L, 1);
    const float volume = static_cast<float>(luaL_optnumber(L, 2, 1.0));
    const float pitch = static_cast<float>(luaL_optnumber(L, 3, 1.0));
    bool played = false;
    if (s.audio) {
        SoundRef sound = scriptSound(s, path, "audio.play");
        played = sound && s.audio->play(sound, volume, pitch) != kNoVoice;
    }
    lua_pushboolean(L, played);
    return 1;
}

// audio.play3D(path, pos, opts?) -> voice id, or nil if nothing started
int l_audioPlay3D(lua_State* L) {
    Impl& s = state(L);
    const std::string path = luaL_checkstring(L, 1);
    const vec3 pos = checkVec3(L, 2);
    const PlayParams params = checkPlayParams(L, 3);
    VoiceId id = kNoVoice;
    if (s.audio)
        if (SoundRef sound = scriptSound(s, path, "audio.play3D")) id = s.audio->play3D(sound, pos, params);
    if (id == kNoVoice) lua_pushnil(L);
    else lua_pushnumber(L, static_cast<double>(id));
    return 1;
}

// audio.stop(id, fadeSeconds = 0)
int l_audioStop(lua_State* L) {
    const VoiceId id = checkVoice(L, 1);
    const float fade = static_cast<float>(luaL_optnumber(L, 2, 0.0));
    if (Audio* a = state(L).audio) a->stop(id, fade);
    return 0;
}

int l_audioPlaying(lua_State* L) {
    const VoiceId id = checkVoice(L, 1);
    Audio* a = state(L).audio;
    lua_pushboolean(L, a && a->playing(id));
    return 1;
}

int l_audioSetVoicePosition(lua_State* L) {
    const VoiceId id = checkVoice(L, 1);
    const vec3 pos = checkVec3(L, 2);
    if (Audio* a = state(L).audio) a->setVoicePosition(id, pos);
    return 0;
}

// audio.setBusVolume(name, volume, fadeSeconds = 0)
int l_audioSetBusVolume(lua_State* L) {
    const Bus bus = checkBus(L, 1);
    const float volume = static_cast<float>(luaL_checknumber(L, 2));
    const float fade = static_cast<float>(luaL_optnumber(L, 3, 0.0));
    if (Audio* a = state(L).audio) a->setBusVolume(bus, volume, fade);
    return 0;
}

int l_audioBusVolume(lua_State* L) {
    const Bus bus = checkBus(L, 1);
    Audio* a = state(L).audio;
    lua_pushnumber(L, a ? a->busVolume(bus) : 1.0);
    return 1;
}

int l_audioSetBusMuted(lua_State* L) {
    const Bus bus = checkBus(L, 1);
    const bool muted = lua_toboolean(L, 2) != 0;
    if (Audio* a = state(L).audio) a->setBusMuted(bus, muted);
    return 0;
}

// entity:addAudioSource(path, opts?): adds (or replaces) an AudioSource. opts as
// audio.play3D, plus autoPlay (default true) and variants (a list of more paths).
int l_entityAddAudioSource(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const char* path = luaL_checkstring(L, 2);
    const PlayParams p = checkPlayParams(L, 3);
    AudioSource src;
    src.sound = path;
    src.bus = p.bus;
    src.volume = p.volume;
    src.pitch = p.pitch;
    src.loop = p.loop;
    src.autoPlay = optField(L, 3, "autoPlay", true);
    src.spatial = p.spatial;
    src.minDistance = p.minDistance;
    src.maxDistance = optField(L, 3, "maxDistance", src.maxDistance);
    src.rolloff = p.rolloff;
    src.spread = p.spread;
    src.dopplerFactor = p.dopplerFactor;
    src.occlusion = p.occlusion;
    src.reverbSend = p.reverbSend;
    src.priority = p.priority;
    src.volumeVariation = p.volumeVariation;
    src.pitchVariation = p.pitchVariation;
    if (lua_istable(L, 3)) {
        lua_rawgetfield(L, 3, "variants");
        if (lua_istable(L, -1)) {
            const int n = lua_objlen(L, -1);
            for (int i = 1; i <= n; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_isstring(L, -1)) src.variants.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    state(L).world.add<AudioSource>(e, std::move(src));
    return 0;
}

int l_logInfo(lua_State* L) {
    SD_INFO("[script] {}", joinArgs(L));
    return 0;
}

int l_logWarn(lua_State* L) {
    SD_WARN("[script] {}", joinArgs(L));
    return 0;
}

int l_logError(lua_State* L) {
    SD_ERROR("[script] {}", joinArgs(L));
    return 0;
}

// --- big, fmt -----------------------------------------------------------------------

#include "scripting/ScriptBig.inl"

// --- save ---------------------------------------------------------------------------

SaveSystem& checkSaves(lua_State* L) {
    Impl& s = state(L);
    if (!s.saves) luaL_error(L, "save: no save system (the scene is not running in an Application)");
    return *s.saves;
}

bool luaToJson(lua_State* L, int idx, Json& out, std::vector<const void*>& path);
void pushJson(lua_State* L, const Json& j, int depth = 0);

// save.set(key, value): boolean, number (whole numbers that fit an int are stored as int,
// any other number as a double: full precision), string, vec3, big, or a table of those
// (arrays and maps, nested); nil erases the key.
int l_saveSet(lua_State* L) {
    SaveGlobals& g = checkSaves(L).globals();
    const std::string key = luaL_checkstring(L, 1);
    switch (lua_type(L, 2)) {
    case LUA_TBOOLEAN: g.setBool(key, lua_toboolean(L, 2) != 0); break;
    case LUA_TNUMBER: {
        const double v = lua_tonumber(L, 2);
        if (std::floor(v) == v && std::abs(v) <= 2147483647.0 && !(v == 0.0 && std::signbit(v)))
            g.setInt(key, static_cast<int>(v));
        else g.setDouble(key, v);
        break;
    }
    case LUA_TSTRING: {
        size_t len = 0;
        const char* text = lua_tolstring(L, 2, &len); // may hold zero bytes (string.pack)
        g.setString(key, std::string(text, len));
        break;
    }
    case LUA_TVECTOR: g.setVec3(key, checkVec3(L, 2)); break;
    case LUA_TNIL: g.erase(key); break;
    case LUA_TUSERDATA:
        if (const BigNum* b = toBig(L, 2)) {
            g.setBig(key, *b);
            break;
        }
        luaL_error(L, "save.set: a value must be a boolean, number, string, vec3, big or table (got userdata)");
        break;
    case LUA_TTABLE: {
        Json j;
        std::vector<const void*> path;
        if (!luaToJson(L, 2, j, path)) luaL_error(L, "save.set: the table can't be saved (nested too deep?)");
        g.setData(key, std::move(j));
        break;
    }
    default:
        luaL_error(L, "save.set: a value must be a boolean, number, string, vec3, big or table (got %s)",
                   luaL_typename(L, 2));
    }
    return 0;
}

void pushGlobal(lua_State* L, const SaveGlobals::Value& value);

// save.get(key, default = nil): the value as it was set (tables come back as new tables).
int l_saveGet(lua_State* L) {
    const SaveGlobals& g = checkSaves(L).globals();
    const SaveGlobals::Value* v = g.find(luaL_checkstring(L, 1));
    if (!v) {
        lua_settop(L, 2);
        return 1;
    }
    pushGlobal(L, *v);
    return 1;
}

void pushGlobal(lua_State* L, const SaveGlobals::Value& value) {
    std::visit(
        [L](const auto& x) {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same_v<T, bool>) lua_pushboolean(L, x);
            else if constexpr (std::is_same_v<T, int> || std::is_same_v<T, float> || std::is_same_v<T, double>)
                lua_pushnumber(L, static_cast<double>(x));
            else if constexpr (std::is_same_v<T, std::string>) lua_pushlstring(L, x.data(), x.size());
            else if constexpr (std::is_same_v<T, BigNum>) pushBig(L, x);
            else if constexpr (std::is_same_v<T, Json>) pushJson(L, x);
            else pushVec3(L, x);
        },
        value);
}

// Both happen at the end of the frame (never in the middle of a script call).
int l_saveQuicksave(lua_State* L) {
    checkSaves(L).requestSave(SaveSystem::kQuickSlot);
    return 0;
}

int l_saveQuickload(lua_State* L) {
    checkSaves(L).requestLoad(SaveSystem::kQuickSlot);
    return 0;
}

std::string checkSlot(lua_State* L, int idx, const char* fn) {
    const std::string slot = luaL_checkstring(L, idx);
    if (!SaveSystem::validSlotName(slot))
        luaL_error(L, "%s: invalid slot name '%s' (use letters, digits, '-' and '_')", fn, slot.c_str());
    return slot;
}

// save.save(slot, summary = "", {world = true, thumbnail = true}): at the end of the frame
// (and when the app quits, after onQuit). world = false makes a data-only save;
// thumbnail = false skips the screenshot (autosaves). Returns true.
int l_saveSave(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    const std::string slot = checkSlot(L, 1, "save.save");
    const std::string summary = lua_isnoneornil(L, 2) ? std::string() : luaL_checkstring(L, 2);
    SaveOptions options;
    if (lua_istable(L, 3)) {
        options.world = optField(L, 3, "world", true);
        options.thumbnail = optField(L, 3, "thumbnail", true);
    }
    saves.requestSave(slot, summary, options);
    lua_pushboolean(L, 1);
    return 1;
}

// save.load(slot) -> true, or false and why: the slot is read and checked now, loaded at
// the end of the frame. Nothing happens on false (no save, a damaged file, a newer game
// version...), so the game can keep the file (save.restoreBackup) instead of saving over it.
int l_saveLoad(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    const std::string slot = checkSlot(L, 1, "save.load");
    SaveData data;
    const SaveResult r = saves.read(slot, data);
    if (!r) {
        lua_pushboolean(L, 0);
        lua_pushlstring(L, r.error.data(), r.error.size());
        return 2;
    }
    saves.requestLoad(slot);
    lua_pushboolean(L, 1);
    return 1;
}

// save.peek(slot) -> the slot's globals as a table {key = value}, without loading it; or
// nil and why.
int l_savePeek(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    const std::string slot = checkSlot(L, 1, "save.peek");
    SaveData data;
    const SaveResult r = saves.read(slot, data);
    if (!r) {
        lua_pushnil(L);
        lua_pushlstring(L, r.error.data(), r.error.size());
        return 2;
    }
    const auto& values = data.globals.values();
    lua_createtable(L, 0, static_cast<int>(values.size()));
    for (const auto& [key, value] : values) {
        pushGlobal(L, value);
        lua_rawsetfield(L, -2, key.c_str());
    }
    return 1;
}

// save.restoreBackup(slot) -> true, or false and why: puts the previous save of the slot
// (<slot>.save.bak, kept by every save) back in place of the current one.
int l_saveRestoreBackup(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    const SaveResult r = saves.restoreBackup(checkSlot(L, 1, "save.restoreBackup"));
    lua_pushboolean(L, r.ok());
    if (r) return 1;
    lua_pushlstring(L, r.error.data(), r.error.size());
    return 2;
}

int l_saveExists(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    lua_pushboolean(L, saves.exists(checkSlot(L, 1, "save.exists")));
    return 1;
}

int l_saveDelete(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    lua_pushboolean(L, saves.remove(checkSlot(L, 1, "save.delete")));
    return 1;
}

// save.timestamp(slot) -> unix seconds of the save, or nil.
int l_saveTimestamp(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    SaveMeta meta;
    if (saves.readMeta(checkSlot(L, 1, "save.timestamp"), meta)) lua_pushnumber(L, static_cast<double>(meta.timestamp));
    else lua_pushnil(L);
    return 1;
}

void pushMeta(lua_State* L, const SaveMeta& m) {
    lua_createtable(L, 0, 6);
    lua_pushstring(L, m.slot.c_str());
    lua_rawsetfield(L, -2, "slot");
    lua_pushstring(L, m.summary.c_str());
    lua_rawsetfield(L, -2, "summary");
    lua_pushnumber(L, static_cast<double>(m.timestamp));
    lua_rawsetfield(L, -2, "timestamp");
    lua_pushnumber(L, m.playTime);
    lua_rawsetfield(L, -2, "playTime");
    lua_pushnumber(L, m.gameVersion);
    lua_rawsetfield(L, -2, "gameVersion");
    lua_pushboolean(L, m.dataOnly);
    lua_rawsetfield(L, -2, "dataOnly");
}

// save.info(slot) -> {slot, summary, timestamp, playTime, gameVersion, dataOnly} or nil.
int l_saveInfo(lua_State* L) {
    SaveSystem& saves = checkSaves(L);
    SaveMeta meta;
    if (saves.readMeta(checkSlot(L, 1, "save.info"), meta)) pushMeta(L, meta);
    else lua_pushnil(L);
    return 1;
}

// save.list() -> array of save.info tables, newest first.
int l_saveList(lua_State* L) {
    const std::vector<SaveMeta> list = checkSaves(L).list();
    lua_createtable(L, static_cast<int>(list.size()), 0);
    int i = 1;
    for (const SaveMeta& m : list) {
        pushMeta(L, m);
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

// --- self <-> JSON (save games) ------------------------------------------------------------
// Plain values map to JSON; vec3, quat, entities and big numbers to {"$vec3": [..]},
// {"$quat": [x, y, z, w]}, {"$entity": id}, {"$big": "1.5e400"}; math.huge, -math.huge
// and NaN (JSON has no such numbers) to {"$num": "inf" | "-inf" | "nan"}; arrays (keys 1..n) to arrays; tables with string keys to objects;
// other tables to {"$table": [[key, value], ...]}. Functions, coroutines and userdata
// (other than big) are left out, and so is a table met a second time on the way down (cycles).

constexpr int kMaxSaveDepth = 32;

bool luaToJson(lua_State* L, int idx, Json& out, std::vector<const void*>& path);

bool tableToJson(lua_State* L, int idx, Json& out, std::vector<const void*>& path) {
    const void* id = lua_topointer(L, idx);
    if (path.size() >= kMaxSaveDepth || std::find(path.begin(), path.end(), id) != path.end()) return false;
    if (lua_getmetatable(L, idx)) {
        lua_getref(L, state(L).quatMetaRef);
        const bool isQuat = lua_rawequal(L, -1, -2) != 0;
        lua_pop(L, 2);
        if (isQuat) {
            const quat q = checkQuat(L, idx);
            out = Json::object({{"$quat", Json::array({toJson(q.x), toJson(q.y), toJson(q.z), toJson(q.w)})}});
            return true;
        }
    }
    path.push_back(id);
    Json pairs = Json::array();
    bool allStrings = true;
    const int n = lua_objlen(L, idx);
    int count = 0;
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        Json key, value;
        const int top = lua_gettop(L);
        if (luaToJson(L, top - 1, key, path) && luaToJson(L, top, value, path)) {
            if (!key.is_string()) allStrings = false;
            pairs.push_back(Json::array({std::move(key), std::move(value)}));
            count++;
        }
        lua_pop(L, 1);
    }
    path.pop_back();
    bool isArray = !allStrings && n > 0 && count == n;
    if (isArray) {
        // Every key first: the values are only moved out once it is sure to be an array.
        isArray = std::all_of(pairs.begin(), pairs.end(), [n](const Json& p) {
            const Json& k = p[0];
            return k.is_number() && k.get<double>() == std::floor(k.get<double>()) && k.get<double>() >= 1 && k.get<double>() <= n;
        });
        if (isArray) {
            std::vector<Json> items(static_cast<size_t>(n));
            for (Json& p : pairs) items[static_cast<size_t>(p[0].get<double>()) - 1] = std::move(p[1]);
            out = Json::array();
            for (Json& item : items) out.push_back(std::move(item));
            return true;
        }
    }
    if (allStrings) {
        out = Json::object();
        // Appended: the keys of a table are unique, and out[key] would search all of them each time.
        auto& object = out.get_ref<Json::object_t&>();
        object.reserve(pairs.size());
        for (Json& p : pairs) object.emplace_back(p[0].get<std::string>(), std::move(p[1]));
    } else {
        out = Json::object({{"$table", std::move(pairs)}});
    }
    return true;
}

bool luaToJson(lua_State* L, int idx, Json& out, std::vector<const void*>& path) {
    switch (lua_type(L, idx)) {
    case LUA_TBOOLEAN: out = lua_toboolean(L, idx) != 0; return true;
    case LUA_TNUMBER: {
        const double v = lua_tonumber(L, idx);
        if (std::isfinite(v)) out = v;
        else out = Json::object({{"$num", std::isnan(v) ? "nan" : (v > 0.0 ? "inf" : "-inf")}}); // JSON has no inf
        return true;
    }
    case LUA_TSTRING: {
        size_t len = 0;
        const char* str = lua_tolstring(L, idx, &len);
        out = std::string(str, len);
        return true;
    }
    case LUA_TVECTOR: out = Json::object({{"$vec3", toJson(checkVec3(L, idx))}}); return true;
    case LUA_TLIGHTUSERDATA:
        if (!isEntity(L, idx)) return false;
        out = Json::object({{"$entity", entt::to_integral(toEntity(L, idx))}});
        return true;
    case LUA_TUSERDATA:
        if (const BigNum* b = toBig(L, idx)) {
            out = Json::object({{"$big", b->toString()}});
            return true;
        }
        return false;
    case LUA_TTABLE: return tableToJson(L, idx, out, path);
    default: return false; // nil, functions, coroutines, userdata, buffers
    }
}

void pushJson(lua_State* L, const Json& j, int depth) {
    if (depth > kMaxSaveDepth) {
        lua_pushnil(L);
        return;
    }
    if (j.is_boolean()) lua_pushboolean(L, j.get<bool>());
    else if (j.is_number()) lua_pushnumber(L, j.get<double>());
    else if (j.is_string()) {
        const std::string& str = j.get_ref<const std::string&>();
        lua_pushlstring(L, str.data(), str.size());
    } else if (j.is_array()) {
        lua_createtable(L, static_cast<int>(j.size()), 0);
        int i = 1;
        for (const Json& item : j) {
            pushJson(L, item, depth + 1);
            lua_rawseti(L, -2, i++);
        }
    } else if (j.is_object()) {
        vec3 v;
        quat q;
        if (j.size() == 1 && j.contains("$vec3") && fromJson(j["$vec3"], v)) pushVec3(L, v);
        else if (j.size() == 1 && j.contains("$quat") && fromJson(j["$quat"], q)) pushQuat(L, q);
        else if (j.size() == 1 && j.contains("$big") && j["$big"].is_string() && BigNum::parse(j["$big"].get<std::string>()))
            pushBig(L, *BigNum::parse(j["$big"].get<std::string>()));
        else if (j.size() == 1 && j.contains("$num") && j["$num"].is_string()) {
            const std::string& t = j["$num"].get_ref<const std::string&>();
            const double inf = std::numeric_limits<double>::infinity();
            lua_pushnumber(L, t == "inf" ? inf : t == "-inf" ? -inf : std::numeric_limits<double>::quiet_NaN());
        } else if (j.size() == 1 && j.contains("$entity") && j["$entity"].is_number_unsigned())
            pushEntity(L, static_cast<Entity>(j["$entity"].get<std::underlying_type_t<Entity>>()));
        else if (j.size() == 1 && j.contains("$table") && j["$table"].is_array()) {
            lua_newtable(L);
            for (const Json& p : j["$table"]) {
                if (!p.is_array() || p.size() != 2) continue;
                pushJson(L, p[0], depth + 1);
                pushJson(L, p[1], depth + 1);
                if (lua_isnil(L, -2)) lua_pop(L, 2);
                else lua_rawset(L, -3);
            }
        } else {
            lua_createtable(L, 0, static_cast<int>(j.size()));
            for (auto it = j.begin(); it != j.end(); ++it) {
                lua_pushlstring(L, it.key().data(), it.key().size()); // may hold zero bytes
                pushJson(L, it.value(), depth + 1);
                lua_rawset(L, -3);
            }
        }
    } else {
        lua_pushnil(L);
    }
}

// --- data, require, lights, app, script, wall clock -----------------------------------

#include "scripting/ScriptGame.inl"

// --- Budget -----------------------------------------------------------------------

// Luau calls this at loop back edges and function calls: stop a call that has run
// past its deadline. The clock is read on every 64th call only.
void interrupt(lua_State* L, int gc) {
    if (gc >= 0) return; // a GC step: not a point where an error may be raised
    Impl& s = state(L);
    if (s.callDepth == 0 || s.activeBudget <= 0.0) return;
    if (!s.overBudget) {
        if ((++s.interruptCount & 63u) != 0) return;
        if (lua_clock() < s.deadline) return;
        s.overBudget = true; // from now on every safepoint raises, so pcall in the script can't swallow it
    }
    lua_Debug ar;
    const int ms = static_cast<int>(s.activeBudget * 1000.0 + 0.5);
    if (lua_getinfo(L, 0, "sl", &ar) && ar.currentline > 0)
        luaL_error(L, "%s:%d: script ran longer than its %d ms budget (endless loop?)", ar.short_src, ar.currentline, ms);
    luaL_error(L, "script ran longer than its %d ms budget (endless loop?)", ms);
}

// --- UI -----------------------------------------------------------------------------

#include "scripting/ScriptUi.inl"

} // namespace

// --- Impl -------------------------------------------------------------------------

void ScriptEngine::Impl::open() {
    L = luaL_newstate();
    lua_callbacks(L)->userdata = this;
    lua_callbacks(L)->interrupt = interrupt;
    // base, coroutine, table, os (clock/date/time only), string, math, debug
    // (traceback/info only), utf8, bit32, buffer, vector. Luau has no io, loadstring,
    // dofile or require in its VM library; ours (sandboxed to the assets folder) is below.
    luaL_openlibs(L);

    static const luaL_Reg kEntity[] = {
        {"valid", l_entityValid},
        {"name", l_entityName},
        {"setName", l_entitySetName},
        {"position", l_entityPosition},
        {"setPosition", l_entitySetPosition},
        {"rotation", l_entityRotation},
        {"setRotation", l_entitySetRotation},
        {"euler", l_entityEuler},
        {"setEuler", l_entitySetEuler},
        {"scale", l_entityScale},
        {"setScale", l_entitySetScale},
        {"destroy", l_entityDestroy},
        {"addMesh", l_entityAddMesh},
        {"setColor", l_entitySetColor},
        {"setPaintLoss", l_entitySetPaintLoss},
        {"paintLoss", l_entityPaintLoss},
        {"addRigidBody", l_entityAddRigidBody},
        {"addBoxShape", l_entityAddBoxShape},
        {"addSphereShape", l_entityAddSphereShape},
        {"addCapsuleShape", l_entityAddCapsuleShape},
        {"addScript", l_entityAddScript},
        {"addParticles", l_entityAddParticles},
        {"addNavAgent", l_entityAddNavAgent},
        {"addAudioSource", l_entityAddAudioSource},
        {"addLight", l_entityAddLight},
        {"setLight", l_entitySetLight},
        {"removeLight", l_entityRemoveLight},
        {"light", l_entityLight},
        {"setEmissive", l_entitySetEmissive},
        {nullptr, nullptr},
    };
    static const luaL_Reg kQuat[] = {
        {"identity", l_quatIdentity}, {"euler", l_quatEuler},     {"toEuler", l_quatToEuler},
        {"angleAxis", l_quatAngleAxis}, {"mul", l_quatMul},       {"rotate", l_quatRotate},
        {"inverse", l_quatInverse},   {"slerp", l_quatSlerp},     {"look", l_quatLook},
        {nullptr, nullptr},
    };
    static const luaL_Reg kWorld[] = {
        {"find", l_worldFind}, {"create", l_worldCreate}, {"destroy", l_entityDestroy}, {nullptr, nullptr}};
    static const luaL_Reg kInput[] = {{"down", l_inputDown},
                                      {"pressed", l_inputPressed},
                                      {"mouseDown", l_inputMouseDown},
                                      {"mouseDelta", l_inputMouseDelta},
                                      {nullptr, nullptr}};
    static const luaL_Reg kTime[] = {{"now", l_timeNow},
                                     {"dt", l_timeDt},
                                     {"wallClock", l_timeWallClock},
                                     {"setWallClockOffset", l_timeSetWallClockOffset},
                                     {"wallClockOffset", l_timeWallClockOffset},
                                     {nullptr, nullptr}};
    static const luaL_Reg kPhysics[] = {{"raycast", l_physicsRaycast},
                                        {"addImpulse", l_physicsAddImpulse},
                                        {"setLinearVelocity", l_physicsSetLinearVelocity},
                                        {"linearVelocity", l_physicsLinearVelocity},
                                        {"raycastAll", l_physicsRaycastAll},
                                        {"sphereCast", l_physicsSphereCast},
                                        {"boxCast", l_physicsBoxCast},
                                        {"capsuleCast", l_physicsCapsuleCast},
                                        {"overlapSphere", l_physicsOverlapSphere},
                                        {"overlapBox", l_physicsOverlapBox},
                                        {"joint", l_physicsJoint},
                                        {"hinge", l_physicsHinge},
                                        {"fixed", l_physicsFixed},
                                        {"distance", l_physicsDistance},
                                        {"setMotor", l_physicsSetMotor},
                                        {"removeJoint", l_physicsRemoveJoint},
                                        {"jointBroken", l_physicsJointBroken},
                                        {"jointPosition", l_physicsJointPosition},
                                        {nullptr, nullptr}};
    static const luaL_Reg kNav[] = {{"findPath", l_navFindPath},
                                    {"isReachable", l_navIsReachable},
                                    {"nearest", l_navNearest},
                                    {"randomPoint", l_navRandomPoint},
                                    {"raycast", l_navRaycast},
                                    {"setDestination", l_navSetDestination},
                                    {"arrived", l_navArrived},
                                    {"stop", l_navStop},
                                    {"velocity", l_navVelocity},
                                    {nullptr, nullptr}};
    static const luaL_Reg kTerrain[] = {{"height", l_terrainHeight}, {"normal", l_terrainNormal},   {"layer", l_terrainLayer},
                                        {"raycast", l_terrainRaycast}, {"raise", l_terrainRaise},  {"smooth", l_terrainSmooth},
                                        {"flatten", l_terrainFlatten}, {"paint", l_terrainPaint}, {nullptr, nullptr}};
    static const luaL_Reg kFluid[] = {{"create", l_fluidCreate},
                                      {"count", l_fluidCount},
                                      {"spawnBox", l_fluidSpawnBox},
                                      {"spawnSphere", l_fluidSpawnSphere},
                                      {"clear", l_fluidClear},
                                      {"countInBox", l_fluidCountInBox},
                                      {"litresInBox", l_fluidLitresInBox},
                                      {"countInSphere", l_fluidCountInSphere},
                                      {"wet", l_fluidWet},
                                      {"push", l_fluidPush},
                                      {"blast", l_fluidBlast},
                                      {"asleep", l_fluidAsleep},
                                      {"setEmitting", l_fluidSetEmitting},
                                      {"emitted", l_fluidEmitted},
                                      {"drained", l_fluidDrained},
                                      {"reset", l_fluidReset},
                                      {nullptr, nullptr}};
    static const luaL_Reg kWater[] = {{"create", l_waterCreate},       {"sample", l_waterSample}, {"height", l_waterHeight},
                                      {"depth", l_waterDepth},         {"underwater", l_waterUnderwater},
                                      {"splash", l_waterSplash},       {nullptr, nullptr}};
    static const luaL_Reg kAudio[] = {{"play", l_audioPlay},
                                      {"play3D", l_audioPlay3D},
                                      {"stop", l_audioStop},
                                      {"playing", l_audioPlaying},
                                      {"setVoicePosition", l_audioSetVoicePosition},
                                      {"setBusVolume", l_audioSetBusVolume},
                                      {"busVolume", l_audioBusVolume},
                                      {"setBusMuted", l_audioSetBusMuted},
                                      {nullptr, nullptr}};
    static const luaL_Reg kParticles[] = {{"emit", l_particlesEmit},   {"play", l_particlesPlay},
                                          {"stop", l_particlesStop},   {"count", l_particlesCount},
                                          {"playing", l_particlesPlaying}, {nullptr, nullptr}};
    static const luaL_Reg kSave[] = {{"set", l_saveSet},
                                     {"get", l_saveGet},
                                     {"quicksave", l_saveQuicksave},
                                     {"quickload", l_saveQuickload},
                                     {"save", l_saveSave},
                                     {"load", l_saveLoad},
                                     {"exists", l_saveExists},
                                     {"delete", l_saveDelete},
                                     {"timestamp", l_saveTimestamp},
                                     {"info", l_saveInfo},
                                     {"list", l_saveList},
                                     {"peek", l_savePeek},
                                     {"restoreBackup", l_saveRestoreBackup},
                                     {nullptr, nullptr}};
    static const luaL_Reg kData[] = {{"load", l_dataLoad}, {"decode", l_dataDecode}, {"encode", l_dataEncode}, {nullptr, nullptr}};
    static const luaL_Reg kApp[] = {{"quit", l_appQuit}, {nullptr, nullptr}};
    static const luaL_Reg kScript[] = {{"setBudget", l_scriptSetBudget}, {"budget", l_scriptBudget}, {nullptr, nullptr}};
    static const luaL_Reg kEnv[] = {{"get", l_envGet}, {"set", l_envSet}, {nullptr, nullptr}};
    static const luaL_Reg kCutscene[] = {{"play", l_cutscenePlay},         {"stop", l_cutsceneStop},
                                         {"pause", l_cutscenePause},       {"playing", l_cutscenePlaying},
                                         {"time", l_cutsceneTime},         {"setTime", l_cutsceneSetTime},
                                         {"duration", l_cutsceneDuration}, {"active", l_cutsceneActive},
                                         {nullptr, nullptr}};
    static const luaL_Reg kLog[] = {{"info", l_logInfo}, {"warn", l_logWarn}, {"error", l_logError}, {nullptr, nullptr}};

    // Entity handles: one metatable for the light userdata type.
    lua_setlightuserdataname(L, kEntityTag, "Entity");
    lua_pushlightuserdatatagged(L, nullptr, kEntityTag);
    lua_createtable(L, 0, 4);
    lua_newtable(L);
    luaL_register(L, nullptr, kEntity);
    lua_setreadonly(L, -1, true);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_entityToString, "tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushstring(L, "Entity");
    lua_setfield(L, -2, "__type");
    lua_pushstring(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setreadonly(L, -1, true);
    lua_setmetatable(L, -2);
    lua_pop(L, 1);

    // Quaternion metatable: q * q, q * vector, tostring(q).
    lua_createtable(L, 0, 3);
    lua_pushcfunction(L, l_quatMul, "mul");
    lua_setfield(L, -2, "__mul");
    lua_pushcfunction(L, l_quatToString, "tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushstring(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setreadonly(L, -1, true);
    quatMetaRef = lua_ref(L, -1);
    lua_pop(L, 1);

    luaL_register(L, "quat", kQuat);
    luaL_register(L, "world", kWorld);
    luaL_register(L, "input", kInput);
    luaL_register(L, "time", kTime);
    luaL_register(L, "physics", kPhysics);
    luaL_register(L, "audio", kAudio);
    luaL_register(L, "log", kLog);
    luaL_register(L, "particles", kParticles);
    luaL_register(L, "nav", kNav);
    luaL_register(L, "save", kSave);
    luaL_register(L, "cutscene", kCutscene);
    luaL_register(L, "terrain", kTerrain);
    luaL_register(L, "fluid", kFluid);
    luaL_register(L, "water", kWater);
    luaL_register(L, "data", kData);
    luaL_register(L, "app", kApp);
    luaL_register(L, "script", kScript);
    luaL_register(L, "env", kEnv);
    lua_pop(L, 18);

    openUiLibrary(L);
    openBigLibrary(L);
    openFmtLibrary(L);
    overrideOsClock(L);
    lua_pushcfunction(L, l_require, "require");
    lua_setglobal(L, "require");

    lua_pushcfunction(L, l_vec3, "vec3");
    lua_setglobal(L, "vec3");
    lua_pushcfunction(L, l_logInfo, "print");
    lua_setglobal(L, "print");

    // Read-only libraries and globals; every chunk then runs in its own sandboxed
    // thread (see execute), whose globals are private to it.
    luaL_sandbox(L);
}

void ScriptEngine::Impl::report(const std::string& message, const char* note) {
    errors++;
    lastError = message;
    SD_ERROR("[script] {}{}", message, note);
}

bool ScriptEngine::Impl::pcall(lua_State* T, int nargs, int nresults, double budgetOverride) {
    return pcall(T, nargs, nresults, budgetOverride, nullptr);
}

bool ScriptEngine::Impl::pcall(lua_State* T, int nargs, int nresults, double budgetOverride, std::string* error) {
    if (callDepth++ == 0) {
        activeBudget = budgetOverride >= 0.0 ? budgetOverride : budget;
        callStart = lua_clock();
        deadline = callStart + activeBudget;
        interruptCount = 0;
        overBudget = false;
    }
    const int status = lua_pcall(T, nargs, nresults, 0);
    callDepth--;
    if (status == 0) return true;
    const char* message = lua_tostring(T, -1);
    std::string text = message ? std::string(message) : std::string("script raised a ") + luaL_typename(T, -1) + " value";
    if (error) *error = std::move(text);
    else report(text);
    lua_pop(T, 1);
    return false;
}

bool ScriptEngine::Impl::compile(std::string_view source, const std::string& displayName, std::string& bytecode) {
    return compile(source, displayName, bytecode, nullptr);
}

bool ScriptEngine::Impl::compile(std::string_view source, const std::string& displayName, std::string& bytecode,
                                 std::string* error) {
    lua_CompileOptions options{};
    options.optimizationLevel = 1;
    options.debugLevel = 1; // line numbers for error messages
    options.vectorCtor = "vec3";
    size_t size = 0;
    char* data = luau_compile(source.data(), source.size(), &options, &size);
    if (!data) {
        if (error) *error = displayName + ": out of memory while compiling";
        else report(displayName + ": out of memory while compiling");
        return false;
    }
    const bool ok = size > 0 && data[0] != 0; // a leading 0 byte marks an error: ":line: message" follows
    if (ok) bytecode.assign(data, size);
    else {
        std::string text = displayName + (size > 1 ? std::string(data + 1, size - 1) : std::string(": compile error"));
        if (error) *error = std::move(text);
        else report(text);
    }
    std::free(data);
    return ok;
}

bool ScriptEngine::Impl::execute(const std::string& bytecode, const std::string& displayName, int nresults,
                                 std::string* error) {
    const int top = lua_gettop(L);
    lua_State* T = lua_newthread(L); // stays on L's stack (so it is not collected) while it runs
    luaL_sandboxthread(T);
    const std::string chunkName = "=" + displayName;
    if (luau_load(T, chunkName.c_str(), bytecode.data(), bytecode.size(), 0) != 0) {
        const char* message = lua_tostring(T, -1);
        std::string text = message ? message : displayName + ": cannot load bytecode";
        if (error) *error = std::move(text);
        else report(text);
        lua_settop(L, top);
        return false;
    }
    if (!pcall(T, 0, nresults, -1.0, error)) {
        lua_settop(L, top);
        return false;
    }
    lua_xmove(T, L, nresults);
    lua_remove(L, top + 1); // the thread
    return true;
}

Module& ScriptEngine::Impl::module(const std::string& path) {
    auto it = modules.find(path);
    if (it != modules.end()) return *it->second;
    auto created = std::make_unique<Module>();
    created->path = path;
    Module& m = *created;
    modules.emplace(path, std::move(created));
    load(m); // on failure its instances wait for a reload that works
    watch(m);
    return m;
}

bool ScriptEngine::Impl::load(Module& m) {
    const std::optional<std::string> source = assets::readText(m.path);
    if (!source) {
        report(m.path + ": cannot read script file");
        return false;
    }
    std::string bytecode;
    if (!compile(*source, m.path, bytecode)) return false;
    // The new version sets its own budget, or has none; the old one keeps its if this fails.
    const double oldBudget = std::exchange(m.budget, -1.0);
    if (!execute(bytecode, m.path, 1)) {
        m.budget = oldBudget;
        return false;
    }
    if (!lua_istable(L, -1)) {
        report(m.path + ": a script must return a table (got " + luaL_typename(L, -1) + ")");
        lua_pop(L, 1);
        m.budget = oldBudget;
        return false;
    }
    auto has = [this](const char* name) {
        lua_rawgetfield(L, -1, name);
        const bool fn = lua_isfunction(L, -1);
        lua_pop(L, 1);
        return fn;
    };
    m.hasStart = has("start");
    m.hasUpdate = has("update");
    m.hasFixedUpdate = has("fixedUpdate");
    m.hasContact = has("onContact");
    m.hasDestroy = has("destroy");
    m.hasSave = has("onSave");
    m.hasLoad = has("onLoad");
    m.hasQuit = has("onQuit");

    if (m.ref != LUA_NOREF) lua_unref(L, m.ref);
    if (m.metaRef != LUA_NOREF) lua_unref(L, m.metaRef);
    m.ref = lua_ref(L, -1);
    lua_createtable(L, 0, 1);
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "__index");
    m.metaRef = lua_ref(L, -1);
    lua_pop(L, 2);
    m.bytecode = std::move(bytecode);
    return true;
}

bool ScriptEngine::Impl::reload(Module& m) {
    if (!load(m)) {
        if (m.ref != LUA_NOREF) SD_WARN("[script] {}: reload failed, the previous version keeps running", m.path);
        return false;
    }
    size_t count = 0;
    for (auto& inst : instances) {
        if (inst->module != &m) continue;
        // A new self that keeps the old one's data (not its functions or coroutines).
        const int fresh = newSelf(inst->entity, m);
        lua_getref(L, fresh);
        lua_getref(L, inst->selfRef);
        const int to = lua_gettop(L) - 1;
        const int from = to + 1;
        lua_pushnil(L);
        while (lua_next(L, from) != 0) {
            const int type = lua_type(L, -1);
            const bool isEntityKey = lua_type(L, -2) == LUA_TSTRING && std::strcmp(lua_tostring(L, -2), "entity") == 0;
            if (type == LUA_TFUNCTION || type == LUA_TTHREAD || isEntityKey) {
                lua_pop(L, 1);
                continue;
            }
            lua_pushvalue(L, -2); // key value key
            lua_insert(L, -2);    // key key value
            lua_rawset(L, to);
        }
        lua_pop(L, 2);
        lua_unref(L, inst->selfRef);
        inst->selfRef = fresh;
        inst->started = false; // start(self) runs again at the next update
        inst->failed = false;
        count++;
    }
    SD_INFO("[script] reloaded {} ({} instance{})", m.path, count, count == 1 ? "" : "s");
    return true;
}

void ScriptEngine::Impl::watch(Module& m) {
    if (!watcher || m.watch != kNullWatch) return;
    m.watch = watcher->watch(m.path, [this, path = m.path] { fileChanged(path); });
}

void ScriptEngine::Impl::watchRequired(Required& r) {
    if (!watcher || r.watch != kNullWatch) return;
    r.watch = watcher->watch(r.path, [this, path = r.path] { fileChanged(path); });
}

void ScriptEngine::Impl::require(lua_State* T, const std::string& path, const std::string& requirer) {
    if (!requirer.empty() && requirer != path) dependents[path].insert(requirer);
    auto it = required.find(path);
    if (it == required.end()) {
        auto created = std::make_unique<Required>();
        created->path = path;
        it = required.emplace(path, std::move(created)).first;
    }
    Required& r = *it->second;
    watchRequired(r);
    if (r.ref != LUA_NOREF) {
        lua_getref(T, r.ref);
        return;
    }
    if (r.loading) luaL_error(T, "require: '%s' is required again while it is loading (a require cycle)", path.c_str());
    const std::optional<std::string> source = assets::readText(path);
    if (!source) luaL_error(T, "require: can't read '%s'", path.c_str());
    std::string bytecode, error;
    // The error is raised in the calling script (which reports it), not reported here too.
    if (!compile(*source, path, bytecode, &error)) luaL_error(T, "require: '%s' does not compile: %s", path.c_str(), error.c_str());
    bool ok = false;
    {
        struct Loading { // cleared however execute ends (an out-of-memory error unwinds through here)
            Required& r;
            explicit Loading(Required& req) : r(req) { r.loading = true; }
            ~Loading() { r.loading = false; }
        } loading(r);
        ok = execute(bytecode, path, 1, &error); // the value is on L
    }
    if (!ok) luaL_error(T, "require('%s') failed: %s", path.c_str(), error.c_str());
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1); // like Lua: a file that returns nothing is required as true
    }
    r.ref = lua_ref(L, -1);
    if (T != L) lua_xmove(L, T, 1);
}

bool ScriptEngine::Impl::fileChanged(const std::string& path) {
    // A required file that no longer compiles keeps its old value, and nothing reloads.
    if (auto it = required.find(path); it != required.end()) {
        const std::optional<std::string> source = assets::readText(path);
        std::string bytecode;
        if (!source) {
            report(path + ": cannot read script file");
            return false;
        }
        if (!compile(*source, path, bytecode)) {
            SD_WARN("[script] {}: reload failed, the previous version keeps running", path);
            return false;
        }
    }
    // The file and everything that required it, directly or not, dependencies first.
    std::vector<std::string> order{path};
    std::set<std::string> seen{path};
    for (size_t i = 0; i < order.size(); ++i) {
        auto d = dependents.find(order[i]);
        if (d == dependents.end()) continue;
        for (const std::string& dep : d->second)
            if (seen.insert(dep).second) order.push_back(dep);
    }
    for (const std::string& p : order) {
        auto it = required.find(p);
        if (it == required.end() || it->second->loading || it->second->ref == LUA_NOREF) continue;
        lua_unref(L, it->second->ref);
        it->second->ref = LUA_NOREF; // loaded again by the next require
    }
    bool ok = true;
    bool any = false;
    for (const std::string& p : order) {
        auto it = modules.find(p);
        if (it == modules.end()) continue;
        any = true;
        ok = reload(*it->second) && ok;
    }
    if (!any && required.count(path)) SD_INFO("[script] {} changed; it loads again at its next require", path);
    return ok;
}

void ScriptEngine::Impl::unwatch(Module& m) {
    if (watcher && m.watch != kNullWatch) watcher->unwatch(m.watch);
    m.watch = kNullWatch;
}

int ScriptEngine::Impl::newSelf(Entity e, const Module& m) {
    lua_createtable(L, 0, 4);
    pushEntity(L, e);
    lua_rawsetfield(L, -2, "entity");
    if (m.metaRef != LUA_NOREF) {
        lua_getref(L, m.metaRef);
        lua_setmetatable(L, -2);
    }
    const int ref = lua_ref(L, -1);
    lua_pop(L, 1);
    return ref;
}

bool ScriptEngine::Impl::alive(const Instance& inst) const {
    if (!world.valid(inst.entity) || world.pendingDestroy(inst.entity)) return false;
    const Script* script = world.registry().try_get<Script>(inst.entity);
    return script && script->path == inst.module->path;
}

void ScriptEngine::Impl::reap() {
    // Index loop: a destroy hook cannot add instances, but keep it robust anyway.
    for (size_t i = 0; i < instances.size();) {
        Instance& inst = *instances[i];
        if (alive(inst)) {
            ++i;
            continue;
        }
        if (inst.started && inst.module->hasDestroy) call(inst, "destroy");
        lua_unref(L, inst.selfRef);
        byEntity.erase(inst.entity);
        instances.erase(instances.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void ScriptEngine::Impl::createInstances() {
    std::vector<Entity> fresh;
    for (auto [e, script] : world.view<Script>().each()) {
        if (script.path.empty() || world.pendingDestroy(e) || byEntity.count(e)) continue;
        fresh.push_back(e);
    }
    std::sort(fresh.begin(), fresh.end()); // view order is not creation order: make it deterministic
    for (Entity e : fresh) {
        auto inst = std::make_unique<Instance>();
        inst->entity = e;
        inst->module = &module(world.get<Script>(e).path);
        inst->selfRef = newSelf(e, *inst->module);
        byEntity[e] = inst.get();
        instances.push_back(std::move(inst));
    }
}

void ScriptEngine::Impl::sync() {
    reap();
    createInstances();
    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& inst = *instances[i];
        if (inst.started || inst.failed || inst.module->ref == LUA_NOREF) continue;
        inst.started = true;
        if (inst.module->hasStart) call(inst, "start");
    }
}

template <typename PushArgs>
void ScriptEngine::Impl::call(Instance& inst, const char* hook, int nargs, PushArgs&& pushArgs) {
    if (inst.failed || inst.module->ref == LUA_NOREF) return;
    lua_getref(L, inst.module->ref);
    lua_rawgetfield(L, -1, hook);
    lua_remove(L, -2);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_getref(L, inst.selfRef);
    pushArgs();
    Instance* previous = current;
    current = &inst;
    const bool ok = pcall(L, 1 + nargs, 0, inst.module->budget);
    current = previous;
    if (!ok) {
        inst.failed = true;
        SD_WARN("[script] {}: '{}' stopped on entity {} until the file is reloaded", inst.module->path, hook,
                static_cast<u32>(entt::to_entity(inst.entity)));
    }
}

// --- ScriptEngine -----------------------------------------------------------------

ScriptEngine::ScriptEngine(World& world, PhysicsWorld& physics) : m_impl(std::make_unique<Impl>(world, physics)) {
    m_impl->open();
}

ScriptEngine::~ScriptEngine() {
    Impl& s = *m_impl;
    for (auto& inst : s.instances)
        if (inst->started && inst->module->hasDestroy) s.call(*inst, "destroy");
    for (auto& [path, m] : s.modules) s.unwatch(*m);
    if (s.watcher)
        for (auto& [path, r] : s.required)
            if (r->watch != kNullWatch) s.watcher->unwatch(r->watch);
    s.uiAlive.reset(); // UI callbacks that outlive the engine must not touch the closed state
    lua_close(s.L);
    // The offset is process-wide: a script that moved the clock must not leave the next
    // scene (or the editor after play) in the future.
    if (s.movedWallClock) setWallClockOffset(0.0);
}

bool ScriptEngine::callFunction(Entity e, const std::string& function, const std::string& arg) {
    Impl& s = *m_impl;
    if (function.empty()) return false;
    auto it = s.byEntity.find(e);
    if (it == s.byEntity.end() || !it->second) return false;
    Instance& inst = *it->second;
    if (!s.alive(inst) || inst.failed || inst.module->ref == LUA_NOREF) return false;
    lua_getref(s.L, inst.module->ref);
    lua_rawgetfield(s.L, -1, function.c_str());
    const bool exists = lua_isfunction(s.L, -1);
    lua_pop(s.L, 2);
    if (!exists) {
        SD_WARN("[script] {} has no function '{}'", inst.module->path, function);
        return false;
    }
    if (!inst.started) {
        inst.started = true;
        if (inst.module->hasStart) s.call(inst, "start");
    }
    const size_t errorsBefore = s.errors;
    s.call(inst, function.c_str(), 1, [&] { lua_pushlstring(s.L, arg.data(), arg.size()); });
    return s.errors == errorsBefore;
}

void ScriptEngine::setInput(const Input* input) { m_impl->input = input; }

void ScriptEngine::setAudio(Audio* audio) {
    if (m_impl->audio != audio) m_impl->sounds.clear();
    m_impl->audio = audio;
}

void ScriptEngine::setMeshLibrary(MeshLibrary* meshes) { m_impl->meshes = meshes; }
void ScriptEngine::setUi(UiContext* ui) { m_impl->ui = ui; }
void ScriptEngine::setNavigation(Navigation* navigation) { m_impl->nav = navigation; }
void ScriptEngine::setSaveSystem(SaveSystem* saves) { m_impl->saves = saves; }
void ScriptEngine::setEnvironment(Environment* environment) { m_impl->env = environment; }

void ScriptEngine::setAssetWatcher(AssetWatcher* watcher) {
    Impl& s = *m_impl;
    if (s.watcher == watcher) return;
    for (auto& [path, m] : s.modules) s.unwatch(*m);
    for (auto& [path, r] : s.required) {
        if (s.watcher && r->watch != kNullWatch) s.watcher->unwatch(r->watch);
        r->watch = kNullWatch;
    }
    s.watcher = watcher;
    for (auto& [path, m] : s.modules) s.watch(*m);
    for (auto& [path, r] : s.required) s.watchRequired(*r);
}

void ScriptEngine::setCallBudget(double seconds) { m_impl->budget = seconds > 0.0 ? seconds : 0.0; }
double ScriptEngine::callBudget() const { return m_impl->budget; }

void ScriptEngine::fixedUpdate(float dt) {
    SD_PROFILE_SCOPE("Scripts fixedUpdate");
    Impl& s = *m_impl;
    s.dt = dt;
    s.now += static_cast<double>(dt);
    s.inFixedUpdate = true;
    s.sync();
    for (size_t i = 0; i < s.instances.size(); ++i) {
        Instance& inst = *s.instances[i];
        if (!inst.started || !inst.module->hasFixedUpdate) continue;
        s.call(inst, "fixedUpdate", 1, [&] { lua_pushnumber(s.L, static_cast<double>(dt)); });
    }
    s.inFixedUpdate = false;
}

void ScriptEngine::update(float dt) {
    SD_PROFILE_SCOPE("Scripts update");
    Impl& s = *m_impl;
    s.dt = dt;
    s.sync();
    for (size_t i = 0; i < s.instances.size(); ++i) {
        Instance& inst = *s.instances[i];
        if (!inst.started || !inst.module->hasUpdate) continue;
        s.call(inst, "update", 1, [&] { lua_pushnumber(s.L, static_cast<double>(dt)); });
    }
}

void ScriptEngine::dispatchContacts() {
    Impl& s = *m_impl;
    if (s.instances.empty() || s.physics.contacts().empty()) return;
    SD_PROFILE_SCOPE("Scripts onContact");
    const std::vector<ContactEvent> events = s.physics.contacts(); // copy: a script may raycast (which syncs bodies)
    s.inFixedUpdate = true;
    for (const ContactEvent& ev : events) {
        for (int side = 0; side < 2; ++side) {
            const Entity self = side == 0 ? ev.a : ev.b;
            const Entity other = side == 0 ? ev.b : ev.a;
            auto it = s.byEntity.find(self);
            if (it == s.byEntity.end()) continue;
            Instance& inst = *it->second;
            if (!inst.started || !inst.module->hasContact || !s.world.valid(self)) continue;
            s.call(inst, "onContact", 2, [&] {
                lua_State* L = s.L;
                pushEntity(L, other); // may already be destroyed on "end": check other:valid()
                lua_createtable(L, 0, 4);
                lua_pushstring(L, ev.type == ContactEvent::Type::Begin ? "begin" : "end");
                lua_rawsetfield(L, -2, "type");
                pushVec3(L, ev.point);
                lua_rawsetfield(L, -2, "point");
                pushVec3(L, side == 0 ? ev.normal : -ev.normal); // from self toward other
                lua_rawsetfield(L, -2, "normal");
                lua_pushnumber(L, ev.speed);
                lua_rawsetfield(L, -2, "speed");
            });
        }
    }
    s.inFixedUpdate = false;
}

void ScriptEngine::collectDestroyed() { m_impl->reap(); }

bool ScriptEngine::run(std::string_view source, const std::string& chunkName) {
    Impl& s = *m_impl;
    std::string bytecode;
    return s.compile(source, chunkName, bytecode) && s.execute(bytecode, chunkName, 0);
}

bool ScriptEngine::reload(const std::string& path) {
    if (!m_impl->modules.count(path) && !m_impl->required.count(path)) return false;
    return m_impl->fileChanged(path);
}

void ScriptEngine::notifyQuit() {
    Impl& s = *m_impl;
    for (size_t i = 0; i < s.instances.size(); ++i) {
        Instance& inst = *s.instances[i];
        if (!inst.started || !inst.module->hasQuit || !s.alive(inst)) continue;
        s.call(inst, "onQuit");
    }
}

void ScriptEngine::setQuitHandler(std::function<void(int exitCode)> handler) { m_impl->quitHandler = std::move(handler); }
std::optional<int> ScriptEngine::quitRequest() const { return m_impl->quitRequest; }

bool ScriptEngine::required(const std::string& path) const {
    auto it = m_impl->required.find(path);
    return it != m_impl->required.end() && it->second->ref != LUA_NOREF;
}

Json ScriptEngine::saveState() {
    Impl& s = *m_impl;
    Json out = Json::object();
    for (size_t i = 0; i < s.instances.size(); ++i) {
        Instance& inst = *s.instances[i];
        if (!inst.started || inst.failed || !s.alive(inst)) continue;
        if (inst.module->hasSave) s.call(inst, "onSave");
        lua_State* L = s.L;
        lua_getref(L, inst.selfRef);
        const int self = lua_gettop(L);
        Json fields = Json::object();
        std::vector<const void*> path{lua_topointer(L, self)};
        lua_pushnil(L);
        while (lua_next(L, self) != 0) {
            Json value;
            if (lua_type(L, -2) == LUA_TSTRING && std::strcmp(lua_tostring(L, -2), "entity") != 0 &&
                luaToJson(L, lua_gettop(L), value, path))
                fields[lua_tostring(L, -2)] = std::move(value);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        out[std::to_string(entt::to_integral(inst.entity))] = std::move(fields);
    }
    return out;
}

void ScriptEngine::loadState(const Json& state, bool keepInstances) {
    Impl& s = *m_impl;
    lua_State* L = s.L;
    if (!keepInstances) {
        for (auto& inst : s.instances) lua_unref(L, inst->selfRef);
        s.instances.clear();
        s.byEntity.clear();
    } else {
        s.reap(); // destroy(self) of instances whose entity is gone, as at the end of a frame
    }
    s.createInstances();
    std::vector<Instance*> restored;
    for (auto& inst : s.instances) {
        if (!state.is_object()) break;
        auto it = state.find(std::to_string(entt::to_integral(inst->entity)));
        if (it == state.end() || !it->is_object() || inst->module->ref == LUA_NOREF) continue;
        lua_getref(L, inst->selfRef);
        for (auto f = it->begin(); f != it->end(); ++f) {
            if (f.key() == "entity") continue;
            pushJson(L, f.value());
            lua_rawsetfield(L, -2, f.key().c_str());
        }
        lua_pop(L, 1);
        inst->started = true;
        restored.push_back(inst.get());
    }
    for (Instance* inst : restored)
        if (inst->module->hasLoad) s.call(*inst, "onLoad");
}

size_t ScriptEngine::instanceCount() const { return m_impl->instances.size(); }
bool ScriptEngine::hasInstance(Entity e) const { return m_impl->byEntity.count(e) != 0; }

bool ScriptEngine::failed(Entity e) const {
    auto it = m_impl->byEntity.find(e);
    return it != m_impl->byEntity.end() && it->second->failed;
}

bool ScriptEngine::loaded(const std::string& path) const {
    auto it = m_impl->modules.find(path);
    return it != m_impl->modules.end() && it->second->ref != LUA_NOREF;
}

const std::string& ScriptEngine::bytecode(const std::string& path) const {
    static const std::string kNone;
    auto it = m_impl->modules.find(path);
    return it != m_impl->modules.end() ? it->second->bytecode : kNone;
}

size_t ScriptEngine::errorCount() const { return m_impl->errors; }
const std::string& ScriptEngine::lastError() const { return m_impl->lastError; }

} // namespace sd
