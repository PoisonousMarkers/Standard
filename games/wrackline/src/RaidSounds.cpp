#include "RaidSounds.h"
#include "FlatsLand.h"
#include <algorithm>
#include <cctype>

namespace wl {

namespace {

using Places = RaidPlaces;
using When = Places::Speaker::When;

constexpr size_t kGoodReturnStacks = 4;   // stacks you did not set out with: this many and the band plays

// PLACEHOLDERS, the rest of this block: the design has the horns and the radio's reach, and no numbers for them.
constexpr float kHeavyPack = 0.7f;        // share of what the pack is made for, when the boatman says something
constexpr float kThemeLongest = 90.0f;    // seconds the walk-out theme goes on when you stay on the Causeway
constexpr float kMachineSeen = 60.0f;     // metres a machine in sight ends it from
constexpr float kChatLeast = 80.0f, kChatMost = 170.0f; // seconds between two lines of small talk
constexpr float kSpeakerNear = 13.0f, kSpeakerHigh = 2.8f, kUnderLamp = 0.3f, kBetweenLogs = 45.0f; // m, m over the ground, m, s
constexpr float kCaseNear = 10.0f;        // metres to a sealed case, for the radio's word on them
constexpr float kBoatFrom = 90.0f;        // metres out, toward the Barrage where the water is deepest, where a boat is first heard
constexpr float kSkipGoes = 6.0f, kBoatGoes = 14.0f; // seconds they are heard leaving

constexpr float kOverTheEdge = 12.0f;     // metres past a site where its air is gone
constexpr float kWaterNear = 0.45f, kWaterClear = 1.5f, kWaterWait = 20.0f; // m under your feet, m, s
constexpr float kMusicOut = 4.0f;         // seconds
constexpr float kRoarShare = 0.6f, kRoarAhead = 3.0f; // of the flood's roar, all around and again from the Barrage; m from your ear
constexpr float kHornHigh = 25.0f, kHoistHouse = 35.0f; // m: the horns on the grey strip, and in the long house on the real Barrage
constexpr const char* kRoarKey = "the flood"; // of its loop
constexpr float kNearSite = 60.0f;        // metres beside a site where the radio still names it

// Rooms, by their size. A shaft is a tunnel on its end.
constexpr float kTunnelLong = 2.5f, kTunnelWide = 12.0f, kShaftTall = 2.0f; // times its width, m, times its width
constexpr float kHallFrom = 1200.0f;      // cubic metres

// Past Pumphouse Nine the radio does not reach you. A line about it that is still being said gets some way further.
constexpr float kBackIn = 4.0f, kEdgeSaid = 6.0f, kLineReaches = 28.0f; // metres

// Each place's own air, and how much of it there is out of doors.
struct Bed {
    size_t site;
    const char* name;
    float open;
};
constexpr Bed kBeds[] = {{Places::Lightship, "amb_lightship", 0.8f}, {Places::Pumphouse, "amb_pumphouse", 0.4f}, {Places::Halls, "amb_cable_halls", 0.4f}, {Places::Keelyard, "amb_keelyard", 0.8f}, {Places::Outfall, "amb_outfall", 0.6f}};

// The weather for the ear. PLACEHOLDERS, all by reckoning, none by ear yet.
constexpr float kStill = 3.0f, kGale = 17.0f;      // m/s of the clouds' wind: nothing and all of it
constexpr float kMudTalks = 0.3f;                  // wind over which no mud is heard popping
constexpr float kPouring = 0.55f, kDownpour = 0.95f; // rain where the heavy one comes in, and where it is all there is
constexpr float kWreckNear = 45.0f;                // m to a hull whose plates you hear
constexpr float kThroughWalls = 0.12f;             // of the wind over the flats

constexpr const char* kPoints[] = {"amb_wind_gust", "flats_bird", "flats_creak", "flats_mud_pop", "flats_power", "wreck_rattle", "room_drip", "room_groan", "room_wakes"};
constexpr const char* kWeather[] = {"amb_wind_light", "amb_wind_strong", "amb_wind_inside", "amb_rain_flats", "amb_rain_roof", "amb_surf_far"};
constexpr size_t kPowered[] = {Places::Pumphouse, Places::Halls, Places::Keelyard, Places::Outfall}; // the company's, and still switched on

constexpr const char* kOut[] = {"radio_out_1", "radio_out_2", "radio_out_3"};
constexpr const char* kEdge[] = {"radio_edge_1", "radio_edge_2"}; // the first names Pumphouse Nine
constexpr const char* kBack[] = {"radio_back_1", "radio_back_2"};
constexpr const char* kChat[] = {"radio_chat_1", "radio_chat_2", "radio_chat_3", "radio_chat_4"};
struct Barrage { const char *horn, *line; };
constexpr Barrage kHorns[] = {{"horn_1300", "radio_horn_1300"}, {"horn_2000", "radio_horn_2000"}, {"horn_2400", "radio_horn_2400"}}; // the clock of a raid on Fair Tide

bool rising(Phase p) { return p == Phase::Flood || p == Phase::LastWater; }

bool calm(const RaidGame& game) {
    return std::none_of(game.sim().robots().begin(), game.sim().robots().end(), [](const auto& r) { return !r->dead() && r->mood() == Mood::Hostile; });
}

bool outOfReach(const Places& p, float z) { return p.sites[Places::Pumphouse].there && p.down(z) > p.farEnd(Places::Pumphouse); }

// Where the boat is on its way in, 0, to the place it stops at, 1.
vec3 boatAt(const Places& places, const Raid& raid, size_t exit, float share) {
    const vec3 there = raid.afloat(raid.place(exit).board);
    return math::lerp(RaidSounds::boatFrom(places, there), there, math::saturate(share));
}

// --- Reading the ground -------------------------------------------------------------------------

// As RaidLand::sites() and SiteFile::name have them.
constexpr const char* kSiteNames[Places::Count] = {"Causeway", "Marigold lightship", "Pumphouse Nine", "Settling Ponds", "Cable Halls", "Keelyard", "Outfall"};
constexpr const char* kSiteKeys[Places::Count] = {"causeway", "marigold", "pumphouse", "ponds", "cable-halls", "keelyard", "outfall"};

bool has(const std::string& name, const char* word) {
    const std::string w = word;
    return std::search(name.begin(), name.end(), w.begin(), w.end(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != name.end();
}

// Inside a ship: it is all steel. "Under the hull" is not.
bool inHull(const std::string& name) {
    constexpr const char* words[] = {"hold", "engine room", "chain locker", "deck house"};
    return std::any_of(std::begin(words), std::end(words), [&](const char* w) { return has(name, w); });
}

Space spaceOf(const SiteFile::Room& r) {
    const vec3 size = r.hi - r.lo;
    const float wide = std::min(size.x, size.z), across = std::max(size.x, size.z);
    if (inHull(r.name)) return Space::Hull;
    if (wide <= kTunnelWide && (across >= kTunnelLong * wide || size.y >= kShaftTall * wide)) return Space::Tunnel;
    return size.x * size.y * size.z >= kHallFrom ? Space::Hall : Space::Small;
}

// PLACEHOLDER: the design says nothing about where they hang. Each one is where its text fits.
std::vector<Places::Speaker> greySpeakers() {
    const auto at = [](size_t site, float x, float z) { return vec3(x, RaidGround::sites()[site].height + kSpeakerHigh, z); };
    return {{"log_notice", Places::Causeway, at(Places::Causeway, 4.0f, -45.0f)},                // "Please plan your exit": the last of the road
            {"log_inventory_3", Places::Lightship, at(Places::Lightship, -12.0f, -84.5f)},       // one boat, a child's: in the hold
            {"log_tide", Places::Lightship, at(Places::Lightship, 10.0f, -76.0f), When::Flood},  // "Water at hull"
            {"log_inventory_1", Places::Pumphouse, at(Places::Pumphouse, 0.0f, -146.0f)},        // one pump valve: the pump hall
            {"log_inventory_2", Places::Ponds, at(Places::Ponds, 18.0f, -218.0f)},               // one bicycle: the hut
            {"log_patrol", Places::Ponds, at(Places::Ponds, -10.0f, -207.0f), When::Slack},      // "Tide, low. Patrol resumed": where the Pickers walk
            {"log_intruder", Places::Halls, at(Places::Halls, 0.0f, -250.0f)},                   // "Person detected": in the first hall
            {"log_author", Places::Halls, at(Places::Halls, 1.0f, -282.0f)},                     // the list again: in the second
            {"log_repair", Places::Keelyard, at(Places::Keelyard, -12.0f, -332.0f)},             // "Unit returned to dock"
            {"log_company", Places::Outfall, at(Places::Outfall, -10.0f, -404.0f)}};             // to head office: the last place there is
}

// On the real Flats they hang under a lamp: of a room, or the one out of doors that is nearest to a place of the site's own.
struct Hang {
    const char* line;
    size_t site;
    const char* room; // "": out of doors
    vec3 near{0.0f};
    When when = When::Always;
};
const Hang kHangs[] = {{"log_notice", Places::Causeway, "", {4.6f, 4.3f, 3.0f}}, // over the road at the toll
                       {"log_inventory_3", Places::Lightship, "Hold"},
                       {"log_tide", Places::Lightship, "", {-9.0f, 2.9f, -22.5f}, When::Flood},
                       {"log_inventory_1", Places::Pumphouse, "Pump hall"},
                       {"log_inventory_2", Places::Ponds, "Hut store"},
                       {"log_patrol", Places::Ponds, "", {-17.0f, 2.9f, -15.0f}, When::Slack}, // on the Drover's round
                       {"log_intruder", Places::Halls, "Hall A"},
                       {"log_author", Places::Halls, "Hall B, north"},
                       {"log_repair", Places::Keelyard, "Repair bay 2"},
                       {"log_company", Places::Outfall, "Valve chamber"}};

const SiteFile::Room* roomNamed(const SiteFile& file, const std::string& name) {
    const auto it = std::find_if(file.rooms.begin(), file.rooms.end(), [&](const SiteFile::Room& r) { return r.name == name; });
    return it == file.rooms.end() ? nullptr : &*it;
}

std::optional<vec3> hangsAt(const SiteFile& file, const Hang& hang) {
    const SiteFile::Room* room = roomNamed(file, hang.room);
    if (hang.room[0] && !room) return {};
    const vec3 middle = room ? 0.5f * (room->lo + room->hi) : file.at + hang.near;
    const SiteFile::Lamp* best = nullptr;
    for (const SiteFile::Lamp& l : file.lamps) {
        const bool fits = room ? glm::all(glm::greaterThanEqual(l.at, room->lo)) && glm::all(glm::lessThanEqual(l.at, room->hi)) : !file.roomAt(l.at);
        if (fits && (!best || glm::distance(l.at, middle) < glm::distance(best->at, middle))) best = &l;
    }
    if (!best) return {};
    return best->at - vec3(0.0f, kUnderLamp, 0.0f);
}

void findWrecks(Places& p) {
    for (const Places::Room& r : p.rooms)
        if (r.space == Space::Hull) p.wrecks.push_back({0.5f * (r.lo.x + r.hi.x), r.hi.y, 0.5f * (r.lo.z + r.hi.z)});
    const Places::Site& ship = p.sites[Places::Lightship];
    if (p.wrecks.empty() && ship.there) p.wrecks.push_back({0.5f * (ship.bounds.min.x + ship.bounds.max.x), ship.height + 4.0f, 0.5f * (ship.bounds.min.y + ship.bounds.max.y)});
}

void readSites(Places& p, const RaidLand& land) {
    for (const RaidLand::Low& l : land.sites())
        for (size_t i = 0; i < Places::Count; ++i)
            if (l.name == kSiteNames[i]) p.sites[i] = {true, l.bounds, l.height};
}

// You start on the bank, and the Barrage is at the other end.
void readEnds(Places& p, const RaidLand& land) {
    const RaidLand::Sea sea = land.sea();
    p.toBarrage = land.start().position.z < sea.middle.y ? 1.0f : -1.0f;
    p.shore = sea.middle.y - 0.5f * p.toBarrage * sea.size.y;
    p.horn = {sea.middle.x, kHornHigh, sea.middle.y + 0.5f * p.toBarrage * sea.size.y};
}

void readRooms(Places& p, const FlatsLand& land) {
    for (const SiteFile& file : land.files())
        for (const SiteFile::Room& r : file.rooms) p.rooms.push_back({r.name, r.lo, r.hi, spaceOf(r)});
}

// The horns are in the long house over the turbine mouths, which the Barrage has in its middle.
void readBarrage(Places& p) {
    float x = 0.0f, face = p.horn.z;
    int mouths = 0;
    for (const Places::Room& r : p.rooms)
        if (r.name.starts_with("Turbine mouth")) x += 0.5f * (r.lo.x + r.hi.x), face = std::min(face, r.lo.z), ++mouths;
    p.horn = {mouths ? x / static_cast<float>(mouths) : p.horn.x, kHoistHouse, face};
}

void hangSpeakers(Places& p, const FlatsLand& land) {
    for (const Hang& h : kHangs)
        if (const SiteFile* file = land.site(kSiteKeys[h.site]))
            if (const std::optional<vec3> at = hangsAt(*file, h)) p.speakers.push_back({h.line, h.site, *at, h.when});
}

} // namespace

// --- Places -------------------------------------------------------------------------------------

const char* spaceName(Space s) {
    constexpr const char* names[] = {"open", "roof", "small room", "tunnel", "hall", "hull"};
    return names[static_cast<size_t>(s)];
}

RaidPlaces RaidPlaces::of(const RaidLand& land) {
    RaidPlaces p;
    readSites(p, land);
    readEnds(p, land);
    if (const auto* flats = dynamic_cast<const FlatsLand*>(&land)) {
        readRooms(p, *flats);
        readBarrage(p);
        hangSpeakers(p, *flats);
    } else if (std::string(land.key()) == kGreyLand) {
        p.speakers = greySpeakers();
    }
    findWrecks(p);
    return p;
}

float RaidPlaces::nearEnd(size_t site) const { return std::min(down(sites[site].bounds.min.y), down(sites[site].bounds.max.y)); }
float RaidPlaces::farEnd(size_t site) const { return std::max(down(sites[site].bounds.min.y), down(sites[site].bounds.max.y)); }
float RaidPlaces::share(float z) const { return math::saturate((z - shore) / (horn.z - shore)); }

const RaidPlaces::Room* RaidPlaces::roomAt(const vec3& p) const {
    const Room* best = nullptr;
    float least = 0.0f;
    for (const Room& r : rooms) {
        if (glm::any(glm::lessThan(p, r.lo)) || glm::any(glm::greaterThan(p, r.hi))) continue;
        const vec3 size = r.hi - r.lo;
        if (const float all = size.x * size.y * size.z; !best || all < least) best = &r, least = all;
    }
    return best;
}

Space RaidPlaces::spaceAt(const vec3& p, bool roofed) const {
    const Room* room = roomAt(p);
    return room ? room->space : roofed ? Space::Roof : Space::Open;
}

float RaidPlaces::outside(size_t site, const vec3& p) const {
    const vec2 at(p.x, p.z);
    return glm::distance(at, glm::clamp(at, sites[site].bounds.min, sites[site].bounds.max));
}

// --- Rules --------------------------------------------------------------------------------------

namespace {

std::vector<Soundscape::Air> bedsAt(const Places& places, const vec3& feet, bool indoors) {
    std::vector<Soundscape::Air> out;
    for (const Bed& b : kBeds) {
        const Places::Site& s = places.sites[b.site];
        if (!s.there) continue;
        const float level = math::saturate(1.0f - places.outside(b.site, feet) / kOverTheEdge) * (indoors ? 1.0f : b.open);
        if (level > 0.0f) out.push_back({b.name, level});
    }
    return out;
}

// The flats are under all of it, fainter through a roof.
float flatsUnder(const std::vector<Soundscape::Air>& beds, bool indoors) {
    float own = 0.0f;
    for (const Soundscape::Air& a : beds) own = std::max(own, a.level);
    return (1.0f - 0.6f * own) * (indoors ? 0.45f : 1.0f);
}

} // namespace

std::vector<Soundscape::Air> RaidSounds::airAt(const RaidPlaces& places, const vec3& feet, const vec3& eye, float water, Phase phase, bool indoors) {
    std::vector<Soundscape::Air> out = bedsAt(places, feet, indoors);
    const float flats = flatsUnder(out, indoors);
    if (phase == Phase::Ebb) out.push_back({"amb_flats_ebb", flats});
    else if (phase == Phase::Slack) out.push_back({"amb_flats_slack", flats});
    else {
        out.push_back({"amb_flats_slack", 0.3f * flats});
        out.push_back({"amb_flood_roar", kRoarShare * roarAt(places, feet, indoors)});
        const float above = math::saturate((feet.y - water - 0.5f) / 4.0f); // the sea's edge comes up the slope to you
        out.push_back({"amb_flood_near", (1.0f - above) * (indoors ? 0.5f : 1.0f)});
    }
    if (eye.y < water - 0.05f) {
        for (Soundscape::Air& a : out) a.level *= 0.1f;
        out.push_back({"amb_underwater", 1.0f});
    }
    return out;
}

RaidSounds::Sky RaidSounds::skyOf(const SkyLook& look) {
    return {math::saturate((glm::length(look.wind) - kStill) / (kGale - kStill)), math::saturate(look.rain)};
}

std::vector<Soundscape::Air> RaidSounds::weatherAt(const RaidPlaces& places, const vec3& feet, const Sky& sky, Space space) {
    const float strong = glm::smoothstep(0.2f, 0.9f, sky.wind);
    const float light = math::lerp(0.55f, 1.0f, math::saturate(sky.wind / 0.25f)) * (1.0f - 0.65f * strong);
    const float heavy = glm::smoothstep(kPouring, kDownpour, sky.rain), rain = math::saturate(sky.rain / 0.5f);
    const float shore = places.share(feet.z), surf = 0.1f + 0.9f * shore * shore; // the sea is behind the Barrage
    std::vector<Soundscape::Air> out;
    const auto add = [&](const char* name, float level) {
        if (level > 0.0f) out.push_back({name, level});
    };
    if (space == Space::Open || space == Space::Roof) { // a roof without walls keeps the rain off and nothing else
        const float dry = space == Space::Roof ? 0.4f : 1.0f;
        add("amb_wind_light", light);
        add("amb_wind_strong", strong);
        add("amb_rain_flats", rain * (1.0f - heavy) * dry);
        add("amb_squall", heavy * dry);
        add("amb_surf_far", surf * (1.0f - 0.5f * std::max(strong, rain)));
        if (space == Space::Roof) add("amb_rain_roof", rain);
        return out;
    }
    const float deep = space == Space::Tunnel ? 0.5f : 1.0f; // less of the sky gets in
    add("amb_wind_inside", math::lerp(0.2f, 1.0f, sky.wind) * deep);
    add("amb_wind_strong", kThroughWalls * strong * deep);
    add("amb_rain_roof", rain * deep);
    add("amb_squall", 0.15f * heavy * deep);
    add("amb_surf_far", 0.15f * surf);
    return out;
}

std::vector<Soundscape::Point> RaidSounds::pointsAt(const RaidPlaces& places, const vec3& feet, const Sky& sky, Space space, bool hunted) {
    using Point = Soundscape::Point;
    std::vector<Point> out;
    const float wind = sky.wind, still = 1.0f - wind;
    if (space == Space::Open || space == Space::Roof) {
        out.push_back({"amb_wind_gust", math::lerp(14.0f, 5.0f, wind), math::lerp(32.0f, 12.0f, wind), 14.0f, 35.0f, math::lerp(0.5f, 1.0f, wind)});
        out.push_back({"flats_creak", 45.0f, 100.0f, 25.0f, 40.0f});
        if (wind < kMudTalks && sky.rain < 0.2f) out.push_back({"flats_mud_pop", 3.0f, 11.0f, 3.0f, 12.0f, 1.0f - 0.6f * wind / kMudTalks, 0.1f});
        if (!hunted && wind < 0.75f && sky.rain < 0.5f) out.push_back({"flats_bird", math::lerp(45.0f, 14.0f, still), math::lerp(100.0f, 38.0f, still), 25.0f, 60.0f, 1.0f, 8.0f});
        // Out on the bare ground, from the nearest of the company's halls.
        size_t from = Places::Count;
        for (const size_t i : kPowered)
            if (places.sites[i].there && (from == Places::Count || places.outside(i, feet) < places.outside(from, feet))) from = i;
        if (from != Places::Count && places.outside(from, feet) > 0.0f) {
            const Zone& b = places.sites[from].bounds;
            out.push_back({"flats_power", 35.0f, 90.0f, 40.0f, 60.0f, 1.0f, 10.0f, vec3(0.5f * (b.min.x + b.max.x), feet.y, 0.5f * (b.min.y + b.max.y))});
        }
        const auto wreck = std::min_element(places.wrecks.begin(), places.wrecks.end(), [&](const vec3& a, const vec3& b) { return glm::distance(a, feet) < glm::distance(b, feet); });
        if (wreck != places.wrecks.end() && glm::distance(*wreck, feet) < kWreckNear)
            out.push_back({"wreck_rattle", math::lerp(24.0f, 4.0f, wind), math::lerp(50.0f, 11.0f, wind), kWreckNear, kWreckNear, math::lerp(0.45f, 1.0f, wind), 3.0f, *wreck});
        return out;
    }
    std::optional<AABB> walls;
    if (const Places::Room* room = places.roomAt(feet + vec3(0.0f, 1.0f, 0.0f))) {
        const vec3 in = glm::min(vec3(0.3f), 0.4f * (room->hi - room->lo));
        walls = AABB{room->lo + in, room->hi - in};
    }
    const float wet = space == Space::Tunnel ? 0.6f : 1.0f; // times the wait
    out.push_back({"room_drip", 2.5f * wet, math::lerp(11.0f, 5.0f, sky.rain) * wet, 3.0f, 12.0f, 1.0f, 0.2f, {}, walls});
    out.push_back({"room_groan", math::lerp(30.0f, 16.0f, wind), math::lerp(75.0f, 40.0f, wind), 8.0f, 25.0f, 1.0f, 4.0f, {}, walls});
    const bool powered = std::any_of(std::begin(kPowered), std::end(kPowered), [&](size_t i) { return places.sites[i].there && places.outside(i, feet) <= 0.0f; });
    if (powered && space != Space::Hull) out.push_back({"room_wakes", 12.0f, 34.0f, 5.0f, 18.0f, 1.0f, 2.5f, {}, walls});
    return out;
}

float RaidSounds::roarAt(const RaidPlaces& places, const vec3& feet, bool indoors) {
    return (0.5f + 0.5f * places.share(feet.z)) * flatsUnder(bedsAt(places, feet, indoors), indoors);
}

vec3 RaidSounds::boatFrom(const RaidPlaces& places, const vec3& board) {
    const float out = std::min(places.down(board.z) + kBoatFrom, places.down(places.horn.z));
    return {board.x - 12.0f, board.y, places.toBarrage * out};
}

// PLACEHOLDERS, from what such rooms usually measure, not tried by ear yet. Concrete is dark, steel is bright.
ReverbParams RaidSounds::echoOf(Space space) {
    switch (space) {
    case Space::Open: return {.decay = 1.0f, .wet = 0.0f, .damping = 0.5f};
    case Space::Roof: return {.decay = 0.7f, .wet = 0.06f, .damping = 0.6f};
    case Space::Small: return {.decay = 0.9f, .wet = 0.14f, .damping = 0.6f};
    case Space::Tunnel: return {.decay = 2.6f, .wet = 0.24f, .damping = 0.7f};
    case Space::Hall: return {.decay = 3.6f, .wet = 0.22f, .damping = 0.75f};
    case Space::Hull: return {.decay = 2.0f, .wet = 0.22f, .damping = 0.25f};
    }
    return {};
}

Sounds::Tail RaidSounds::tailOf(Space space) {
    switch (space) {
    case Space::Open:
    case Space::Roof: return Sounds::Tail::Open;
    case Space::Small: return Sounds::Tail::Small;
    case Space::Tunnel: return Sounds::Tail::Tunnel;
    case Space::Hall: return Sounds::Tail::Hall;
    case Space::Hull: return Sounds::Tail::Hull;
    }
    return Sounds::Tail::Open;
}

bool RaidSounds::goodReturn(const Things& home) {
    return static_cast<size_t>(std::count_if(home.begin(), home.end(), [](const Thing& t) { return t.stack.found() > 0; })) >= kGoodReturnStacks;
}

std::vector<std::string> RaidSounds::names() {
    std::vector<std::string> all{"amb_flats_slack", "amb_flats_ebb", "amb_squall", "amb_flood_near", "amb_flood_roar", "amb_underwater", "water_rise", "sea_down", "skip_call", "skip_winch", "skip_arrive",
                                 "buoy_bell", "boat_engine", "boat_arrive", "boat_come", "boat_wait", "boat_heavy", "boat_last", "boat_away", "hatch_open", "hatch_close", "gate_walk", "pack_open",
                                 "ui_deny", "tail_indoor", "radio_ebb_ponds", "radio_ebb_outfall", "radio_slack", "radio_case", "radio_home_good", "radio_home_plain", "radio_home_empty",
                                 "radio_home_lost", "music_walk_out", "music_band"};
    for (const Bed& b : kBeds) all.push_back(b.name);
    for (const char* n : kWeather) all.push_back(n);
    for (const char* n : kPoints) all.push_back(n);
    for (const Barrage& h : kHorns) all.insert(all.end(), {h.horn, h.line});
    for (const Hang& s : kHangs) all.push_back(s.line);
    for (const char* n : kOut) all.push_back(n);
    for (const char* n : kEdge) all.push_back(n);
    for (const char* n : kBack) all.push_back(n);
    for (const char* n : kChat) all.push_back(n);
    return all;
}

// --- One-shots ----------------------------------------------------------------------------------

float RaidSounds::lasts(Soundscape& scape, const std::string& name) {
    const SoundRef s = scape.bank().first(name);
    return s ? s->durationSeconds() : 0.0f;
}

VoiceId RaidSounds::play(Audio& audio, Soundscape& scape, const std::string& name, const vec3& at, How how) {
    played.push_back(name);
    const SoundGroup& g = scape.bank().group(name);
    if (g.empty() || scape.volume() <= 0.0f) return kNoVoice;
    const SoundSpec* s = scape.bank().find(name);
    PlayParams p;
    p.volume = s->volume * scape.volume();
    p.minDistance = s->nearest;
    p.maxDistance = s->farthest;
    p.dopplerFactor = 0.0f;
    p.priority = 190;
    p.occlusion = how == How::Thing || how == How::Speaker;
    switch (how) {
    case How::Horn: // from all of the Barrage, and heard in every corner
        p.spread = 0.6f;
        p.airAbsorption = 0.2f;
        p.priority = 248;
        break;
    case How::Speaker:
    case How::Boatman: p.bus = Bus::Voice, p.priority = 235; break;
    case How::Page:
        p.spatial = false;
        p.volume *= 0.6f;
        return audio.play(g, p);
    case How::Thing: break;
    }
    return audio.play3D(g, at, p);
}

// --- A raid begins, goes on and ends ------------------------------------------------------------

void RaidSounds::arrive(Audio& audio, Soundscape& scape, const RaidGame& game, const RaidLand& land) {
    m_places = RaidPlaces::of(land);
    m_space = Space::Open;
    const Raid& raid = *game.raid();
    Radio& radio = scape.radio();
    const bool beyond = outOfReach(m_places, game.sim().motor().feet().z);
    const bool fresh = raid.seconds() < 1.0;
    m_told.clear();
    m_later.clear();
    m_boatLines.clear();
    for (const VoiceId v : {m_log, m_boatman}) audio.stop(v, 0.2f);
    m_log = m_boatman = kNoVoice;
    m_rides.assign(raid.exits(), {});
    m_hornLine.clear();
    m_home.clear();
    m_band = false;
    m_bandLeft = 0.0f;
    m_waterArmed = false; // it has to be away from you before it can come
    m_waterWait = 0.0f;
    m_walkingOut = fresh;
    m_walked = m_lookIn = 0.0f;
    m_logIn = 4.0f;

    scape.setGreets(false);
    radio.silence(audio);
    if (fresh || raid.number() != m_number) {
        m_rng.seed(static_cast<u32>(raid.number()) * 7919u + 1u);
        radio.reset();
        m_logSaid.assign(m_places.speakers.size(), false);
        m_chat.assign(std::begin(kChat), std::end(kChat));
        std::shuffle(m_chat.begin(), m_chat.end(), m_rng);
    }
    m_number = raid.number();
    m_chatIn = random(kChatLeast, kChatMost);
    m_edgeDone = beyond;
    radio.setInReach(this->radio && !beyond);
    if (raid.lockdown()) return;
    if (fresh) {
        radio.sayOnce(kOut[static_cast<size_t>(random(0.0f, 2.999f))]);
        return;
    }
    // What was news before you stopped is none now.
    if (raid.phase() != Phase::Ebb || raid.water() < m_places.sites[Places::Ponds].height) radio.leaveOut("radio_ebb_ponds");
    if (raid.phase() != Phase::Ebb || raid.water() < m_places.sites[Places::Outfall].height) radio.leaveOut("radio_ebb_outfall");
    radio.leaveOut("radio_case");
}

void RaidSounds::ended(Audio& audio, Soundscape& scape, const RaidGame& game) {
    const Raid& raid = *game.raid();
    const RaidResult& r = raid.result();
    const vec3 feet = game.sim().motor().feet();
    m_later.clear();
    m_boatLines.clear();
    m_hornLine.clear();
    m_walkingOut = false;
    audio.stop(m_log, 0.3f);
    scape.radio().silence(audio);
    scape.radio().setInReach(radio); // at home it does
    const Things home = game.carried().read(r.home).value_or(Things{});
    m_band = r.how == RaidEnd::Left && goodReturn(home);
    if (r.how != RaidEnd::Left) {
        if (r.how == RaidEnd::Sea) {
            play(audio, scape, "sea_down", feet, How::Page);
        } // Down has its own sound already: Fx::PlayerDown
        // "It'll turn up on the wrack line" is only true when there is a pack to find.
        m_home = r.pack ? "radio_home_lost" : "radio_home_empty";
        m_homeIn = 1.0f;
        return;
    }
    m_home = m_band ? "radio_home_good" : std::any_of(home.begin(), home.end(), [](const Thing& t) { return t.stack.found() > 0; }) ? "radio_home_plain" : "radio_home_empty";
    m_homeIn = 1.2f;
    for (size_t i = 0; i < raid.exits(); ++i) {
        const ExitPlace& p = raid.place(i);
        if (p.name != r.exit) continue;
        switch (p.kind) {
        case ExitKind::Gate:
            play(audio, scape, "gate_walk", p.at + vec3(0.0f, 1.5f, 0.0f), How::Thing);
            m_homeIn = lasts(scape, "gate_walk");
            break;
        case ExitKind::Hoist:
        case ExitKind::Skip:
            m_rides[i].leaving = kSkipGoes;
            m_homeIn = 2.0f;
            break;
        case ExitKind::Boat:
            m_rides[i].leaving = kBoatGoes;
            audio.stop(m_boatman, 0.1f);
            m_boatman = play(audio, scape, "boat_away", raid.afloat(p.board) + vec3(0.0f, 1.5f, 0.0f), How::Boatman);
            m_homeIn = lasts(scape, "boat_away") + 0.6f;
            break;
        case ExitKind::Breach:
        case ExitKind::Hatch: {
            const float open = lasts(scape, "hatch_open");
            later("hatch_close", p.at, open);
            m_homeIn = open + lasts(scape, "hatch_close") + 0.4f;
            break;
        }
        }
    }
}

void RaidSounds::events(Audio& audio, Soundscape& scape, const RaidGame& game) {
    const Raid& raid = *game.raid();
    bool horn = false;
    // Several boats and skips can be about: the one an event is of is the nearest.
    const auto exitAt = [&](const vec3& at) {
        size_t best = 0;
        for (size_t i = 1; i < raid.exits(); ++i)
            if (glm::distance(raid.place(i).board, at) < glm::distance(raid.place(best).board, at)) best = i;
        return best;
    };
    for (const RaidEvent& e : m_told) {
        const vec3 mouth = e.at + vec3(0.0f, 1.5f, 0.0f);
        switch (e.type) {
        case RaidFx::PhaseBegins:
            if (e.text == phaseName(Phase::Slack)) scape.radio().sayOnce("radio_slack");
            break;
        case RaidFx::News: // PLACEHOLDER: only the radio's click; nobody has spoken the lines yet
            if (e.device != Device::Count) {
                constexpr const char* effects[] = {"pack_open", "skip_call", "radio_open", "crate_tip", "hatch_open",
                                                   "gate_walk", "gate_walk", "debris_fall"};
                play(audio, scape, effects[static_cast<size_t>(e.device)], e.at, How::Thing);
                if (e.device == Device::Return && raid.ready(Device::Press)) play(audio, scape, "skip_call", e.at, How::Thing);
            } else if (raid.lockdown() && e.noise > 0.0f) play(audio, scape, "skip_call", mouth, How::Thing);
            else if (e.noise > 0.0f) {
                play(audio, scape, "crate_tip", e.at, How::Thing);
                play(audio, scape, "debris_fall", e.at, How::Thing);
            } else play(audio, scape, "radio_open", e.at, How::Page);
            break;
        case RaidFx::Horn: horn = true; break;
        case RaidFx::SkipCalled: play(audio, scape, "skip_call", e.at + vec3(0.0f, 1.3f, 0.0f), How::Thing); break;
        case RaidFx::Winch: break; // for the machines; you hear it run all the time
        case RaidFx::CarHere: play(audio, scape, "skip_arrive", mouth, How::Thing); break;
        case RaidFx::CarGone: m_rides[exitAt(e.at)].leaving = kSkipGoes; break;
        case RaidFx::BellRung: play(audio, scape, "buoy_bell", e.at + vec3(0.0f, 1.9f, 0.0f), How::Thing); break;
        case RaidFx::BoatHere: {
            const size_t i = exitAt(e.at);
            m_rides[i].waited = m_rides[i].heavy = false;
            play(audio, scape, "boat_arrive", e.at, How::Thing);
            const bool last = raid.window(i).from >= kNever; // no ring brings another one
            later(last ? "boat_last" : "boat_come", mouth, 1.4f, How::Boatman);
            break;
        }
        case RaidFx::BoatGone: m_rides[exitAt(e.at)].leaving = kBoatGoes; break;
        case RaidFx::HatchOpened: play(audio, scape, "hatch_open", e.at, How::Thing); break;
        case RaidFx::PackTaken: play(audio, scape, "pack_open", e.at, How::Thing); break;
        case RaidFx::Refused: play(audio, scape, "ui_deny", e.at, How::Page); break;
        case RaidFx::Left:
        case RaidFx::Down:
        case RaidFx::SeaTook: ended(audio, scape, game); break;
        }
    }
    m_told.clear();
    if (!horn || raid.ended()) return;
    // The event doesn't say which horn it is, the clock does. After a jump only the last one sounds.
    const RaidTimes& t = raid.times();
    size_t i = 0;
    for (const float at : {t.lastWaterFrom, t.lastHorn})
        if (raid.seconds() >= static_cast<double>(at)) ++i;
    play(audio, scape, kHorns[i].horn, m_places.horn, How::Horn);
    m_hornLine = kHorns[i].line;
    m_hornIn = std::max(lasts(scape, kHorns[i].horn) - 1.0f, 0.0f); // over its echo
}

// --- What there is all the time -----------------------------------------------------------------

void RaidSounds::air(Soundscape& scape, const RaidGame& game, Place place, const vec3& eye) {
    const Raid* raid = game.raid();
    if (place == Place::Menu || !raid) {
        scape.setAir({{"amb_flats_ebb", 1.0f}}); // the sea is going out while you choose
    } else if (place == Place::Over) {
        scape.setAir({{"amb_flats_slack", 1.0f}});
    } else if (raid->ended()) { // the moment before the last page: it closes over you, or fades
        if (raid->result().how == RaidEnd::Sea) scape.setAir({{"amb_underwater", 1.0f}}, 0.3f);
        else scape.setAir({{"amb_underwater", 0.5f}, {"amb_flats_slack", 0.2f}}, 1.0f);
    } else {
        const float water = raid->water();
        const bool under = eye.y < water - 0.05f, was = scape.air("amb_underwater") > 0.0f;
        const vec3 feet = game.sim().motor().feet();
        std::vector<Soundscape::Air> all = airAt(m_places, feet, eye, water, raid->phase(), indoors());
        const float kept = under ? 0.06f : 1.0f;
        for (Soundscape::Air& a : all) // the wind takes the small sounds of the open ground with it
            if (std::string(a.name).starts_with("amb_flats_")) a.level *= 1.0f - 0.7f * std::max(m_sky.wind, m_sky.rain);
        for (Soundscape::Air a : weatherAt(m_places, feet, m_sky, m_space)) all.push_back({a.name, a.level * kept});
        scape.setAir(std::move(all), under || was ? 0.35f : 2.5f);
    }
}

bool RaidSounds::machineSeen(const RaidGame& game) const {
    const CameraPose c = game.sim().camera(1.0f);
    for (const auto& r : game.sim().robots()) {
        if (r->dead()) continue;
        if (r->mood() == Mood::Hostile) return true;
        const vec3 to = r->position() + vec3(0.0f, 1.0f, 0.0f) - c.eye;
        const float d = glm::length(to);
        if (d < 0.1f || d > kMachineSeen || glm::dot(to / d, c.forward()) < 0.8f) continue;
        if (!game.sim().physics().raycast(Ray{c.eye, to / d}, d - 0.1f, kLayerWorld)) return true;
    }
    return false;
}

void RaidSounds::music(Soundscape& scape, const RaidGame& game, Place place, float dt) {
    if (place == Place::Playing && m_walkingOut) {
        m_walked += dt;
        m_lookIn -= dt;
        if (m_walked > kThemeLongest || m_places.down(game.sim().motor().feet().z) > m_places.farEnd(Places::Causeway)) m_walkingOut = false;
        else if (m_lookIn <= 0.0f) {
            m_lookIn = 0.25f;
            if (machineSeen(game)) m_walkingOut = false;
        }
    }
    if (place == Place::Menu) {
        m_band = false;
        m_bandLeft = 0.0f;
    } else if (place == Place::Over) {
        // First High Staithe sends for the band, then it plays once through.
        if (m_band && m_home.empty() && !scape.radio().talking() && scape.radio().waiting() == 0) {
            m_band = false;
            m_bandLeft = lasts(scape, "music_band");
        } else {
            m_bandLeft = std::max(m_bandLeft - dt, 0.0f);
        }
    }
    const bool theme = place == Place::Menu || (m_walkingOut && place != Place::Over);
    scape.setMusic(theme ? "music_walk_out" : m_bandLeft > 0.2f ? "music_band" : "", scape.music() == "music_band" ? 0.5f : place == Place::Menu ? 1.5f : kMusicOut);
}

void RaidSounds::loops(Soundscape& scape, const RaidGame& game, float dt) {
    std::vector<Soundscape::Loop> all;
    rides(all, scape, game, dt);
    // The flood's roar is all around you (airAt), and once more from the side of the Barrage.
    const Raid& raid = *game.raid();
    const vec3 feet = game.sim().motor().feet();
    const vec3 ear = feet + vec3(0.0f, 1.7f, 0.0f);
    if (!raid.ended() && rising(raid.phase()) && ear.y > raid.water()) {
        const float ahead = std::min(kRoarAhead, std::max(m_places.down(m_places.horn.z) - m_places.down(ear.z), 0.0f));
        all.push_back({kRoarKey, "amb_flood_roar", ear + vec3(0.0f, 0.0f, m_places.toBarrage * ahead), kRoarShare * roarAt(m_places, feet, indoors())});
    }
    scape.setLoops(std::move(all));
}

void RaidSounds::rides(std::vector<Soundscape::Loop>& loops, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    for (size_t i = 0; i < raid.exits() && i < m_rides.size(); ++i) {
        const ExitPlace& p = raid.place(i);
        const bool skip = p.kind == ExitKind::Skip || p.kind == ExitKind::Hoist;
        if (!skip && p.kind != ExitKind::Boat) continue;
        const Raid::Exit& e = raid.exit(i);
        Ride& ride = m_rides[i];
        const bool runs = !raid.ended();
        const bool coming = runs && e.state == Raid::ExitState::Coming, here = runs && e.state == Raid::ExitState::Here;
        ride.leaving = coming || here ? 0.0f : std::max(ride.leaving - dt, 0.0f);
        const float left = ride.leaving / (skip ? kSkipGoes : kBoatGoes);
        if (skip) {
            // The winch stands at the foot of the mast, or where the ground's file has it.
            const vec3 winch = p.winch ? raid.afloat(*p.winch) + vec3(0.0f, 1.0f, 0.0f) : raid.afloat(p.board) + vec3(3.4f, 3.0f, 0.0f);
            if (coming || left > 0.0f) loops.push_back({p.name, "skip_winch", winch, coming ? 1.0f : std::min(2.0f * left, 1.0f)});
        } else if (coming) {
            const float wait = std::max(raid.times().boatWait, 0.1f);
            loops.push_back({p.name, "boat_engine", boatAt(m_places, raid, i, 1.0f - static_cast<float>(e.comes - raid.seconds()) / wait)});
        } else if (here) {
            loops.push_back({p.name, "boat_engine", boatAt(m_places, raid, i, 1.0f), 0.5f}); // idling
        } else if (left > 0.0f) {
            loops.push_back({p.name, "boat_engine", boatAt(m_places, raid, i, left), std::min(3.0f * left, 1.0f)});
        }
        if (here && !skip) {
            const vec3 mouth = raid.afloat(p.board) + vec3(0.0f, 1.5f, 0.0f);
            const Pack& pack = game.loot().pack;
            const bool near = glm::distance(game.sim().motor().feet(), mouth) < 9.0f;
            if (!ride.heavy && near && pack.carries > 0.0f && game.loot().carried() > kHeavyPack * pack.carries) {
                ride.heavy = true;
                later("boat_heavy", mouth, 0.0f, How::Boatman);
            } else if (!ride.waited && !near && e.goes - raid.seconds() < 9.0) {
                ride.waited = true;
                later("boat_wait", mouth, 0.0f, How::Boatman);
            }
        }
    }
}

void RaidSounds::waterRises(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    const PlayerMotor& body = game.sim().motor();
    const float over = body.feet().y - raid.water();
    m_waterWait = std::max(m_waterWait - dt, 0.0f);
    if (over > kWaterClear) m_waterArmed = true;
    if (!m_waterArmed || !rising(raid.phase()) || over > kWaterNear) return;
    m_waterArmed = false; // also when you fall or run into it: that has its own splash
    if (over < -0.3f || !body.grounded() || m_waterWait > 0.0f) return;
    m_waterWait = kWaterWait;
    play(audio, scape, "water_rise", body.feet() + vec3(0.0f, -over, 2.5f * m_places.toBarrage), How::Thing);
}

// --- High Staithe -------------------------------------------------------------------------------

// "" when both have been said. The one that names Pumphouse Nine only where you can see it.
std::string RaidSounds::edgeLine(const Radio& radio, const vec3& feet) const {
    const Zone& b = m_places.sites[Places::Pumphouse].bounds;
    const bool beside = feet.x > b.min.x - kNearSite && feet.x < b.max.x + kNearSite;
    if (beside && !radio.said(kEdge[0])) return kEdge[0];
    return radio.said(kEdge[1]) ? "" : kEdge[1];
}

void RaidSounds::reach(Radio& radio, const vec3& feet) {
    if (!m_places.sites[Places::Pumphouse].there) return;
    const float at = m_places.down(feet.z), first = m_places.nearEnd(Places::Pumphouse), last = m_places.farEnd(Places::Pumphouse);
    if (at < first - kBackIn) m_edgeDone = false; // on the way out again
    if (radio.inReach()) {
        if (!m_edgeDone && at > first + kEdgeSaid) {
            const std::string line = edgeLine(radio, feet);
            if (line.empty() || radio.sayOnce(line)) m_edgeDone = true;
        }
        const bool still = std::any_of(std::begin(kEdge), std::end(kEdge), [&](const char* l) { return radio.has(l); });
        if (at > last && (!still || at > last + kLineReaches)) radio.setInReach(false), m_edgeDone = true;
    } else if (at < last - kBackIn) {
        radio.setInReach(true);
        for (const char* l : kBack)
            if (radio.sayOnce(l)) break;
    }
}

void RaidSounds::radioLines(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    Radio& radio = scape.radio();
    const vec3 feet = game.sim().motor().feet();
    reach(radio, feet);
    if (!m_hornLine.empty()) {
        m_hornIn -= dt;
        if (m_hornIn > 0.0f) return; // nobody talks over the horn
        radio.sayOnce(m_hornLine, true);
        m_hornLine.clear();
    }
    if (raid.phase() == Phase::Ebb) {
        // Said once the ground there is out of the water.
        if (raid.water() < m_places.sites[Places::Ponds].height - 0.2f) radio.sayOnce("radio_ebb_ponds");
        if (raid.water() < m_places.sites[Places::Outfall].height - 0.2f) radio.sayOnce("radio_ebb_outfall");
    }
    const bool quiet = !radio.talking() && radio.waiting() == 0 && !audio.playing(m_log) && calm(game);
    if (quiet && !radio.said("radio_case"))
        for (const Loot::Case& c : game.loot().cases())
            if (c.sealed && c.piece == kSealedCase && glm::distance(c.spot.position, feet) < kCaseNear) {
                radio.sayOnce("radio_case");
                return;
            }
    m_chatIn -= dt;
    if (m_chatIn > 0.0f || m_chat.empty() || !quiet || raid.phase() == Phase::LastWater || game.sim().health() < 0.5f * game.sim().tuning().health.health) return;
    if (radio.sayOnce(m_chat.back())) {
        m_chat.pop_back();
        m_chatIn = random(kChatLeast, kChatMost);
    }
}

// --- The company's announcements ----------------------------------------------------------------

void RaidSounds::speakersSay(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    const bool peace = calm(game);
    if (audio.playing(m_log)) { // out of the way of the machines' own warnings
        if (const SoundSpec* s = scape.bank().find(m_logName)) audio.setVoiceVolume(m_log, s->volume * scape.volume() * (peace ? 1.0f : 0.35f));
        return;
    }
    m_logIn = std::max(m_logIn - dt, 0.0f);
    if (m_logIn > 0.0f || !peace || scape.radio().talking() || scape.radio().waiting() > 0 || !m_hornLine.empty()) return;
    const vec3 feet = game.sim().motor().feet();
    for (size_t i = 0; i < m_places.speakers.size(); ++i) {
        const RaidPlaces::Speaker& s = m_places.speakers[i];
        const vec3& at = s.at;
        if (m_logSaid[i] || glm::distance(at, feet) > kSpeakerNear || raid.water() > at.y) continue;
        if (s.when == When::Slack && raid.phase() != Phase::Slack) continue;
        if (s.when == When::Flood && !rising(raid.phase())) continue;
        m_logSaid[i] = true;
        m_logIn = kBetweenLogs;
        m_logName = s.line;
        m_log = play(audio, scape, s.line, at, How::Speaker);
        return;
    }
}

// --- Every frame --------------------------------------------------------------------------------

void RaidSounds::update(Audio& audio, Soundscape& scape, const RaidGame& game, Place place, const vec3& eye, float dt) {
    if (game.map().lockdown) {
        const vec3 feet = game.sim().motor().feet();
        m_space = m_places.spaceAt(eye, scape.indoors());
        auto weather = weatherAt(m_places, feet, m_sky, m_space);
        std::erase_if(weather, [](const auto& a) { return std::string_view(a.name) == "amb_surf_far"; });
        scape.setAir(std::move(weather));
        if (game.raid() && !m_rides.empty()) events(audio, scape, game);
        music(scape, game, place, dt);
        return;
    }
    if (place == Place::Menu || !game.raid() || m_rides.size() != game.raid()->exits()) {
        m_told.clear();
        m_later.clear();
        m_boatLines.clear();
        m_home.clear();
        m_space = Space::Open;
        audio.stop(m_boatman, 0.2f);
        audio.stop(m_log, 0.2f);
        scape.setLoops({});
        music(scape, game, Place::Menu, dt);
        air(scape, game, Place::Menu, eye);
        return;
    }
    m_space = place == Place::Over ? Space::Open : m_places.spaceAt(game.sim().motor().feet() + vec3(0.0f, 1.0f, 0.0f), scape.indoors());
    events(audio, scape, game);
    air(scape, game, place, eye);
    if (place != Place::Paused) {
        loops(scape, game, dt);
        for (Later& l : m_later) l.in -= dt;
        for (const Later& l : m_later)
            if (l.in <= 0.0f) {
                if (l.how == How::Boatman) m_boatLines.push_back(l);
                else play(audio, scape, l.name, l.at, l.how);
            }
        std::erase_if(m_later, [](const Later& l) { return l.in <= 0.0f; });
        if (!m_boatLines.empty() && !audio.playing(m_boatman)) { // one thing at a time
            m_boatman = play(audio, scape, m_boatLines.front().name, m_boatLines.front().at, How::Boatman);
            m_boatLines.pop_front();
        }
    }
    if (game.raid()->ended()) scape.setPoints({});
    if (place == Place::Playing && !game.raid()->ended()) {
        const bool under = eye.y < game.raid()->water() - 0.05f;
        scape.setPoints(under ? std::vector<Soundscape::Point>{} : pointsAt(m_places, game.sim().motor().feet(), m_sky, m_space, !calm(game)));
        waterRises(audio, scape, game, dt);
        if (radio) radioLines(audio, scape, game, dt);
        speakersSay(audio, scape, game, dt);
    }
    if (place == Place::Over && !m_home.empty() && (m_homeIn -= dt) <= 0.0f) {
        scape.radio().say(m_home, true);
        m_home.clear();
    }
    music(scape, game, place, dt);
}

} // namespace wl
