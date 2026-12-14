#include "Builder.h"
#include <algorithm>
#include <cmath>

using namespace sd;

namespace shift {

namespace {

vec3 rgb(unsigned hex) { return color::hex(hex); }

// A room colour as a gentle tint on the PBR art: keep its hue, not its darkness.
vec4 hueTint(unsigned hex, float amount = 0.5f) {
    vec3 c = rgb(hex);
    float m = std::max({c.r, c.g, c.b, 1e-3f});
    return vec4(glm::mix(vec3(1.0f), c / m, amount), 1.0f);
}

// Widths of the pieces that tile a run of `len` metres (2 m modules, stretched a little).
std::vector<float> kitSpans(float len) {
    int n = std::max(1, static_cast<int>(std::lround(len / 2.0f)));
    float s = len / (2.0f * static_cast<float>(n));
    if (s >= 0.85f && s <= 1.15f) return std::vector<float>(static_cast<size_t>(n), len / static_cast<float>(n));
    int whole = static_cast<int>(std::floor(len / 2.0f));
    std::vector<float> out(static_cast<size_t>(whole), 2.0f);
    out.push_back(len - 2.0f * static_cast<float>(whole));
    return out;
}

// Yaw rounded to a quarter turn swaps a box's X and Z (colliders are axis-aligned).
vec3 turnedSize(vec3 size, float yawDeg) {
    int q = static_cast<int>(std::lround(yawDeg / 90.0f));
    q = ((q % 4) + 4) % 4;
    return (q % 2) ? vec3(size.z, size.y, size.x) : size;
}

class HouseBuilder {
public:
    HouseBuilder(World& world, const Plan& plan, const BuildOptions& opt) : w(world), plan(plan), opt(opt) {}

    BuiltHouse build() {
        std::set<std::string> reachNow = reachable(plan), reachLate = reachable(plan.afterLamp());
        for (const RoomDef& r : rooms()) {
            if (r.outdoor) buildPorch();
            else buildRoom(r, reachNow.count(r.id) || reachLate.count(r.id));
        }
        for (const EdgeDef& e : edges()) buildEdge(e);
        buildOuterWalls();
        buildLamp();
        for (const Prop& p : plan.props) buildProp(p);
        for (const Note& n : plan.notes) buildNote(n);
        buildKeeper();
        buildTriggers();
        return std::move(house);
    }

private:
    World& w;
    const Plan& plan;
    const BuildOptions& opt;
    BuiltHouse house;

    Material mat(unsigned hex) { return Material{color::hex(hex, 1.0f)}; }
    Material glow(vec3 c, float strength, float intensity) {
        Material m{vec4(c, 1.0f), c * strength};
        m.emissiveIntensity = intensity;
        m.castShadows = false;
        return m;
    }

    Entity block(vec3 center, vec3 size, const Material& m, const std::string& name = "Block") {
        Entity e = w.create(Transform{center, quat(1, 0, 0, 0), size}, name);
        if (opt.visuals() && opt.cube) w.add<MeshRenderer>(e, opt.cube, m);
        return e;
    }
    Entity collider(vec3 center, vec3 size, u32 layer, const std::string& name) {
        Entity e = w.create(Transform{center}, name);
        w.add<Collider>(e, Collider::box(size * 0.5f, layer));
        return e;
    }
    Entity piece(const std::string& model, vec3 pos, float yaw, vec3 scale, vec4 tint = vec4(1.0f)) {
        if (!opt.visuals()) return kNullEntity;
        ModelRef m = opt.loadModel(model);
        if (!m) return kNullEntity;
        Entity e = w.create(Transform{pos, glm::angleAxis(yaw, math::kUp), scale}, model);
        w.add<ModelRenderer>(e, ModelRenderer{m, tint});
        ++house.pieces;
        return e;
    }

    // ----- walls -----------------------------------------------------------------------

    struct Kit {
        std::string model;
        vec4 tint{1.0f};
        unsigned color = 0x3A342C;
    };
    Kit kitFor(const RoomDef& r) { return {r.kit && *r.kit ? r.kit : "wall_plank", hueTint(r.wall), r.wall}; }

    // Pieces for a rectangle of wall (along X at z = plane, or along Z at x = plane), a..b, ya..yb.
    void kitRun(const Kit& k, bool alongX, float plane, float a, float b, float ya, float yb, std::vector<Entity>* out = nullptr) {
        float len = b - a;
        if (len < 0.01f || yb - ya < 0.01f || !opt.visuals()) return;
        auto at = [&](float s, float y) { return alongX ? vec3(s, y, plane) : vec3(plane, y, s); };
        auto keep = [&](Entity e) {
            if (out && e != kNullEntity) out->push_back(e);
        };
        if (len < 0.6f || !opt.loadModel(k.model)) {
            float d = kWallT;
            keep(block(at((a + b) * 0.5f, (ya + yb) * 0.5f), alongX ? vec3(len, yb - ya, d) : vec3(d, yb - ya, len), mat(k.color)));
            return;
        }
        float yaw = alongX ? 0.0f : math::kPi * 0.5f;
        float s = a;
        for (float wdt : kitSpans(len)) {
            keep(piece(k.model, at(s + wdt * 0.5f, ya), yaw, {wdt * 0.5f, (yb - ya) / kWallH, 1.0f}, k.tint));
            s += wdt;
        }
    }
    // A slim box inside the pieces that throws the wall's shadow (the pieces cast none).
    Entity caster(bool alongX, float plane, float a, float b, float ya, float yb) {
        if (!opt.visuals() || b - a < 0.01f) return kNullEntity;
        vec3 c = alongX ? vec3((a + b) * 0.5f, (ya + yb) * 0.5f, plane) : vec3(plane, (ya + yb) * 0.5f, (a + b) * 0.5f);
        return block(c, alongX ? vec3(b - a, yb - ya, 0.12f) : vec3(0.12f, yb - ya, b - a), mat(0x101010), "Caster");
    }
    void wallPart(const Kit& k, bool alongX, float plane, float a, float b, float ya, float yb) {
        if (b - a < 0.01f) return;
        vec3 c = alongX ? vec3((a + b) * 0.5f, (ya + yb) * 0.5f, plane) : vec3(plane, (ya + yb) * 0.5f, (a + b) * 0.5f);
        collider(c, alongX ? vec3(b - a, yb - ya, kWallT) : vec3(kWallT, yb - ya, b - a), kLayerWall, "Wall");
        kitRun(k, alongX, plane, a, b, ya, yb);
        caster(alongX, plane, a + 0.05f, b - 0.05f, ya - 0.1f, yb + 0.1f);
    }
    // A full wall, no doorway.
    void wall(const Kit& k, bool alongX, float plane, float a, float b) { wallPart(k, alongX, plane, a, b, 0.0f, kWallH); }

    void buildEdge(const EdgeDef& e) {
        const RoomDef* ra = findRoom(e.a);
        const RoomDef* rb = findRoom(e.b);
        Kit k = kitFor(ra->outdoor ? *rb : *ra);
        float plane = e.alongX ? e.mid.z : e.mid.x;
        float c = e.alongX ? e.mid.x : e.mid.z;
        float a = c - kCell * 0.5f, b = c + kCell * 0.5f, g0 = c - kDoorW * 0.5f, g1 = c + kDoorW * 0.5f;
        wallPart(k, e.alongX, plane, a, g0, 0.0f, kWallH);
        wallPart(k, e.alongX, plane, g1, b, 0.0f, kWallH);
        wallPart(k, e.alongX, plane, g0, g1, kDoorH, kWallH);

        DoorParts d;
        vec3 gapCenter = e.alongX ? vec3(c, kDoorH * 0.5f, plane) : vec3(plane, kDoorH * 0.5f, c);
        d.solid = collider(gapCenter, e.alongX ? vec3(kDoorW, kDoorH, kWallT) : vec3(kWallT, kDoorH, kDoorW), kLayerWall, "door_" + e.id);
        kitRun(k, e.alongX, plane, g0, g1, 0.0f, kDoorH, &d.panel);
        if (Entity cs = caster(e.alongX, plane, g0 - 0.05f, g1 + 0.05f, -0.1f, kDoorH + 0.05f); cs != kNullEntity) d.panel.push_back(cs);
        d.frame = piece("door_frame", e.alongX ? vec3(c, 0, plane) : vec3(plane, 0, c), e.alongX ? 0.0f : math::kPi * 0.5f,
                        {kDoorW / 1.2f, 1.0f, 1.0f});
        house.doors[e.id] = d;
        setDoor(w, house, e.id, plan.doorOpen(e.id));
    }

    void buildOuterWalls() {
        for (const RoomDef& r : rooms()) {
            if (r.outdoor) continue;
            Kit k = kitFor(r);
            vec3 c = roomCenter(r);
            float h = kCell * 0.5f;
            if (r.row == 0) wall(k, true, c.z - h, c.x - h, c.x + h);
            if (r.row == 2 && std::string(r.id) != "hall") wall(k, true, c.z + h, c.x - h, c.x + h);
            if (r.col == 0) wall(k, false, c.x - h, c.z - h, c.z + h);
            if (r.col == 2) wall(k, false, c.x + h, c.z - h, c.z + h);
        }
    }

    // ----- rooms -----------------------------------------------------------------------

    bool grid(const std::string& model, vec3 c, float y, vec4 tint) {
        if (!opt.visuals() || !opt.loadModel(model)) return false;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                piece(model, {c.x - 2.0f + 2.0f * i, y, c.z - 2.0f + 2.0f * j}, ((i * 7 + j * 3) % 2) ? math::kPi : 0.0f,
                      {1.0f, 1.0f, 1.0f}, tint);
        return true;
    }

    void buildRoom(const RoomDef& r, bool reachableEver) {
        vec3 c = roomCenter(r);
        if (opt.visuals()) {
            if (grid("floor_boards", c, 0.0f, hueTint(r.floor))) block({c.x, -0.07f, c.z}, {kCell, 0.06f, kCell}, mat(r.floor));
            else block({c.x, -0.05f, c.z}, {kCell, 0.1f, kCell}, mat(r.floor));
            if (grid("ceiling_boards", c, kWallH - 0.12f, hueTint(r.wall))) block({c.x, kWallH + 0.06f, c.z}, {kCell, 0.06f, kCell}, mat(0x1A1714));
            else block({c.x, kWallH + 0.05f, c.z}, {kCell, 0.1f, kCell}, mat(0x1A1714));
        }
        // The room's light: a lantern on a hook under the ceiling.
        Mood m = plan.mood(r.id);
        vec3 lp = c + vec3(0.0f, 2.45f, 0.0f);
        if (r.id != std::string("lamp")) {
            piece("lantern", lp + vec3(0, -0.12f, 0), 0.0f, vec3(1.6f));
            if (opt.visuals()) block(lp + vec3(0, 0.3f, 0), {0.02f, 0.5f, 0.02f}, mat(0x151515)); // the hook
        }
        Entity light = w.create(Transform{lp}, std::string("light_") + r.id);
        PointLightComponent pl{m.color, 1.0f, 9.0f};
        pl.castShadows = true;
        pl.volumetric = 0.6f;
        w.add<PointLightComponent>(light, pl);
        w.add<LightFlicker>(light, LightFlicker{1.0f, m.flicker, 2.5f, static_cast<float>(r.col * 3 + r.row) * 1.7f});
        house.roomLights[r.id] = light;
        setRoomLight(w, house, r.id, m, reachableEver);

        Entity area = w.create(Transform{c + vec3(0, 1.5f, 0)}, std::string("area_") + r.id);
        Area a;
        a.id = r.id;
        a.size = vec3(kCell, 4.0f, kCell);
        a.ambient = m.color * (0.02f * m.intensity);
        a.fogColor = m.color * (0.025f * m.intensity);
        a.fogStart = 3.0f;
        a.fogEnd = 22.0f;
        a.blendSeconds = 1.0f;
        w.add<Area>(area, a);
    }

    void buildPorch() {
        if (opt.visuals()) {
            block({0, -0.6f, 40.0f}, {120.0f, 0.2f, 74.0f}, mat(0x1E2024));
            bool tiles = static_cast<bool>(opt.loadModel("causeway"));
            if (tiles) {
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j) piece("causeway", {-2.0f + 2.0f * i, 0.003f * (i % 2), 4.0f + 2.0f * j}, 0.0f, vec3(1.0f));
                for (int j = 0; j < 16; ++j) piece("causeway", {0.0f, 0.0f, 10.0f + 2.0f * j}, 0.0f, vec3(1.0f));
            } else {
                block({0, -0.1f, 6.0f}, {6.0f, 0.2f, 6.0f}, mat(0x2A2B2E));
                block({0, -0.1f, 25.0f}, {2.0f, 0.2f, 32.0f}, mat(0x33353A));
            }
            block({0, kWallH + 0.1f, 3.6f}, {19.0f, 0.2f, 1.2f}, mat(0x24221F)); // eave
            vec3 post{-1.7f, 0.0f, 8.3f};
            bool art = piece("post_lamp", post, 0.0f, vec3(1.0f)) != kNullEntity;
            Entity flame = block(post + vec3(0, art ? 2.55f : 2.5f, 0), vec3(0.12f), glow(rgb(0xFFC47A), 1.4f, 12.0f));
            if (opt.sphere) w.get<MeshRenderer>(flame).mesh = opt.sphere;
        }
        collider({-1.7f, 1.2f, 8.3f}, {0.2f, 2.4f, 0.2f}, kLayerDefault, "post");
        Mood m = plan.mood("porch");
        Entity light = w.create(Transform{{-1.7f, 2.55f, 8.3f}}, "light_porch");
        PointLightComponent pl{m.color, 1.0f, 9.0f};
        pl.volumetric = 1.0f;
        w.add<PointLightComponent>(light, pl);
        w.add<LightFlicker>(light, LightFlicker{1.0f, m.flicker, 0.7f, 0.0f});
        house.roomLights["porch"] = light;
        setRoomLight(w, house, "porch", m, true);

        // Rails: the porch edges and both sides of the causeway.
        collider({-3.1f, 1.0f, 6.0f}, {0.2f, 2.0f, 6.0f}, kLayerDefault, "rail");
        collider({3.1f, 1.0f, 6.0f}, {0.2f, 2.0f, 6.0f}, kLayerDefault, "rail");
        collider({-2.05f, 1.0f, 9.1f}, {2.1f, 2.0f, 0.2f}, kLayerDefault, "rail");
        collider({2.05f, 1.0f, 9.1f}, {2.1f, 2.0f, 0.2f}, kLayerDefault, "rail");
        collider({-1.1f, 1.0f, 25.0f}, {0.2f, 2.0f, 32.0f}, kLayerDefault, "rail");
        collider({1.1f, 1.0f, 25.0f}, {0.2f, 2.0f, 32.0f}, kLayerDefault, "rail");
        collider({0.0f, 1.0f, 41.1f}, {2.4f, 2.0f, 0.2f}, kLayerDefault, "rail");

        Entity area = w.create(Transform{{0, 1.5f, 31.0f}}, "area_porch");
        Area a;
        a.id = "porch";
        a.size = vec3(80.0f, 6.0f, 56.0f);
        a.ambient = rgb(0x1C1F26);
        a.fogColor = rgb(0x3A3F4A);
        a.fogStart = 2.0f;
        a.fogEnd = 16.0f;
        a.ambience = "amb_wind";
        w.add<Area>(area, a);
    }

    // ----- things --------------------------------------------------------------------------

    Entity interactable(const std::string& id, vec3 center, vec3 size, const std::string& look, const std::string& prompt,
                        const char* rules = nullptr) {
        Entity e = w.create(Transform{center}, id);
        w.add<Collider>(e, Collider::box(size * 0.5f, kLayerInteractable));
        Interactable it;
        it.id = id;
        it.look = look;
        it.prompt = prompt;
        if (rules) {
            Json list = Json::parse(rules, nullptr, false);
            for (const Json& j : list) {
                UseRule r;
                fromJson(j, r);
                it.rules.push_back(std::move(r));
            }
        }
        w.add<Interactable>(e, std::move(it));
        return e;
    }
    // A model under an interactable (so Hide on the interactable hides it too).
    void attachModel(Entity parent, const std::string& model, vec3 localPos, float yaw, vec3 fallbackSize, unsigned fallback) {
        if (!opt.visuals()) return;
        Entity e = kNullEntity;
        if (ModelRef m = opt.loadModel(model)) {
            e = w.create(Transform{localPos, glm::angleAxis(yaw, math::kUp)}, model);
            w.add<ModelRenderer>(e, ModelRenderer{m});
        } else {
            e = w.create(Transform{localPos + vec3(0, fallbackSize.y * 0.5f, 0), glm::angleAxis(yaw, math::kUp), fallbackSize}, model);
            w.add<MeshRenderer>(e, opt.cube, mat(fallback));
        }
        w.setParent(e, parent, false);
    }

    void buildProp(const Prop& p) {
        const PropKind* k = findKind(p.kind);
        if (!k || !findRoom(p.room) || !validSpot(p.spot)) return;
        vec3 pos = spotPos(p.room, p.spot);
        vec3 size = turnedSize(k->size, p.yaw);
        vec3 click = vec3(std::max(size.x, 0.3f), std::max(size.y, 0.4f), std::max(size.z, 0.3f));
        std::string look = p.look.empty() ? k->look : p.look;
        Entity e = kNullEntity;
        if (p.kind == "oil_can") {
            // Pick it up: the can goes to your hand, selected, ready for the Lamp.
            std::string rules = R"([{"items":[],"actions":[
                {"type":"Give","target":"can_full"},
                {"type":"Sound","target":"take"},
                {"type":"Hide","target":")" + p.id + R"("},
                {"type":"Disable","target":")" + p.id + R"("},
                {"type":"Hook","target":"took","text":"can_full"}]}])";
            e = interactable(p.id, pos + vec3(0, click.y * 0.5f, 0), click + vec3(0.2f, 0.2f, 0.2f), look, "Oil can", rules.c_str());
        } else {
            e = interactable(p.id, pos + vec3(0, click.y * 0.5f, 0), click, look, "");
        }
        attachModel(e, k->model, vec3(0, -click.y * 0.5f, 0), math::radians(p.yaw), k->size, 0x5A4E40);
        if (k->solid) collider(pos + vec3(0, size.y * 0.5f, 0), size, kLayerDefault, p.id + "_solid");
    }

    void buildNote(const Note& n) {
        if (!findRoom(n.room) || !validSpot(n.spot)) return;
        float y = 0.01f;
        for (const Prop& p : plan.props)
            if (p.room == n.room && p.spot == n.spot)
                if (const PropKind* k = findKind(p.kind)) y = std::max(y, k->size.y + 0.01f);
        vec3 pos = spotPos(n.room, n.spot) + vec3(0.15f, y, 0.1f);
        std::string rules = R"([{"items":[],"actions":[{"type":"Sound","target":"page"},{"type":"Hook","target":"read","text":")" + n.id + R"("}]}])";
        Entity e = interactable(n.id, pos + vec3(0, 0.15f, 0), {0.5f, 0.3f, 0.5f}, "", "Note", rules.c_str());
        if (opt.visuals()) {
            Entity paper = block(pos + vec3(0, 0.004f, 0), {0.3f, 0.008f, 0.4f}, glow(rgb(0xD8D0B8), 0.06f, 1.0f), "paper");
            w.get<Transform>(paper).rotation = glm::angleAxis(0.3f, math::kUp);
            w.setParent(paper, e, true);
        }
    }

    void buildLamp() {
        const RoomDef* r = findRoom("lamp");
        vec3 c = roomCenter(*r);
        if (opt.visuals()) {
            if (piece("plinth", c, 0.0f, vec3(1.0f)) == kNullEntity) block(c + vec3(0, 0.5f, 0), {1.2f, 1.0f, 1.2f}, mat(0x3A3A3A));
            piece("lamp_cage", c + vec3(0, 1.0f, 0), 0.0f, vec3(0.8f));
            house.lampSphere = block(c + vec3(0, 1.85f, 0), vec3(0.6f), glow(rgb(0xFFD070), 0.25f, 2.0f), "lamp_sphere");
            if (opt.sphere) w.get<MeshRenderer>(house.lampSphere).mesh = opt.sphere;
        }
        collider(c + vec3(0, 1.4f, 0), {1.4f, 2.8f, 1.4f}, kLayerDefault, "lamp_solid");
        Mood m = plan.mood("lamp");
        house.lampLight = w.create(Transform{c + vec3(0, 1.85f, 0)}, "lamp_light");
        PointLightComponent pl{m.color, 1.0f, 12.0f};
        pl.castShadows = true;
        pl.volumetric = 1.4f;
        w.add<PointLightComponent>(house.lampLight, pl);
        w.add<LightFlicker>(house.lampLight, LightFlicker{0.5f * m.intensity, 0.35f, 0.6f, 0.0f});
        const char* rules = R"([
            {"items":["can_full"],"when":"!lamp_fed","actions":[
                {"type":"Sound","target":"pour"},
                {"type":"Take","target":"can_full"},
                {"type":"SetFlag","target":"lamp_fed","value":1},
                {"type":"Hook","target":"lampFed"}]},
            {"items":[],"when":"lamp_fed","actions":[{"type":"Look","text":"It drinks. You can hear it drink."}]}])";
        std::string look = plan.lampLook.empty() ? "Dry. It gutters. It wants oil." : plan.lampLook;
        Entity lamp = interactable(kLampId, c + vec3(0, 1.85f, 0), vec3(1.6f), look, "Lamp", rules);
        w.add<Collider>(lamp, Collider::sphere(0.8f, kLayerInteractable));
    }

    void buildKeeper() {
        house.keeperBody = w.create("keeper_body");
        if (opt.visuals()) {
            if (ModelRef m = opt.loadModel("wick")) w.add<ModelRenderer>(house.keeperBody, ModelRenderer{m});
        }
        w.add<NoInterpolation>(house.keeperBody);
        house.keeperSolid = collider(vec3(0), {0.5f, 1.8f, 0.5f}, kLayerDefault, "keeper_solid");
        house.keeperClick = w.create(kKeeperId);
        w.add<Collider>(house.keeperClick, Collider::sphere(0.5f, kLayerInteractable));
        w.add<NpcSpawn>(house.keeperClick, NpcSpawn{kKeeperId});
        house.keeperLight = w.create("keeper_light");
        PointLightComponent pl{rgb(0xFFE0B0), 0.5f, 2.5f};
        pl.castShadows = false;
        pl.volumetric = 0.5f;
        w.add<PointLightComponent>(house.keeperLight, pl);
        placeKeeper(w, house, plan.keeper);
    }

    void buildTriggers() {
        Entity start = w.create(Transform{house.start}, "Player Start");
        w.add<PlayerStart>(start, PlayerStart{0.0f, -2.0f});
        auto trigger = [&](const std::string& name, const std::string& when, bool once, const char* actions) {
            Entity e = w.create(Transform{{0.0f, 1.0f, kExitZ + 6.0f}}, name);
            Trigger t;
            t.size = vec3(6.0f, 4.0f, 12.0f);
            t.when = when;
            t.once = once;
            fromJson(Json::parse(actions), t.actions);
            w.add<Trigger>(e, std::move(t));
        };
        trigger("trigger_exit", "lamp_fed", true, R"([{"type":"Hook","target":"endVisit"}])");
        trigger("trigger_turn_back", "!lamp_fed", false, R"([{"type":"Look","text":"Not yet. The Lamp first."},{"type":"Hook","target":"turnBack"}])");
    }
};

} // namespace

BuiltHouse buildHouse(World& world, const Plan& plan, const BuildOptions& options) {
    return HouseBuilder(world, plan, options).build();
}

void setDoor(World& world, BuiltHouse& house, const std::string& edge, bool open) {
    auto it = house.doors.find(edge);
    if (it == house.doors.end()) return;
    DoorParts& d = it->second;
    d.open = open;
    for (Entity e : d.panel) {
        if (auto* m = world.tryGet<ModelRenderer>(e)) m->visible = !open;
        if (auto* m = world.tryGet<MeshRenderer>(e)) m->visible = !open;
    }
    if (auto* c = world.tryGet<Collider>(d.solid)) c->enabled = !open;
    if (d.frame != kNullEntity)
        if (auto* m = world.tryGet<ModelRenderer>(d.frame)) m->visible = open;
}

float keeperYaw(const Keeper& k) {
    vec3 pos = spotPos(k.room, k.spot);
    const RoomDef* r = findRoom(k.room);
    vec3 c = r ? roomCenter(*r) : pos;
    vec3 d = c - pos;
    if (glm::length(d) < 0.1f) d = vec3(0, 0, 1);
    if (k.facing == "wall") d = -d;
    if (k.facing == "door") d = vec3(0, 0, 1);
    return std::atan2(-d.x, -d.z);
}

void placeKeeper(World& world, BuiltHouse& house, const Keeper& k) {
    bool on = k.present && findRoom(k.room) && validSpot(k.spot);
    vec3 pos = on ? spotPos(k.room, k.spot) : vec3(0, -50, 0);
    float yaw = keeperYaw(k);
    world.setTransformImmediate(house.keeperBody, Transform{pos, glm::angleAxis(yaw, math::kUp)});
    if (auto* m = world.tryGet<ModelRenderer>(house.keeperBody)) m->visible = on;
    world.get<Transform>(house.keeperSolid).position = pos + vec3(0, 0.9f, 0);
    world.get<Collider>(house.keeperSolid).enabled = on;
    world.get<Transform>(house.keeperClick).position = pos + vec3(0, 1.2f, 0);
    world.get<Collider>(house.keeperClick).enabled = on;
    world.get<Transform>(house.keeperLight).position = pos + vec3(0, 1.6f, 0) + glm::angleAxis(yaw, math::kUp) * vec3(0, 0, -0.6f);
    world.get<PointLightComponent>(house.keeperLight).enabled = on;
}

void setRoomLight(World& world, BuiltHouse& house, const std::string& room, const Mood& mood, bool on) {
    auto it = house.roomLights.find(room);
    if (it == house.roomLights.end()) return;
    auto& pl = world.get<PointLightComponent>(it->second);
    pl.enabled = on;
    pl.color = mood.color;
    auto& f = world.get<LightFlicker>(it->second);
    f.base = (room == "porch" ? 1.2f : 1.6f) * mood.intensity;
    f.flicker = mood.flicker;
    pl.intensity = f.base;
}

GameData makeGameData(const Plan& plan) {
    GameData d;
    d.items.push_back({"can_full", "Oil can (full)", "Heavy. It sloshes like something thicker than oil.", color::hex(0x7A7A70), vec3(0.0f), ""});
    d.items.push_back({"can_empty", "Oil can (empty)", "Empty. It still smells.", color::hex(0x5A5A50), vec3(0.0f), ""});
    NpcDef k;
    k.id = kKeeperId;
    k.name = "THE KEEPER";
    k.color = color::hex(0xD8C8A0);
    k.blip = "blip_wick";
    k.charsPerSecond = 38.0f;
    DialogueNode n;
    n.id = "keeper_v" + std::to_string(plan.visit);
    n.lines = plan.keeper.lines.empty() ? std::vector<std::string>{"..."} : plan.keeper.lines;
    n.actions.push_back(Action{ActionType::Hook, 0.0f, 0.0f, "talked", "", 0, 1.0f, vec3(0.0f), vec4(0.0f), {}});
    k.talk.push_back(n);
    d.npcs.push_back(k);
    return d;
}

} // namespace shift
