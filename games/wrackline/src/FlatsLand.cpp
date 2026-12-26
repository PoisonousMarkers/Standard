#include "FlatsLand.h"
#include "HudTide.h"
#include "TideGround.h"
#include "terrain/Terrain.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>

namespace wl {

namespace {
constexpr float kHalf = 0.5f * FlatsLand::kSize;
constexpr float kCell = FlatsLand::kSize / static_cast<float>(FlatsLand::kSamples - 1);
constexpr float kInside = 2.0f;        // m inside a site's bounds the terrain goes down
constexpr float kUnder = 4.0f;         // that far, below any trench
constexpr float kSkin = 0.05f;         // and that far in the strip before it, so that the two floors don't flicker
constexpr float kBankFrom = 7.5f;      // PLACEHOLDER: ground this high is the shore
constexpr u32 kLayerNavOnly = 1u << 8; // what machines go by: the boxes, and a coarser copy of the terrain

float smooth(float x) {
    x = math::saturate(x);
    return x * x * (3.0f - 2.0f * x);
}

// The boxes stand on this layer too, so that the navmesh takes them and leaves the fine terrain alone.
constexpr u32 kLayerSolid = kLayerWorld | kLayerNavOnly;

// The last tile is left to the caller: the end of a build looks at the world, which only one thread may.
void buildAllButLast(Navigation& nav, const NavMeshSettings& s) {
    const float tile = static_cast<float>(s.tileSize) * s.cellSize;
    const vec3 size = s.bounds.max - s.bounds.min;
    const int tiles = std::max(1, static_cast<int>(std::ceil(size.x / tile))) * std::max(1, static_cast<int>(std::ceil(size.z / tile)));
    for (int i = 0; i + 1 < tiles; ++i) nav.buildStep(0.0f);
}
} // namespace

// --- Reading --------------------------------------------------------------------------------

std::shared_ptr<const FlatsLand> FlatsLand::load(const std::string& keep, bool uplands) {
    const auto bytes = [](const std::string& file) {
        auto b = assets::readBytes(file);
        if (!b) SD_WARN("{} is not there: the tide test's ground instead", file);
        return b.value_or(std::vector<u8>{});
    };
    const std::string base = uplands ? "sites/uplands" : "sites/flats";
    auto land = std::make_shared<FlatsLand>(loadSites(uplands), bytes(base + ".height"), bytes(base + ".layers.png"), bytes(base + ".hard.png"));
    land->m_keep = keep;
    return land;
}

FlatsLand::FlatsLand(std::vector<SiteFile> sites, const std::vector<u8>& heights, const std::vector<u8>& layers, const std::vector<u8>& hard)
    : m_sites(std::move(sites)), m_data(std::make_shared<TerrainData>(kSamples, vec2(kSize), kRange)) {
    TerrainData& d = *m_data;
    const TerrainRect all = d.fullRect();
    std::vector<u16> raw(all.count());
    if (heights.size() == raw.size() * 2) {
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<u16>(heights[2 * i] | heights[2 * i + 1] << 8);
    } else {
        if (!heights.empty()) SD_WARN("sites/flats.height is not {} x {} numbers of 16 bits: the tide test's ground instead", kSamples, kSamples);
        for (size_t i = 0; i < raw.size(); ++i) {
            const float x = static_cast<float>(i % kSamples) * kCell - kHalf, z = static_cast<float>(i / kSamples) * kCell - kHalf;
            raw[i] = static_cast<u16>(std::lround(math::saturate((TideGround::height(x, z, kCreeksToday) - kDatum) / kRange) * 65535.0f));
        }
    }
    d.setRawHeights(all, raw);

    std::vector<u8> paint(all.count() * TerrainData::kMaxLayers, 0);
    const std::optional<Image> picture = layers.empty() ? std::nullopt : Image::decode(layers.data(), layers.size());
    const bool painted = picture && picture->width == kSamples && picture->height == kSamples;
    if (!layers.empty() && !painted) SD_WARN("sites/flats.layers.png is not {} x {}: the ground is painted by its height instead", kSamples, kSamples);
    for (size_t i = 0; i < all.count(); ++i) {
        u8* to = &paint[i * TerrainData::kMaxLayers];
        if (painted) std::memcpy(to, &picture->pixels[i * 4], 4);
        else to[1] = static_cast<u8>(255.0f * smooth((1.0f - (static_cast<float>(raw[i]) / 65535.0f * kRange + kDatum)) / 5.0f)), to[0] = static_cast<u8>(255 - to[1]); // sand above, silt below
    }
    d.setSplat(all, paint);
    m_uplands = site(kUplands) != nullptr;
    if (const SiteFile* open = site(key()); !open || !open->holdsPlaces) lower();
    if (const std::optional<Image> p = hard.empty() ? std::nullopt : Image::decode(hard.data(), hard.size()); p && p->width == kHardSamples && p->height == kHardSamples) {
        m_hard.resize(static_cast<size_t>(kHardSamples) * kHardSamples);
        for (size_t i = 0; i < m_hard.size(); ++i) m_hard[i] = p->pixels[i * 4] > 127;
    } else if (!hard.empty()) SD_WARN("sites/flats.hard.png is not {} x {}: only the roads are hard", kHardSamples, kHardSamples);

    const SiteFile *between = site(key()), *causeway = site("causeway");
    if (between && between->start) m_start = *between->start;
    else if (causeway && causeway->start) m_start = *causeway->start;
    else {
        // On the bank, in front of the Causeway, looking down to the sea.
        const vec3 p = mapPoint(450.0f, 34.0f);
        m_start = {{p.x, height(p.x, p.z), p.z}, math::kPi};
    }
}

void FlatsLand::lower() {
    TerrainData& d = *m_data;
    for (const SiteFile& s : m_sites) {
        if (!s.ownGround) continue;
        const TerrainRect r = d.rectFor(s.bounds.min + vec2(kHalf), s.bounds.max + vec2(kHalf)).clipped(d.fullRect());
        std::vector<float> h;
        d.getHeights(r, h);
        size_t i = 0;
        for (int iz = r.z0; iz < r.z1; ++iz)
            for (int ix = r.x0; ix < r.x1; ++ix, ++i) {
                const vec2 p(static_cast<float>(ix) * kCell - kHalf, static_cast<float>(iz) * kCell - kHalf);
                const float in = std::min({p.x - s.bounds.min.x, s.bounds.max.x - p.x, p.y - s.bounds.min.y, s.bounds.max.y - p.y});
                if (in >= kInside) h[i] = std::max(s.at.y - kUnder - kDatum, 0.0f);
                else if (in >= 0.0f) h[i] = std::min(h[i], s.at.y - kSkin - kDatum);
            }
        d.setHeights(r, h);
    }
}

// --- Asking ---------------------------------------------------------------------------------

const SiteFile* FlatsLand::site(const std::string& key) const {
    const auto s = std::find_if(m_sites.begin(), m_sites.end(), [&](const SiteFile& f) { return f.key == key; });
    return s == m_sites.end() ? nullptr : &*s;
}

std::vector<FlatsLand::Picture> FlatsLand::pictures(const std::string& list, std::string* why) const {
    std::vector<Picture> all, out;
    for (const SiteFile& s : m_sites)
        for (const SiteFile::Shot& p : s.shots) all.push_back({s.key + ":" + p.name, &p});
    for (size_t at = 0; at <= list.size();) {
        const size_t end = std::min(list.find(',', at), list.size());
        std::string name = list.substr(at, end - at);
        name.erase(0, name.find_first_not_of(' '));
        name.erase(name.find_last_not_of(' ') + 1);
        at = end + 1;
        const size_t before = out.size();
        for (const Picture& p : all)
            if (name == "all" || p.name == name || p.name.starts_with(name + ":")) out.push_back(p);
        if (out.size() > before) continue;
        if (why) {
            *why = "there is no picture \"" + name + "\", only: ";
            for (const Picture& p : all) *why += (&p == &all.front() ? "" : ", ") + p.name;
        }
        return {};
    }
    return out;
}

float FlatsLand::height(float x, float z) const {
    const float sand = m_data->surfaceHeight(x + kHalf, z + kHalf) + kDatum;
    for (const SiteFile& s : m_sites)
        if (const std::optional<float> own = s.ground(x, z)) return std::max(*own, sand);
    return sand;
}

bool FlatsLand::hard(float x, float z) const {
    if (m_hard.empty()) return m_data->layerWeight(3, x + kHalf, z + kHalf) > 0.5f; // the road, see build()
    const auto cell = [](float v) { return static_cast<size_t>(std::clamp(static_cast<int>((v + kHalf) / kSize * kHardSamples), 0, kHardSamples - 1)); };
    return m_hard[cell(z) * kHardSamples + cell(x)];
}

std::string FlatsLand::siteAt(const vec3& p) const {
    for (const SiteFile& s : m_sites)
        if (!s.land() && s.bounds.contains(p)) return s.name;
    return !m_uplands && p.z < -kHalf + 45.0f && height(p.x, p.z) >= kBankFrom ? "Shore" : "";
}

std::vector<RaidLand::Low> FlatsLand::sites() const {
    std::vector<Low> out;
    for (const SiteFile& s : m_sites)
        if (!s.land()) out.push_back({s.name, s.at.y, s.bounds});
    return out;
}

std::optional<vec3> FlatsLand::middle(const std::string& site) const {
    const auto s = std::find_if(m_sites.begin(), m_sites.end(), [&](const SiteFile& f) { return f.name == site; });
    return s == m_sites.end() ? std::nullopt : std::optional(s->at);
}

bool FlatsLand::free(const vec3& p) const {
    constexpr float kRoom = 0.8f, kTall = 2.0f;
    for (const SiteFile& s : m_sites) {
        const auto in = [&](const vec3& lo, const vec3& hi) { return p.x > lo.x - kRoom && p.x < hi.x + kRoom && p.z > lo.z - kRoom && p.z < hi.z + kRoom && hi.y > p.y + 0.1f && lo.y < p.y + kTall; };
        for (const SiteFile::Box& b : s.solids)
            if (in(b.lo, b.hi)) return false;
        for (const SiteFile::Ramp& r : s.ramps)
            if (in(r.lo, r.hi)) return false;
        for (const SiteFile::Turned& t : s.turned) {
            const vec3 half(0.5f * glm::length(vec2(t.size.x, t.size.z)), 0.5f * t.size.y, 0.5f * glm::length(vec2(t.size.x, t.size.z)));
            if (in(t.at - half, t.at + half)) return false;
        }
    }
    return true;
}

std::shared_ptr<HudHazard> FlatsLand::hazard() const { return m_uplands ? nullptr : std::make_shared<HudTide>(); }

RaidMap FlatsLand::map() const {
    RaidMap m;
    m.lockdown = m_uplands;
    for (const SiteFile& s : m_sites) m.exits.insert(m.exits.end(), s.exits.begin(), s.exits.end());
    if (std::none_of(m.exits.begin(), m.exits.end(), [](const ExitPlace& e) { return e.kind == ExitKind::Gate; })) {
        // Nobody should be shut in because a file is missing.
        SD_WARN("the Flats have no gate: one stands near the start");
        ExitPlace gate{ExitKind::Gate, "Causeway gate", m_start.position + vec3(-14.0f, 0.0f, 0.0f), {}, {2.0f, 1.0f}};
        gate.at.y = height(gate.at.x, gate.at.z);
        gate.board = gate.at;
        m.exits.insert(m.exits.begin(), gate);
    }
    if (m_uplands) {
        m.wrack = [](const vec3& fell, float) { return fell; };
        return m;
    }
    // Toward the bank from where you fell, to the first free ground that is as high as the wrack line.
    m.wrack = [self = shared_from_this()](const vec3& fell, float line) {
        const float x = math::clamp(fell.x, -kHalf + 4.0f, kHalf - 4.0f);
        for (float z = math::clamp(fell.z, -kHalf + 4.0f, kHalf - 4.0f); z > -kHalf + 4.0f; z -= 0.25f)
            if (const float y = self->height(x, z); y >= line && self->free({x, y, z})) return vec3(x, y, z);
        const float z = -kHalf + 4.0f; // all of that way is lower: as far up as it goes
        return vec3(x, self->height(x, z), z);
    };
    return m;
}

std::vector<Loot::Site> FlatsLand::lootSites() const {
    std::vector<Loot::Site> out;
    for (const SiteFile& s : m_sites) {
        const auto plan = std::find_if(sitePlans(m_uplands).begin(), sitePlans(m_uplands).end(), [&](const SitePlan& p) { return p.key == s.key; });
        if (plan == sitePlans(m_uplands).end() && !s.land()) continue;
        Loot::Site l{s.land() ? "flats" : plan->loot, s.at, {}};
        for (const SiteFile::Piece& p : s.loot) l.places.push_back({p.at, p.piece, p.label, p.tier, p.supply});
        if (!l.places.empty()) out.push_back(std::move(l));
    }
    return out;
}

std::vector<RaidThing> FlatsLand::things() const {
    std::vector<RaidThing> out;
    for (const SiteFile& s : m_sites)
        for (const SiteFile::Thing& t : s.things) out.push_back({t.item, t.count, t.at});
    // A hatch nobody left a key for in its site: it lies with what else is about there, the farthest from the hatch.
    for (const SiteFile& s : m_sites) {
        if (s.things.empty() || std::any_of(s.things.begin(), s.things.end(), [](const SiteFile::Thing& t) { return t.item == kHatchKey; })) continue;
        for (const ExitPlace& e : s.exits) {
            if (e.kind != ExitKind::Hatch) continue;
            const auto far = std::max_element(s.things.begin(), s.things.end(), [&](const SiteFile::Thing& a, const SiteFile::Thing& b) { return glm::length(a.at - e.at) < glm::length(b.at - e.at); });
            out.push_back({kHatchKey, 1, far->at + vec3(0.0f, 0.25f, 0.0f)});
        }
    }
    return out;
}

// --- For the simulation ---------------------------------------------------------------------

Field FlatsLand::field() const {
    const auto self = shared_from_this();
    Field f;
    f.dry = m_uplands;
    f.build = [self](World& world, const Art& art) { self->build(world, art); };
    f.nav = Yard::navigation(); // the same bodies
    f.nav.cellSize = 0.3f;      // doors are 1.4 m and more
    f.nav.tileSize = 128;
    f.nav.bandHeight = 1.0f;
    f.nav.layerMask = kLayerNavOnly;
    f.nav.trackStatics = false; // nothing is built on the Flats while you are there
    f.nav.bounds = {{-kHalf, kDatum, -kHalf}, {kHalf, 40.0f, kHalf}};
    if (m_uplands) {
        f.nav.bandHeight = 0.0f;
        f.nav.bounds = {{-206, kDatum, -221}, {206, 40, 221}};
    }
    f.wideNav = f.nav;
    f.wideNav.agentRadius = 1.5f; // gaps of 3 m
    f.wideNav.agentHeight = 2.7f;
    f.wideNav.maxClimb = 0.5f;
    f.wideNav.cellSize = 0.5f;
    // The sites have ways under keels and through doors that only a Picker fits.
    f.smallNav = f.nav;
    f.smallNav->agentRadius = 0.6f;
    f.smallNav->agentHeight = 0.8f;
    f.navigate = [self, n = f.nav, w = f.wideNav, s = *f.smallNav](World& world, PhysicsWorld& physics, Navigation& nav, Navigation& wide, Navigation& small) {
        return self->navigate(world, physics, {{&nav, n}, {&wide, w}, {&small, s}});
    };
    f.drowsy = 150.0f;
    f.start = m_start;
    f.ground = [self](const vec3& p) { return self->height(p.x, p.z); };
    f.hard = [self](const vec3& p) { return self->hard(p.x, p.z); };
    f.steel = [self](const vec3& p) {
        for (const SiteFile& s : self->m_sites) {
            if (!s.land() && !s.bounds.contains(p)) continue;
            for (const SiteFile::Box& b : s.solids)
                if ((b.kind == SiteFile::Solid::Hull || b.kind == SiteFile::Solid::Thin) && glm::all(glm::greaterThan(p, b.lo - 0.05f)) && glm::all(glm::lessThan(p, b.hi + 0.05f))) return true;
        }
        return false;
    };
    f.place = [self](const vec3& p) {
        for (const SiteFile& s : self->m_sites)
            if (!s.land() && s.bounds.contains(p)) return s.name.c_str();
        return "";
    };
    for (const SiteFile& s : m_sites)
        for (const SiteFile::Machine& m : s.machines) {
            // It fights around its round, and not outside its site.
            Zone home{s.bounds.min + vec2(1.0f), s.bounds.max - vec2(1.0f)};
            Spot at = m.at;
            if (m.kind == RobotKind::Lark && m.route.empty()) {
                // It circles the middle of its home, 12 m out: so that is where it was put. It sees 40 m, and is not
                // to have you before you have taken a step.
                constexpr float kCircle = 13.0f, kFar = 30.0f, kQuiet = 57.0f; // m, PLACEHOLDER
                const vec2 off = vec2(at.position.x, at.position.z) - vec2(m_start.position.x, m_start.position.z);
                if (const float d = glm::length(off); d > 0.1f && d < kQuiet) at.position += vec3(off.x, 0.0f, off.y) * (kQuiet / d - 1.0f);
                const vec2 middle(at.position.x, at.position.z);
                const vec2 half = glm::clamp(glm::min(middle - home.min, home.max - middle), vec2(kCircle), vec2(kFar));
                home = {middle - half, middle + half};
            }
            if (!m.route.empty()) {
                constexpr float kAround = 18.0f; // m, PLACEHOLDER
                Zone round{vec2(1.0e9f), vec2(-1.0e9f)};
                for (const vec3& p : m.route) round = {glm::min(round.min, vec2(p.x, p.z)), glm::max(round.max, vec2(p.x, p.z))};
                home = {glm::max(home.min, round.min - vec2(kAround)), glm::min(home.max, round.max + vec2(kAround))};
            }
            f.posts.push_back({m.id, m.kind, at, home, m.kind == RobotKind::Lark ? std::vector<vec3>{} : m.route});
        }
    return f;
}

void FlatsLand::build(World& world, const Art& art) const {
    {
        const Entity e = world.create(Transform{{-kHalf, kDatum, -kHalf}}, m_uplands ? "Uplands" : "The Long Flats");
        Terrain t;
        t.size = vec2(kSize);
        t.heightScale = kRange;
        t.resolution = kSamples;
        t.castShadows = false;
        t.visible = static_cast<bool>(art.make);
        t.antiTiling = 0.6f;
        t.macroVariation = 0.7f;
        t.textureSize = 1024;
        const auto layer = [](const char* name) {
            TerrainLayer l;
            l.name = name;
            l.albedo = "textures/env/" + std::string(name) + "_t.png"; // alpha: height
            l.normal = "textures/env/" + std::string(name) + "_tn.png"; // alpha: roughness
            l.tiling = 6.0f;
            l.normalStrength = l.name == "road" ? 1.8f : 3.4f; // the ripples have to show in a low sun
            l.roughness = 1.0f;
            l.color = vec3(l.name == "deep" ? 0.85f : 0.70f); // damp sand is dark, and what is wet shines out of it
            l.heightBlend = 0.8f; // water stands between the ripples where a pool begins
            return l;
        };
        t.layers = {layer("sand"), layer("silt"), layer("deep"), layer("road")}; // the lower, the wetter
        if (m_uplands) t.layers = {layer("uplands_meadow"), layer("uplands_litter"), layer("uplands_shale"), layer("road")};
        t.data = m_data;
        world.add<Terrain>(e, std::move(t));
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    }
    const auto solid = [&](const Transform& at, const CollisionShape& shape, SiteFile::Solid kind) {
        const Entity e = world.create(at);
        world.add<RigidBody>(e, RigidBody::fixed(kLayerSolid));
        world.add<CollisionShape>(e, shape);
        if (kind == SiteFile::Solid::Thin) world.add<ThinCover>(e);
        world.add<FixedInPlace>(e); // thousands of them, and none ever moves
        world.remove<PreviousTransform>(e);
    };
    for (const SiteFile& s : m_sites) {
        for (const SiteFile::Box& b : s.solids) solid(Transform{0.5f * (b.lo + b.hi)}, CollisionShape::box(0.5f * (b.hi - b.lo)), b.kind);
        for (const SiteFile::Turned& t : s.turned) solid(Transform{t.at, glm::angleAxis(t.yaw, math::kUp)}, CollisionShape::box(0.5f * t.size), t.kind);
        for (const SiteFile::Ramp& r : s.ramps) {
            const vec3 mid(0.5f * (r.lo.x + r.hi.x), r.lo.y, 0.5f * (r.lo.z + r.hi.z));
            std::vector<vec3> points;
            for (const float x : {r.lo.x, r.hi.x})
                for (const float z : {r.lo.z, r.hi.z}) {
                    points.push_back(vec3(x, r.lo.y, z) - mid);
                    const float top = (r.alongX ? x == r.hi.x : z == r.hi.z) ? r.to : r.from;
                    if (top > r.lo.y + 0.01f) points.push_back(vec3(x, top, z) - mid);
                }
            solid(Transform{mid}, CollisionShape::convexHull(std::move(points)), SiteFile::Solid::Ramp);
        }
    }
    // The edge of the map, higher than anybody jumps or swims.
    const auto edge = [&](const vec3& at, const vec3& half) {
        const Entity e = world.create(Transform{at});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(half));
    };
    for (const float side : {-1.0f, 1.0f}) {
        edge({side * (kHalf + 0.5f), 10.0f, 0.0f}, {1.0f, 30.0f, kHalf + 1.0f});
        edge({0.0f, 10.0f, side * (kHalf + 0.5f)}, {kHalf + 1.0f, 30.0f, 1.0f});
    }
}

u64 FlatsLand::fingerprint(const NavMeshSettings& s) const {
    constexpr u32 kVersion = 2; // goes up when navigate() does something else with the same things
    u64 h = 14695981039346656037ull;
    const auto mix = [&h](const auto& v) {
        unsigned char bytes[sizeof v];
        std::memcpy(bytes, &v, sizeof v);
        for (const unsigned char b : bytes) h = (h ^ b) * 1099511628211ull;
    };
    mix(kVersion);
    for (const float v : {s.agentRadius, s.agentHeight, s.maxClimb, s.maxSlopeDegrees, s.cellSize, s.cellHeight, s.bandHeight}) mix(v);
    mix(s.tileSize);
    for (int z = 0; z < kSamples; z += 2)
        for (int x = 0; x < kSamples; x += 2) mix(m_data->rawHeight(x, z));
    for (const SiteFile& f : m_sites) {
        for (const SiteFile::Box& b : f.solids) mix(b.lo), mix(b.hi);
        for (const SiteFile::Ramp& r : f.ramps) mix(r.lo), mix(r.hi), mix(r.from), mix(r.to), mix(r.alongX);
        for (const SiteFile::Turned& t : f.turned) mix(t.at), mix(t.size), mix(t.yaw);
        for (const SiteFile::Piece& p : f.loot) mix(p.at.position), mix(p.at.yaw), mix(p.size), mix(p.mount);
    }
    return h;
}

std::string FlatsLand::wayFile(const NavMeshSettings& s) const {
    char name[40];
    std::snprintf(name, sizeof(name), "ways-%016llx.nav", static_cast<unsigned long long>(fingerprint(s)));
    return name;
}

bool FlatsLand::readWays(const std::string& folder, const std::vector<std::pair<Navigation*, NavMeshSettings>>& ways) const {
    std::error_code ec;
    const auto file = [&](const NavMeshSettings& s) { return std::filesystem::path(folder) / wayFile(s); };
    if (!std::all_of(ways.begin(), ways.end(), [&](const auto& w) { return std::filesystem::exists(file(w.second), ec); })) return false;
    return std::all_of(ways.begin(), ways.end(), [&](const auto& w) { return w.first->load(file(w.second).string()); });
}

bool FlatsLand::waysShipped() const {
    const Field f = field();
    std::error_code ec;
    return std::filesystem::exists(assets::path(std::string(m_uplands ? "sites/upland-ways/" : "sites/ways/") + wayFile(f.nav)), ec) && std::filesystem::exists(assets::path(std::string(m_uplands ? "sites/upland-ways/" : "sites/ways/") + wayFile(f.wideNav)), ec) &&
           std::filesystem::exists(assets::path(std::string(m_uplands ? "sites/upland-ways/" : "sites/ways/") + wayFile(*f.smallNav)), ec);
}

bool FlatsLand::bakeWays(const std::string& folder, bool uplands) {
    const auto land = load(folder, uplands);
    const Field f = land->field();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics), wide(world, physics), small(world, physics);
    f.build(world, Art{});
    physics.sync();
    return f.navigate(world, physics, nav, wide, small) && land->readWays(folder, {{&nav, f.nav}, {&wide, f.wideNav}, {&small, *f.smallNav}});
}

// Every second sample of the terrain is enough for machines, and what loot stands on is no way for them: both are
// only there while the ways are baked. All the meshes at the same time, and in tiles large enough that not every
// one of them has to go through all the triangles.
bool FlatsLand::navigate(World& world, PhysicsWorld& physics, const std::vector<std::pair<Navigation*, NavMeshSettings>>& ways) const {
    namespace fs = std::filesystem;
    const std::string shipped = assets::path(m_uplands ? "sites/upland-ways" : "sites/ways");
    if ((shipped != m_keep && readWays(shipped, ways)) || (!m_keep.empty() && readWays(m_keep, ways))) return true;
    SD_INFO("The ways of the machines are baked, because the Flats are not as they were: this takes seconds. See --bake-ways");
    std::error_code ec;
    std::vector<Entity> only;
    {
        constexpr int kHalfSamples = (kSamples - 1) / 2 + 1;
        Terrain t;
        t.size = vec2(kSize);
        t.heightScale = kRange;
        t.resolution = kHalfSamples;
        t.visible = false;
        std::vector<u16> raw(static_cast<size_t>(kHalfSamples) * kHalfSamples);
        for (int z = 0; z < kHalfSamples; ++z)
            for (int x = 0; x < kHalfSamples; ++x) raw[static_cast<size_t>(z) * kHalfSamples + static_cast<size_t>(x)] = m_data->rawHeight(2 * x, 2 * z);
        TerrainData& d = t.ensureData();
        d.setRawHeights(d.fullRect(), raw);
        const Entity e = world.create(Transform{{-kHalf, kDatum, -kHalf}});
        world.add<Terrain>(e, std::move(t));
        RigidBody body = RigidBody::fixed(kLayerNavOnly);
        body.collidesWith = 0;
        world.add<RigidBody>(e, body);
        only.push_back(e);
    }
    for (const SiteFile& s : m_sites)
        for (const SiteFile::Piece& p : s.loot) {
            if (p.mount > 0.0f) continue; // on a wall, which is there anyway
            const vec3 half = 0.5f * p.size;
            const Entity e = world.create(Transform{p.at.position + vec3(0.0f, half.y, 0.0f), glm::angleAxis(p.at.yaw, math::kUp)});
            RigidBody body = RigidBody::fixed(kLayerNavOnly);
            body.collidesWith = 0;
            world.add<RigidBody>(e, body);
            world.add<CollisionShape>(e, CollisionShape::box(half));
            only.push_back(e);
        }
    bool ok = true;
    for (const auto& [nav, settings] : ways) ok &= nav->beginBuild(settings);
    for (const Entity e : only) world.destroyImmediate(e);
    physics.sync();
    if (!ok) return false;
    {
        std::vector<std::thread> others;
        for (size_t i = 1; i < ways.size(); ++i) others.emplace_back([&w = ways[i]] { buildAllButLast(*w.first, w.second); });
        buildAllButLast(*ways[0].first, ways[0].second);
        for (std::thread& t : others) t.join();
    }
    for (const auto& [nav, settings] : ways) {
        while (nav->building() && !nav->buildStep(1.0e9f)) {}
        ok &= nav->buildSucceeded();
    }
    if (!ok || m_keep.empty()) return ok;
    fs::create_directories(m_keep, ec);
    for (const fs::directory_entry& old : fs::directory_iterator(m_keep, ec)) // of the map as it was
        if (old.path().filename().string().starts_with("ways-")) fs::remove(old.path(), ec);
    for (const auto& [nav, settings] : ways) {
        const fs::path file = fs::path(m_keep) / wayFile(settings);
        if (nav->save(file.string())) continue;
        fs::remove(file, ec); // half a file would be taken for a whole one
        ok = false;
    }
    if (!ok) SD_WARN("the ways can't be kept in {}", m_keep);
    return true;
}

} // namespace wl
