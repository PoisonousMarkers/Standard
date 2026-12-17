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

// require(path) -> the value the file returns ("scripts/econ.luau"; ".luau" may be left out).
int l_require(lua_State* L) {
    std::string path = checkAssetPath(L, 1, "require");
    auto endsWith = [&](const char* ext) {
        const size_t n = std::strlen(ext);
        return path.size() >= n && path.compare(path.size() - n, n, ext) == 0;
    };
    if (!endsWith(".luau") && !endsWith(".lua")) path += ".luau";
    std::string requirer;
    lua_Debug ar;
    if (lua_getinfo(L, 1, "s", &ar) && ar.source && ar.source[0] == '=') requirer = ar.source + 1;
    state(L).require(L, path, requirer);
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

// --- app, script ------------------------------------------------------------------------

// app.quit(exitCode = 0): closes the app at the end of the frame (scripts get onQuit
// first); Application::run returns exitCode.
int l_appQuit(lua_State* L) {
    Impl& s = state(L);
    const int code = static_cast<int>(luaL_optnumber(L, 1, 0.0));
    s.quitRequest = code;
    if (s.quitHandler) s.quitHandler(code);
    return 0;
}

constexpr double kMaxScriptBudget = 10.0;

// script.setBudget(seconds): the longest one call into the calling script's file may run
// (0.001 .. 10 s; the engine default is 0.1 s). Applies to the call running now too.
int l_scriptSetBudget(lua_State* L) {
    Impl& s = state(L);
    const double seconds = std::clamp(luaL_checknumber(L, 1), 0.001, kMaxScriptBudget);
    Module* m = s.current ? s.current->module : nullptr;
    if (!m) {
        lua_Debug ar;
        if (lua_getinfo(L, 1, "s", &ar) && ar.source && ar.source[0] == '=') {
            auto it = s.modules.find(ar.source + 1);
            if (it != s.modules.end()) m = it->second.get();
        }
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

int l_timeSetWallClockOffset(lua_State* L) {
    setWallClockOffset(luaL_checknumber(L, 1));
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
    lua_pushvalue(L, 1); // format (or nil)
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
