#include "RaidGround.h"
#include <algorithm>

namespace wl {

namespace {
using Line = std::vector<vec2>;
// Both from the shore to the Barrage: z and height, straight in between. No steeper than 12.5 degrees.
const Line kLand{{28, 8},   {14, 8},   {0, 5},     {-48, 5},   {-58, 3},   {-108, 3},  {-122, 0},  {-172, 0},
                 {-182, -2}, {-232, -2}, {-242, -4}, {-292, -4}, {-302, -6}, {-354, -6}, {-364, -8}, {-414, -8}};
// The embankment: 2 m over the lightship, 4 m over what comes after it: a fall that does not
// hurt. Level ground lies on whole metres, where a band of the navmesh begins, so machines have a metre of
// water's time to get off it before it closes. All placeholders.
const Line kBank{{-48, 5}, {-108, 5}, {-116, 4}, {-172, 4}, {-182, 2}, {-232, 2}, {-242, 0}, {-292, 0}, {-302, -2}, {-354, -2}, {-364, -4}, {-414, -4}};
constexpr float kRampFrom = 30.0f;   // x: the ramps up to it lie between here and its side
constexpr float kDeep = -10.0f;      // the foot of what goes down into the ground
constexpr float kWallTop = 13.0f;    // nobody climbs over it from the bank, from a roof or out of the highest water
constexpr float kLow = 1.2f, kTall = 3.0f; // cover: to climb over, and to stand behind

const vec3 kFlat = color::hex(0x8b8d88), kSlope = color::hex(0x9fa89f), kWall = color::hex(0xa9aaa4), kRoad = color::hex(0x9a978c);
const vec3 kClimb = color::hex(0xc9b26a); // everything you can climb
// One for each site.
const vec3 kStone = color::hex(0xa39f92), kHull = color::hex(0xa8705e), kPumps = color::hex(0x7f9a9c), kPonds = color::hex(0x8d9f7c), kCopper = color::hex(0xa88a62), kKeels = color::hex(0x8389a0),
           kConcrete = color::hex(0x7d7a78);

enum { Causeway, Lightship, Pumphouse, Ponds, Halls, Keelyard, Outfall };

float along(const Line& line, float z) {
    if (z >= line[0].x) return line[0].y;
    for (size_t i = 1; i < line.size(); ++i)
        if (z >= line[i].x) return math::lerp(line[i].y, line[i - 1].y, (z - line[i].x) / (line[i - 1].x - line[i].x));
    return line.back().y;
}
vec3 on(float x, float z, float up = 0.0f) { return {x, RaidGround::height(x, z) + up, z}; }
float middle(size_t site) { return RaidGround::sites()[site].middle(); }

// Its machines stay in here: the site from wall to wall, with the foot of the slopes on both ends.
Zone home(size_t site) {
    const RaidSite& s = RaidGround::sites()[site];
    return {{-RaidGround::kHalfWidth, s.to - 4.0f}, {RaidGround::kHalfWidth, s.from + 4.0f}};
}
} // namespace

const std::vector<RaidSite>& RaidGround::sites() {
    static const std::vector<RaidSite> all{{"Causeway", 0, -48, 5},          {"Marigold lightship", -58, -108, 3}, {"Pumphouse Nine", -122, -172, 0}, {"Settling Ponds", -182, -232, -2},
                                           {"Cable Halls", -242, -292, -4}, {"Keelyard", -302, -354, -6},         {"Outfall", -364, -414, -8}};
    return all;
}

float RaidGround::height(float z) { return along(kLand, z); }
float RaidGround::height(float x, float z) { return x >= kEmbankment && z < kBank[0].x ? along(kBank, z) : height(z); }

const char* RaidGround::siteAt(float z) {
    for (const RaidSite& s : sites())
        if (z <= s.from && z >= s.to) return s.name;
    return z > 0.0f ? "Shore" : "";
}

// --- Exits --------------------------------------------------------------------------------------

RaidMap RaidGround::map() const {
    RaidMap m;
    m.exits.push_back({ExitKind::Gate, "Causeway gate", on(-42.5f, -14.0f), on(-42.5f, -14.0f), {1.5f, 2.0f}});
    using Places = std::array<std::pair<const char*, size_t>, 3>;
    for (const auto& [name, site] : Places{{{"Skip, lightship", Lightship}, {"Skip, Pumphouse Nine", Pumphouse}, {"Skip, Keelyard", Keelyard}}})
        m.exits.push_back({ExitKind::Skip, name, on(kSkips, middle(site)), on(kSkips, middle(site) + 5.0f), {}});
    for (const auto& [name, site] : Places{{{"Boat, Pumphouse Nine", Pumphouse}, {"Boat, Cable Halls", Halls}, {"Boat, Keelyard", Keelyard}}})
        m.exits.push_back({ExitKind::Boat, name, on(-26.0f, middle(site)), on(-26.0f, middle(site) + 5.0f), {}});
    m.exits.push_back({ExitKind::Hatch, "Service hatch", on(17.0f, -204.0f), on(17.0f, -204.0f), {}});
    // Straight up the shore from where you fell, to where the ground is as high as the wrack line.
    m.wrack = [](const vec3& fell, float line) {
        const float x = math::clamp(fell.x, -kHalfWidth + 1.5f, kHalfWidth - 1.5f);
        float z = kBarrage + 1.0f;
        while (z < kShore - 1.5f && height(z) < line) z += 0.05f;
        return on(x, z);
    };
    return m;
}

// --- For the simulation -------------------------------------------------------------------------

Field RaidGround::field() const {
    Field f;
    f.build = [](World& world, const Art& art) { RaidGround().build(world, art); };
    f.nav = Yard::navigation(); // the same bodies
    f.nav.cellSize = 0.3f;
    f.nav.bandHeight = 1.0f;
    f.nav.bounds = {{-kHalfWidth, kDeep, kBarrage}, {kHalfWidth, kWallTop, kShore}};
    f.wideNav = f.nav;
    f.wideNav.agentRadius = 1.5f; // as on the Bulwark's ground in the yard: gaps of 3 m
    f.wideNav.agentHeight = 2.7f;
    f.wideNav.maxClimb = 0.5f;
    f.wideNav.cellSize = 0.5f;
    f.start = start();
    f.ground = [](const vec3& p) { return height(p.x, p.z); };
    f.place = [](const vec3& p) { return siteAt(p.z); };

    // Which machines are where is a placeholder, and so are their ways.
    const float toShore = math::kPi, left = 0.5f * math::kPi;
    const auto post = [&](const char* id, RobotKind kind, size_t site, float yaw, std::vector<vec3> route) { f.posts.push_back({id, kind, {route.front(), yaw}, home(site), std::move(route)}); };
    const auto lark = [&](const char* id, size_t site, float x) { f.posts.push_back({id, RobotKind::Lark, {on(x, middle(site), 7.5f), toShore}, home(site), {}}); };
    lark("lightship lark", Lightship, -4.0f);
    post("pumphouse drover", RobotKind::Drover, Pumphouse, left, {on(12, -140), on(-14, -140), on(-14.5f, -157), on(-9, -164.5f), on(11, -164.5f)});
    post("ponds picker 1", RobotKind::Picker, Ponds, left, {on(12, -207), on(-10, -207), on(-10, -184.3f), on(12, -184.3f)});
    post("ponds picker 2", RobotKind::Picker, Ponds, left, {on(-10, -210), on(-10, -230), on(-32, -230), on(-32, -211)});
    post("cable halls drover", RobotKind::Drover, Halls, left, {on(17, -269), on(17, -244), on(-17, -244), on(-17, -269)});
    lark("cable halls lark", Halls, 0.0f);
    post("keelyard locker", RobotKind::Locker, Keelyard, toShore, {on(-2, -349.5f), on(-12, -347.5f), on(-6, -352.5f), on(8, -347.5f)});
    post("keelyard picker", RobotKind::Picker, Keelyard, left, {on(-12, -305), on(-31, -305), on(-31, -342), on(-14, -344)});
    post("outfall bulwark", RobotKind::Bulwark, Outfall, toShore, {on(-3, -398), on(-21, -389), on(-9, -386.5f), on(0, -389), on(15, -391), on(14, -398)});
    // Nothing higher than 1.2 m stands within 9 m of its round, and the Bulwark keeps to the south of it. The first stop
    // is where it goes at 20:00: no ground is deeper.
    post("outfall gantry", RobotKind::Gantry, Outfall, -left, {on(0, -375), on(13, -374), on(17, -363), on(0, -361), on(-28, -363), on(-16, -374)});

    // Near where a machine passes, and out of its way. A crate falls along its yaw.
    using B = BreakKind;
    f.distractions = {{B::Crate, on(-24, -134), left},          {B::Cable, on(17, -152), left}, {B::Crate, on(-20, -205.5f), 0.0f}, {B::Crate, on(20.5f, -258), -left},
                      {B::Cable, on(-20, -278), 0.0f},          {B::Crate, on(-17, -309), left}, {B::Crate, on(10, -337), -left},     {B::Crate, on(24, -372), toShore}};
    return f;
}

std::vector<Loot::Site> RaidGround::lootSites() const {
    static constexpr const char* kIds[] = {"raid_causeway", "raid_lightship", "raid_pumphouse", "raid_ponds", "raid_cable_halls", "raid_keelyard", "raid_outfall"};
    std::vector<Loot::Site> out;
    for (size_t i = 0; i < sites().size(); ++i) out.push_back({kIds[i], {0.0f, sites()[i].height, sites()[i].middle()}});
    return out;
}

std::vector<RaidThing> RaidGround::things() const {
    return {{kHatchKey, 1, on(20, -219.5f)},        // in the hut by the ponds
            {"bodkin_round", 24, on(16, -36)},      // in the toll house
            {"bandage", 2, on(-24, -86)},           // in the lightship
            {"decoy_bell", 1, on(-32, -76)},
            {"bodkin_round", 24, on(-10, -157.5f)}, // in the pumphouse
            {"fog_pot", 1, on(24, -166)},
            {"bandage", 1, on(-41, -190)},
            {"limpet_charge", 2, on(-12, -262)},    // in the first cable hall
            {"stim", 1, on(10, -287)},              // in the second
            {"bodkin_round", 24, on(-14, -325)}};
}

std::vector<RaidLoot> RaidGround::loot() const {
    return {{on(28, -90), "radio_valve", 1, true},     {on(-36, -160), kHatchKey, 1, false},     {on(28, -130), "wheel_motor", 1, false}, {on(-36, -200), "medicine", 2, false},
            {on(28, -280), "copper_cable", 3, false}, {on(-36, -331), "power_cell", 1, false}, {on(28, -400), "weapon_plan", 1, true}, {on(-36, -405), "gun_coil", 2, false}};
}

std::vector<std::vector<vec3>> RaidGround::rounds() const {
    return {{on(-4, -125), on(28, -125), on(28, -137), on(-4, -137)}, {on(-14, -306), on(-31, -306), on(-31, -368), on(-14, -358)}};
}

// --- Boxes --------------------------------------------------------------------------------------

Entity RaidGround::box(const vec3& lo, const vec3& hi, const vec3& colour) {
    const vec3 size = hi - lo;
    const Entity e = m_world->create(Transform{(lo + hi) * 0.5f});
    m_world->add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    m_world->add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
    if (m_art->make) {
        Material mat;
        mat.color = vec4(colour, 1.0f);
        mat.roughness = 0.85f;
        mat.albedo = m_art->grid;
        m_world->add<MeshRenderer>(e, m_art->make(Art::gridBox(size)), mat);
    }
    return e;
}

void RaidGround::block(const vec4& a, float high, const vec3& colour, float up) {
    const float y = height(a.x, a.y) + up;
    box({a.x, y, a.y}, {a.z, y + high, a.w}, colour);
}

void RaidGround::slope(float x0, float x1, const vec2& a, const vec2& b, float thick, const vec3& colour) {
    // A slab whose top runs exactly from one height to the other.
    const float run = a.x - b.x, rise = a.y - b.y, length = std::sqrt(run * run + rise * rise);
    const quat turn = glm::angleAxis(-std::atan2(rise, run), vec3(1, 0, 0));
    const Entity e = box({x0, -0.5f * thick, -0.5f * length}, {x1, 0.5f * thick, 0.5f * length}, colour);
    Transform& t = m_world->get<Transform>(e);
    t.rotation = turn;
    t.position = vec3(0.5f * (x0 + x1), 0.5f * (a.y + b.y), 0.5f * (a.x + b.x)) - turn * vec3(0.0f, 0.5f * thick, 0.0f);
    m_world->setTransformImmediate(e, t);
}

void RaidGround::hall(const vec4& a, float high, const vec3& colour, const std::vector<Door>& doors, float top) {
    constexpr float kThick = 0.4f, kDoor = 3.0f; // a rail does not go through; every machine but the big ones gets in
    const float y = height(a.x, a.y);
    const auto wall = [&](Door::Side side) {
        const bool across = side == Door::Shore || side == Door::Tide; // runs along x
        const float from = across ? a.x : a.y + kThick, to = across ? a.z : a.w - kThick;
        const float at = side == Door::Shore ? a.w - kThick : side == Door::Tide ? a.y : side == Door::Left ? a.x : a.z - kThick;
        const auto part = [&](float s0, float s1, float y0, float y1) {
            if (s1 - s0 < 0.01f) return;
            if (across) box({s0, y + y0, at}, {s1, y + y1, at + kThick}, colour);
            else box({at, y + y0, s0}, {at + kThick, y + y1, s1}, colour);
        };
        std::vector<Door> here;
        std::copy_if(doors.begin(), doors.end(), std::back_inserter(here), [&](const Door& d) { return d.side == side; });
        std::sort(here.begin(), here.end(), [](const Door& p, const Door& q) { return p.at < q.at; });
        float s = from;
        for (const Door& d : here) {
            part(s, d.at - 0.5f * d.width, 0.0f, high);
            part(d.at - 0.5f * d.width, d.at + 0.5f * d.width, kDoor, high); // over the door
            s = d.at + 0.5f * d.width;
        }
        part(s, to, 0.0f, high);
    };
    for (const Door::Side side : {Door::Shore, Door::Tide, Door::Left, Door::Right}) wall(side);
    box({a.x, y + high, a.y}, {a.z, y + high + top, a.w}, colour * 0.85f);
}

void RaidGround::build(World& world, const Art& art) {
    m_world = &world;
    m_art = &art;
    land();
    causeway();
    lightship();
    pumphouse();
    ponds();
    cableHalls();
    keelyard();
    outfall();
}

void RaidGround::land() {
    constexpr float w = kHalfWidth;
    for (size_t i = 1; i < kLand.size(); ++i) {
        const vec2 a = kLand[i - 1], b = kLand[i]; // a is nearer the shore
        if (a.y == b.y) box({-w, a.y - 1.0f, b.x}, {w, a.y, a.x}, kFlat);
        else slope(-w, w, a, b, 1.0f, kSlope);
    }
    for (size_t i = 1; i < kBank.size(); ++i) {
        const vec2 a = kBank[i - 1], b = kBank[i];
        box({kEmbankment, kDeep, b.x}, {w, b.y, a.x}, kRoad);
        if (a.y != b.y) slope(kEmbankment, w, a, b, a.y - b.y + 0.5f, kRoad);
    }
    // Up to it from each site but the first, toward the shore, and two blocks to climb it by on the far side.
    for (size_t i = Lightship; i <= Outfall; ++i) {
        const float y = sites()[i].height, up = height(w, middle(i)), foot = middle(i) - 6.0f, top = foot + (up - y) * 4.6f;
        slope(kRampFrom, kEmbankment, {top, up}, {foot, y}, up - y + 0.5f, kSlope);
        box({kRampFrom, y - 0.5f, top}, {kEmbankment, up, top + 6.0f}, kRoad);
        const float half = 0.5f * (up - y);
        block({33.5f, foot - 13.0f, kEmbankment, foot - 10.0f}, half, kClimb);
        // Something to hide behind up there, with room to pass for the biggest.
        block({42.8f, top + 9.0f, w, top + 10.0f}, kLow, kClimb);
        block({42.8f, foot - 8.0f, w, foot - 7.0f}, kLow, kClimb);
    }
    box({-w - 1.0f, kDeep, kBarrage}, {-w, kWallTop, kShore}, kWall);
    box({w, kDeep, kBarrage}, {w + 1.0f, kWallTop, kShore}, kWall);
    box({-w - 1.0f, kDeep, kBarrage - 1.0f}, {w + 1.0f, kWallTop, kBarrage}, kWall);
    box({-w - 1.0f, kDeep, kShore}, {w + 1.0f, kWallTop, kShore + 1.0f}, kWall);
}

// --- The sites ----------------------------------------------------------------------------------
// Two lanes stay free all the way down, so that everybody can get by: x -38 to -34 and 26 to 30.

// The road down from the bank: a toll house, barriers and what broke down on it.
void RaidGround::causeway() {
    hall({6, -40, 18, -28}, 3.4f, kStone, {{Door::Shore, 12, 3}, {Door::Left, -34, 3}, {Door::Right, -36, 3}});
    block({8, -38, 10, -37}, 0.8f, kClimb); // in it
    for (const vec4& b : {vec4(-8, -20.5f, -4, -19.5f), vec4(3, -23.5f, 7, -22.5f), vec4(-16, -29.5f, -12, -28.5f), vec4(-4, -37.5f, 0, -36.5f), vec4(20, -20.5f, 24, -19.5f), vec4(-31, -24, -30, -20)})
        block(b, kLow, kClimb);
    block({-23.5f, -41, -21, -32}, kTall, kStone); // a lorry
    block({-23.5f, -31.6f, -21, -29}, 2.0f, kClimb);
    block({-11, -45, -8.5f, -42.5f}, kTall, kStone);
    block({21.5f, -44, 24, -41.5f}, kTall, kStone);
    block({-45, -40, -40, -34}, 1.0f, kClimb);
    block({-45, -38, -42, -34}, 0.9f, kClimb, 1.0f);
}

// The ship aground across the site: a hold to walk through under the deck, and a lantern on top.
void RaidGround::lightship() {
    hall({-28, -88, 4, -78}, 3.2f, kHull, {{Door::Shore, -20, 4}, {Door::Shore, -4, 4}, {Door::Tide, -12, 5}, {Door::Left, -83, 3}});
    block({-12.2f, -82, -11.8f, -78.4f}, 3.2f, kHull); // in the hold
    block({-4, -86.5f, -2, -84.5f}, kLow, kClimb);
    block({-22, -86.5f, -20.5f, -85}, kLow, kClimb);
    block({4, -86.5f, 8, -79.5f}, 4.0f, kHull); // the bow
    block({8, -85, 11, -81}, 4.6f, kHull);
    block({-27, -86, -22, -80}, 2.4f, kHull, 3.5f); // on deck
    block({-10.5f, -83.5f, -9.5f, -82.5f}, 6.0f, kHull, 3.5f);
    block({-11.2f, -84.2f, -8.8f, -81.8f}, 1.4f, kHull, 9.5f);
    block({-2, -78, 1, -76}, 1.7f, kClimb); // to climb aboard by
    block({-17, -90, -14.4f, -88}, 1.7f, kClimb);
    for (const vec4& b : {vec4(12, -68, 14.6f, -61.5f), vec4(-20, -70.5f, -13.5f, -68), vec4(-8, -101, -1.5f, -98.4f), vec4(13, -103, 15.6f, -96.5f), vec4(-45, -84, -41.5f, -77.5f)}) block(b, kTall, kHull); // containers
    for (const vec4& b : {vec4(2, -66.5f, 6, -65.5f), vec4(-32, -67.5f, -28, -66.5f), vec4(17, -91.5f, 21, -90.5f), vec4(-24, -97.5f, -20, -96.5f), vec4(4, -94, 5, -90), vec4(-10, -72, -9, -68)}) block(b, kLow, kClimb);
    hall({-32, -107, -24, -101}, 2.9f, kStone, {{Door::Shore, -28, 4}, {Door::Right, -104, 3}}); // a shed
}

// The pump hall, tanks around it and pipes to the wall.
void RaidGround::pumphouse() {
    hall({-11, -161, 9, -144}, 4.2f, kPumps, {{Door::Shore, -5, 4}, {Door::Shore, 4, 3}, {Door::Tide, 2, 4}, {Door::Left, -151, 3}, {Door::Right, -156, 3}});
    for (const vec4& b : {vec4(-6, -152.5f, -3, -150.5f), vec4(1, -152.5f, 4, -150.5f)}) block(b, kLow, kClimb); // pumps
    block({-2.5f, -157, -0.5f, -155}, 4.2f, kPumps);
    for (const vec4& b : {vec4(-21, -133, -15, -127), vec4(10, -133.5f, 16, -127.5f), vec4(-21, -170, -15, -164), vec4(15, -172, 20, -167.5f)}) block(b, 4.5f, kPumps); // tanks
    block({-13.8f, -130.6f, 8, -129.4f}, kLow, kClimb); // pipes
    block({-32, -170, -30.8f, -157}, kLow, kClimb);
    block({-45, -160, -40, -150}, 1.8f, kClimb);
    block({-43.5f, -150, -41, -148}, 0.9f, kClimb);
    block({-45, -157, -42, -153}, 2.0f, kPumps, 1.8f);
    for (const vec4& b : {vec4(-32, -131.5f, -28, -130.5f), vec4(13, -157, 14, -153.6f), vec4(-3, -168.5f, 2, -167.5f), vec4(22, -160.5f, 25.5f, -159.5f), vec4(20, -136, 24, -135)}) block(b, kLow, kClimb);
}

// Four ponds behind walls that wheels can't climb, each open on two sides, and a hut with a roof.
void RaidGround::ponds() {
    struct Pond { float x0, z0, x1, z1; };
    for (const Pond& p : {Pond{-30, -203, -13, -187}, Pond{-7, -203, 9, -187}, Pond{-30, -228, -13, -212}, Pond{-7, -228, 9, -212}}) {
        constexpr float t = 0.8f, gap = 2.0f; // half the way in
        const float x = 0.5f * (p.x0 + p.x1);
        for (const float z : {p.z0, p.z1 - t}) {
            block({p.x0, z, x - gap, z + t}, kLow, kClimb);
            block({x + gap, z, p.x1, z + t}, kLow, kClimb);
        }
        for (const float side : {p.x0, p.x1 - t}) block({side, p.z0 + t, side + t, p.z1 - t}, kLow, kClimb);
    }
    for (const vec4& b : {vec4(-24, -197, -21.5f, -194.5f), vec4(1, -219, 3.5f, -216.5f), vec4(-33, -209, -30.5f, -206), vec4(12.5f, -192, 15, -189), vec4(-2, -209, 0.5f, -206), vec4(22, -190, 25, -185)}) block(b, kTall, kPonds); // sluices
    hall({13, -223, 23, -213}, 3.0f, kPonds, {{Door::Shore, 18, 3}, {Door::Left, -219, 3}});
    block({15, -227, 18, -225}, 0.9f, kClimb);
    block({-45, -222, -41, -216}, kTall, kPonds);
    block({-45, -216, -41, -213}, 1.6f, kClimb);
    for (const vec4& b : {vec4(-45, -200, -40, -199), vec4(21, -199.5f, 25, -198.5f), vec4(-20, -221, -17, -219)}) block(b, kLow, kClimb);
}

// Two halls and the drums that never left them.
void RaidGround::cableHalls() {
    hall({-14, -265, 14, -247}, 4.4f, kCopper, {{Door::Shore, -7, 4}, {Door::Shore, 7, 4}, {Door::Tide, 0, 5}, {Door::Left, -255, 4}, {Door::Right, -258, 4}});
    for (const float x : {-5.0f, 5.0f})
        for (const float z : {-260.0f, -252.0f}) block({x - 0.4f, z - 0.4f, x + 0.4f, z + 0.4f}, 4.4f, kCopper);
    for (const vec4& b : {vec4(-1.2f, -257, 1.2f, -255), vec4(8, -254, 10, -251.5f), vec4(-10.5f, -261.5f, -8, -259.5f)}) block(b, kLow, kClimb);
    hall({-10, -290, 12, -273}, 4.0f, kCopper, {{Door::Shore, 1, 5}, {Door::Left, -284, 4}, {Door::Right, -279, 4}});
    for (const vec4& b : {vec4(-5, -281, -2.6f, -278.6f), vec4(4, -286, 6.4f, -283.6f)}) block(b, kTall, kCopper);
    for (const vec4& b : {vec4(-7, -288, -5, -286), vec4(6, -277.5f, 8, -275.5f)}) block(b, kLow, kClimb);
    for (const vec4& b : {vec4(21, -252, 24, -249), vec4(21, -271, 24, -268), vec4(-24, -289, -21, -286), vec4(-32.5f, -256, -30, -253), vec4(17, -288, 20, -285)}) block(b, kTall, kCopper); // drums
    for (const vec4& b : {vec4(20, -262, 22, -260), vec4(-29, -280, -27, -278), vec4(-21, -249.5f, -19, -247.5f), vec4(16, -278, 18, -276), vec4(-17, -274, -15, -272), vec4(21, -282, 23, -280)}) block(b, kLow, kClimb); // reels
    block({-45, -272, -40, -262}, 1.0f, kClimb);
    block({-45, -272, -41.5f, -266}, 1.9f, kClimb, 1.0f);
}

// The Locker's lane between two rows of keel ribs, as wide as its strip: the ground it has in the
// yard (LockerGround.cpp), turned to face the shore. Cover it can't shoot through, and a way round
// on both sides to its back.
void RaidGround::keelyard() {
    const float left = -8, right = 4, thick = 0.4f; // the lane, x
    for (const vec2& w : {vec2(-342, -332), vec2(-328.5f, -319), vec2(-315.5f, -308)}) block({left - thick, w.x, left, w.y}, 3.4f, kKeels);
    for (const vec2& w : {vec2(-342, -338), vec2(-334.5f, -326), vec2(-322.5f, -308)}) block({right, w.x, right + thick, w.y}, 3.4f, kKeels);
    for (const vec4& b : {vec4(-4, -311, 0, -310), vec4(-1, -330.5f, 1.5f, -329), vec4(-19, -322, -16, -320.5f), vec4(11, -323, 14, -321.5f)}) block(b, kTall, kKeels);
    for (const vec4& b : {vec4(-1, -318, 1.5f, -317), vec4(-5.5f, -324, -3, -323), vec4(-5.5f, -337, -3, -336), vec4(-15, -314, -12, -313), vec4(-15, -331, -12, -330), vec4(-20, -340, -17, -339), vec4(8, -314, 11, -313),
                          vec4(8, -331, 11, -330), vec4(13, -340, 16, -339)})
        block(b, kLow, kClimb);
    for (const vec4& b : {vec4(-45, -318, -41.5f, -311.5f), vec4(19, -311, 25.5f, -308.4f), vec4(-24, -352, -17.5f, -349.4f), vec4(21, -346, 23.6f, -339.5f)}) block(b, kTall, kKeels); // containers
    block({-45, -311.5f, -41.5f, -309}, 1.5f, kClimb);
    block({-45, -340, -40, -334}, 1.0f, kClimb);
    hall({-45, -353.5f, -39, -346.5f}, 2.9f, kKeels, {{Door::Right, -350, 3.5f}});
}

// The mouths of the outfall in the Barrage: four bays with one roof, and an apron with wide ways.
void RaidGround::outfall() {
    const float y = sites()[Outfall].height;
    for (const float x : {-31.0f, -17.0f, -3.0f, 11.0f, 24.0f}) block({x, kBarrage, x + 2.0f, -403}, 4.6f, kConcrete);
    box({-31, y + 4.6f, kBarrage}, {26, y + 5.2f, -403}, kConcrete * 0.85f);
    for (const vec4& b : {vec4(-15, -393, -11.5f, -390), vec4(6, -388, 9, -384.5f), vec4(-29, -381, -26, -377.5f), vec4(20.5f, -397, 23.5f, -393.5f), vec4(-45, -394, -41, -390)}) block(b, kTall, kConcrete);
    for (const vec4& b : {vec4(-9, -381, -5, -380), vec4(1, -393, 5, -392), vec4(-31, -396, -27, -395), vec4(18.5f, -385, 19.5f, -381), vec4(-14, -372, -10, -371), vec4(-25, -410, -21, -409), vec4(17, -411, 20, -410)}) block(b, kLow, kClimb);
    block({-6, -385.1f, -2, -385}, 2.2f, kSlope); // sheet metal: hides you, but not from the rail gun
    block({-45, -384, -40, -372}, 1.5f, kClimb);  // out of reach of wheels, and a step on to the next
    block({-45, -384, -41, -377}, 1.9f, kConcrete, 1.5f);
}

} // namespace wl
