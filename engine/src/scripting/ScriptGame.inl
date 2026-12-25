// Script libraries for whole games: data (JSON files), require, lights and emissive
// materials on entities, app (quit), script (call budget) and the wall clock (time,
// os.time / os.date). Included by ScriptEngine.cpp inside its anonymous namespace, after
// the JSON helpers.

// --- Sandboxed asset paths -------------------------------------------------------------

// A path a script may read: relative to the assets folder, no "..", no drive or root.
bool safeAssetPath(const std::string& p) {
    if (p.empty() || p[0] == '/' || p[0] == '\\') return false;
    if (p.size() >= 2 && p[1] == ':') return false;
    size_t start = 0;
    while (start <= p.size()) {
        size_t end = p.find_first_of("/\\", start);
        if (end == std::string::npos) end = p.size();
        if (p.compare(start, end - start, "..") == 0) return false;
        start = end + 1;
    }
    return true;
}

std::string checkAssetPath(lua_State* L, int idx, const char* fn) {
    std::string p = luaL_checkstring(L, idx);
    if (!safeAssetPath(p)) luaL_error(L, "%s: '%s' is not a path inside the assets folder", fn, p.c_str());
    return p;
}

// --- data ------------------------------------------------------------------------------

// JSON text -> a Luau value (objects -> tables, arrays -> 1-based tables, null -> nil, and
// the save markers {"$big": ..}, {"$vec3": ..} back to their types).
void pushParsedJson(lua_State* L, const std::string& text, const char* what) {
    Json j;
    try {
        j = Json::parse(text, nullptr, true, /*ignore_comments*/ true);
    } catch (const std::exception& ex) {
        luaL_error(L, "%s: %s", what, ex.what());
    }
    pushJson(L, j);
}

// data.load(path) -> the JSON file under the assets folder as a table.
int l_dataLoad(lua_State* L) {
    const std::string path = checkAssetPath(L, 1, "data.load");
    const std::optional<std::string> text = assets::readText(path);
    if (!text) luaL_error(L, "data.load: can't read '%s'", path.c_str());
    pushParsedJson(L, *text, ("data.load: " + path).c_str());
    return 1;
}

// data.decode(text) -> value.
int l_dataDecode(lua_State* L) {
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    pushParsedJson(L, std::string(text, len), "data.decode");
    return 1;
}

// data.encode(value, pretty = false) -> JSON text (big numbers as {"$big": "..."}).
int l_dataEncode(lua_State* L) {
    Json j;
    std::vector<const void*> path;
    if (!luaToJson(L, 1, j, path)) luaL_error(L, "data.encode: a %s can't be written as JSON", luaL_typename(L, 1));
    const std::string out = j.dump(lua_toboolean(L, 2) ? 2 : -1, ' ', false, Json::error_handler_t::replace);
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// --- require ---------------------------------------------------------------------------

// "./scripts//econ.luau" -> "scripts/econ.luau" (and lower case on Windows, whose file
// names ignore case), so one file is one cache entry however it is spelled.
std::string normaliseAssetPath(const std::string& p) {
    std::string out;
    size_t start = 0;
    while (start <= p.size()) {
        size_t end = p.find_first_of("/\\", start);
        if (end == std::string::npos) end = p.size();
        const std::string part = p.substr(start, end - start);
        if (!part.empty() && part != ".") {
            if (!out.empty()) out += '/';
            out += part;
        }
        start = end + 1;
    }
#ifdef _WIN32
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
    return out;
}

// The file of the nearest Luau function on the stack (pcall(require, "x") is called by
// pcall, a C function, on behalf of the script that called pcall). "" if none.
std::string callingFile(lua_State* L) {
    lua_Debug ar;
    for (int level = 1; lua_getinfo(L, level, "s", &ar); ++level) {
        if (ar.what && std::strcmp(ar.what, "C") == 0) continue;
        if (ar.source && ar.source[0] == '=') return ar.source + 1;
        return {};
    }
    return {};
}

// require(path) -> the value the file returns ("scripts/econ.luau"; ".luau" may be left out).
int l_require(lua_State* L) {
    std::string path = normaliseAssetPath(checkAssetPath(L, 1, "require"));
    if (path.empty()) luaL_error(L, "require: '%s' names no file", lua_tostring(L, 1));
    auto endsWith = [&](const char* ext) {
        const size_t n = std::strlen(ext);
        return path.size() >= n && path.compare(path.size() - n, n, ext) == 0;
    };
    if (!endsWith(".luau") && !endsWith(".lua")) path += ".luau";
    state(L).require(L, path, callingFile(L));
    return 1;
}

// --- Lights and emissive ---------------------------------------------------------------

// A colour: vec3(r, g, b), {r, g, b}, {r = .., g = .., b = ..} or "#rrggbb" (sRGB, 0..1).
vec3 checkColor(lua_State* L, int idx) {
    if (const float* v = lua_tovector(L, idx)) return {v[0], v[1], v[2]};
    if (lua_isstring(L, idx)) {
        vec4 c(1.0f);
        if (parseHexColor(lua_tostring(L, idx), c)) return vec3(c);
    }
    if (lua_istable(L, idx)) {
        vec3 c(1.0f);
        const char* names[3] = {"r", "g", "b"};
        bool ok = true;
        for (int i = 0; i < 3; ++i) {
            lua_rawgetfield(L, idx, names[i]);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, idx, i + 1);
            }
            if (lua_isnumber(L, -1)) c[i] = static_cast<float>(lua_tonumber(L, -1));
            else ok = false;
            lua_pop(L, 1);
        }
        if (ok) return c;
    }
    luaL_error(L, "colour must be vec3(r, g, b), {r, g, b} or \"#rrggbb\" (got %s)", luaL_typename(L, idx));
    return vec3(1.0f);
}

// Reads the keys present in the table at idx into `light` (the others stay as they are).
void readLight(lua_State* L, int idx, PointLightComponent& light) {
    luaL_checktype(L, idx, LUA_TTABLE);
    auto field = [&](const char* name) {
        lua_rawgetfield(L, idx, name);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            return false;
        }
        return true;
    };
    auto number = [&](const char* name, float& out) {
        if (!field(name)) return;
        out = static_cast<float>(luaL_checknumber(L, -1));
        lua_pop(L, 1);
    };
    if (field("color")) {
        light.color = checkColor(L, lua_gettop(L));
        lua_pop(L, 1);
    }
    number("intensity", light.intensity);
    number("range", light.radius);
    number("radius", light.radius);
    number("volumetric", light.volumetric);
    number("sourceRadius", light.sourceRadius);
    number("softness", light.spotSoftness);
    if (field("type")) {
        const std::string type = luaL_checkstring(L, -1);
        lua_pop(L, 1);
        if (type == "point") light.spotAngle = 0.0f;
        else if (type == "spot") {
            if (light.spotAngle <= 0.0f) light.spotAngle = 45.0f;
        } else luaL_error(L, "light type must be \"point\" or \"spot\" (got \"%s\")", type.c_str());
    }
    if (field("angle")) {
        light.spotAngle = std::clamp(static_cast<float>(luaL_checknumber(L, -1)), 0.0f, 179.0f);
        lua_pop(L, 1);
    }
    if (field("direction")) {
        light.direction = checkVec3(L, lua_gettop(L));
        lua_pop(L, 1);
    }
    if (field("offset")) {
        light.offset = checkVec3(L, lua_gettop(L));
        lua_pop(L, 1);
    }
    if (field("shadows")) {
        light.castShadows = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
    }
    if (field("enabled")) {
        light.enabled = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
    }
    light.intensity = std::max(light.intensity, 0.0f);
    light.radius = std::max(light.radius, 0.0f);
}

// entity:addLight{color, intensity, range, type = "point" | "spot", angle, direction, ...}:
// adds (or replaces) a light. Shadows are off unless shadows = true.
int l_entityAddLight(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    PointLightComponent light;
    light.castShadows = false;
    if (!lua_isnoneornil(L, 2)) readLight(L, 2, light);
    state(L).world.add<PointLightComponent>(e, light);
    return 0;
}

// entity:setLight{...}: changes the given keys of the entity's light. False if it has none.
int l_entitySetLight(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    PointLightComponent* light = state(L).world.tryGet<PointLightComponent>(e);
    if (light) readLight(L, 2, *light);
    lua_pushboolean(L, light != nullptr);
    return 1;
}

int l_entityRemoveLight(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    World& world = state(L).world;
    const bool had = world.has<PointLightComponent>(e);
    if (had) world.registry().remove<PointLightComponent>(e);
    lua_pushboolean(L, had);
    return 1;
}

// entity:light() -> {color, intensity, range, type, angle, enabled} or nil.
int l_entityLight(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const PointLightComponent* light = state(L).world.tryGet<PointLightComponent>(e);
    if (!light) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 6);
    pushVec3(L, light->color);
    lua_rawsetfield(L, -2, "color");
    lua_pushnumber(L, light->intensity);
    lua_rawsetfield(L, -2, "intensity");
    lua_pushnumber(L, light->radius);
    lua_rawsetfield(L, -2, "range");
    lua_pushstring(L, light->spotAngle > 0.0f ? "spot" : "point");
    lua_rawsetfield(L, -2, "type");
    lua_pushnumber(L, light->spotAngle);
    lua_rawsetfield(L, -2, "angle");
    lua_pushboolean(L, light->enabled);
    lua_rawsetfield(L, -2, "enabled");
    return 1;
}

// entity:setEmissive(color, intensity = 1): the glow of its mesh (HDR: flames 4-20).
// False if the entity has no MeshRenderer.
int l_entitySetEmissive(lua_State* L) {
    const Entity e = checkEntity(L, 1);
    const vec3 color = checkColor(L, 2);
    const float intensity = static_cast<float>(luaL_optnumber(L, 3, 1.0));
    MeshRenderer* mr = state(L).world.tryGet<MeshRenderer>(e);
    if (mr) {
        mr->material.emissive = color;
        mr->material.emissiveIntensity = std::max(intensity, 0.0f);
    }
    lua_pushboolean(L, mr != nullptr);
    return 1;
}

// --- env: the scene's environment (sky, ambient, fog, sun, exposure) --------------------

Environment& checkEnv(lua_State* L) {
    Impl& s = state(L);
    if (!s.env) luaL_error(L, "env: no environment (the script engine is not part of a Scene)");
    return *s.env;
}

enum class EnvKind { Color, Vector, Number, Bool };
struct EnvField {
    const char* name;
    EnvKind kind;
    void* (*at)(Environment&);
};
#define SD_ENV(name, kind, member) {name, EnvKind::kind, +[](Environment& e) -> void* { return &e.member; }}
const EnvField kEnvFields[] = {
    SD_ENV("clearColor", Color, clearColor),
    SD_ENV("ambient", Color, ambient),
    SD_ENV("ambientIntensity", Number, ambientIntensity),
    SD_ENV("fog", Bool, fog),
    SD_ENV("fogColor", Color, fogColor),
    SD_ENV("fogStart", Number, fogStart),
    SD_ENV("fogEnd", Number, fogEnd),
    SD_ENV("fogDensity", Number, fogDensity),
    SD_ENV("fogAnisotropy", Number, fogAnisotropy),
    SD_ENV("fogHeight", Number, fogHeight),
    SD_ENV("fogHeightFalloff", Number, fogHeightFalloff),
    SD_ENV("fogNoise", Number, fogNoise),
    SD_ENV("fogWind", Vector, fogWind),
    SD_ENV("fogLightScattering", Number, fogLightScattering),
    SD_ENV("sun", Bool, sun),
    SD_ENV("sunDirection", Vector, sunDirection),
    SD_ENV("sunColor", Color, sunColor),
    SD_ENV("sunIntensity", Number, sunIntensity),
    SD_ENV("sunShadows", Bool, sunShadows),
    SD_ENV("sunVolumetric", Number, sunVolumetric),
    SD_ENV("sky", Bool, sky),
    SD_ENV("skyIntensity", Number, skyIntensity),
    SD_ENV("skyHaze", Number, skyHaze),
    SD_ENV("groundColor", Color, groundColor),
    SD_ENV("reflectionIntensity", Number, reflectionIntensity),
    SD_ENV("bounceLight", Number, bounceLight),
    SD_ENV("whitest", Number, whitest),
    // Environment::post
    SD_ENV("exposure", Number, post.exposure),
    SD_ENV("autoExposure", Bool, post.autoExposure),
    SD_ENV("bloomIntensity", Number, post.bloomIntensity),
    SD_ENV("contrast", Number, post.contrast),
    SD_ENV("saturation", Number, post.saturation),
    SD_ENV("temperature", Number, post.temperature),
    SD_ENV("tint", Number, post.tint),
    SD_ENV("vignette", Number, post.vignette),
    SD_ENV("filmGrain", Number, post.filmGrain),
};
#undef SD_ENV

const EnvField* findEnvField(const char* name) {
    for (const EnvField& f : kEnvFields)
        if (std::strcmp(f.name, name) == 0) return &f;
    return nullptr;
}

void pushEnvField(lua_State* L, Environment& env, const EnvField& f) {
    void* p = f.at(env);
    switch (f.kind) {
    case EnvKind::Color:
    case EnvKind::Vector: pushVec3(L, *static_cast<vec3*>(p)); break;
    case EnvKind::Number: lua_pushnumber(L, *static_cast<float*>(p)); break;
    case EnvKind::Bool: lua_pushboolean(L, *static_cast<bool*>(p)); break;
    }
}

// env.get() -> {clearColor = vec3, fog = bool, fogStart = number, ...}; env.get(name) -> that value.
int l_envGet(lua_State* L) {
    Environment& env = checkEnv(L);
    if (!lua_isnoneornil(L, 1)) {
        const char* name = luaL_checkstring(L, 1);
        const EnvField* f = findEnvField(name);
        if (!f) luaL_error(L, "env.get: unknown setting '%s'", name);
        pushEnvField(L, env, *f);
        return 1;
    }
    lua_createtable(L, 0, static_cast<int>(std::size(kEnvFields)));
    for (const EnvField& f : kEnvFields) {
        pushEnvField(L, env, f);
        lua_rawsetfield(L, -2, f.name);
    }
    return 1;
}

// env.set{fogColor = "#203040", fogEnd = 40, exposure = 0.5, ...}: changes the given
// settings (from the next frame). Colours as for lights; unknown names are an error and
// nothing changes.
int l_envSet(lua_State* L) {
    Environment& env = checkEnv(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    Environment next = env;
    lua_pushnil(L);
    while (lua_next(L, 1) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) luaL_error(L, "env.set: keys must be setting names");
        const char* name = lua_tostring(L, -2);
        const EnvField* f = findEnvField(name);
        if (!f) luaL_error(L, "env.set: unknown setting '%s'", name);
        void* p = f->at(next);
        const int v = lua_gettop(L);
        switch (f->kind) {
        case EnvKind::Color: *static_cast<vec3*>(p) = checkColor(L, v); break;
        case EnvKind::Vector: *static_cast<vec3*>(p) = checkVec3(L, v); break;
        case EnvKind::Number: {
            const double x = luaL_checknumber(L, v);
            if (!std::isfinite(x)) luaL_error(L, "env.set: '%s' must be a finite number", name);
            *static_cast<float*>(p) = static_cast<float>(x);
            break;
        }
        case EnvKind::Bool:
            luaL_checktype(L, v, LUA_TBOOLEAN);
            *static_cast<bool*>(p) = lua_toboolean(L, v) != 0;
            break;
        }
        lua_pop(L, 1);
    }
    env = next;
    return 0;
}

// --- app, script ------------------------------------------------------------------------

// app.quit(exitCode = 0): closes the app at the end of the frame (scripts get onQuit
// first); Application::run returns exitCode.
int l_appQuit(lua_State* L) {
    Impl& s = state(L);
    const double requested = luaL_optnumber(L, 1, 0.0);
    if (!std::isfinite(requested)) luaL_error(L, "app.quit: the exit code must be a finite number");
    const int code = static_cast<int>(std::clamp(requested, -2147483648.0, 2147483647.0));
    s.quitRequest = code;
    if (s.quitHandler) s.quitHandler(code);
    return 0;
}

constexpr double kMaxScriptBudget = 10.0;

// script.setBudget(seconds): the longest one call into the calling script's file may run
// (0.001 .. 10 s; the engine default is 0.1 s). Applies to the call running now too.
// Called from a hook (or from a required file's function that a hook calls) it sets the
// budget of the entity script whose hook is running; at the top level of an entity
// script, that script's. Not at the top level of a required file: that code runs once,
// for whichever script happens to require the file first.
int l_scriptSetBudget(lua_State* L) {
    Impl& s = state(L);
    const double requested = luaL_checknumber(L, 1);
    if (std::isnan(requested)) luaL_error(L, "script.setBudget: the budget is NaN");
    const double seconds = std::clamp(requested, 0.001, kMaxScriptBudget);
    const std::string file = callingFile(L);
    if (auto r = s.required.find(file); r != s.required.end() && r->second->loading)
        luaL_error(L, "script.setBudget: not at the top level of a required file ('%s'); call it in start()",
                   file.c_str());
    Module* m = s.current ? s.current->module : nullptr;
    if (!m) {
        auto it = s.modules.find(file);
        if (it != s.modules.end()) m = it->second.get();
    }
    if (!m) luaL_error(L, "script.setBudget: call it from a script attached to an entity");
    m->budget = seconds;
    if (s.callDepth > 0) {
        s.activeBudget = seconds;
        s.deadline = s.callStart + seconds;
    }
    return 0;
}

// script.budget() -> the budget of the call running now, in seconds (0 = none).
int l_scriptBudget(lua_State* L) {
    Impl& s = state(L);
    lua_pushnumber(L, s.callDepth > 0 ? s.activeBudget : s.budget);
    return 1;
}

// --- Wall clock ---------------------------------------------------------------------------

// time.setWallClockOffset(seconds): moves os.time / time.wallClock / save timestamps
// (tests of offline progress). Process-wide; put back to 0 when this script engine goes.
int l_timeSetWallClockOffset(lua_State* L) {
    const double seconds = luaL_checknumber(L, 1);
    if (!std::isfinite(seconds)) luaL_error(L, "time.setWallClockOffset: the offset must be a finite number");
    state(L).movedWallClock = true;
    setWallClockOffset(seconds);
    return 0;
}

int l_timeWallClockOffset(lua_State* L) {
    lua_pushnumber(L, wallClockOffset());
    return 1;
}

int l_timeWallClock(lua_State* L) {
    lua_pushnumber(L, wallClockPrecise());
    return 1;
}

// os.time() reads the engine's wall clock (so tests can offset it); os.time(table) and
// os.date(fmt, t) are Luau's own, os.date(fmt) formats the engine's now.
int l_osTime(lua_State* L) {
    if (lua_isnoneornil(L, 1)) {
        lua_pushnumber(L, static_cast<double>(wallClockSeconds()));
        return 1;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 1);
    return 1;
}

int l_osDate(lua_State* L) {
    const int n = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    if (n >= 1) lua_pushvalue(L, 1); // format
    else lua_pushnil(L);
    if (n >= 2 && !lua_isnil(L, 2)) lua_pushvalue(L, 2);
    else lua_pushnumber(L, static_cast<double>(wallClockSeconds()));
    lua_call(L, 2, 1);
    return 1;
}

void overrideOsClock(lua_State* L) {
    lua_getglobal(L, "os");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_getfield(L, -1, "time");
    lua_pushcclosure(L, l_osTime, "time", 1);
    lua_setfield(L, -2, "time");
    lua_getfield(L, -1, "date");
    lua_pushcclosure(L, l_osDate, "date", 1);
    lua_setfield(L, -2, "date");
    lua_pop(L, 1);
}
