#include "Raid.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {
// PLACEHOLDER. The mill contactor carries farther than the archive reader.
constexpr float kReaderNoise = 20.0f, kContactorNoise = 36.0f;
constexpr float kUpDown = 2.5f; // metres above or below a thing you can still use it from: a swimmer's feet hang low
std::string secondsText(double s) { return std::to_string(static_cast<int>(std::ceil(std::max(s, 0.0) - 1.0e-6))) + " s"; }
} // namespace

const char* phaseName(Phase p) {
    switch (p) {
    case Phase::Ebb: return "Ebb";
    case Phase::Slack: return "Slack water";
    case Phase::Flood: return "Flood";
    case Phase::LastWater: return "Last water";
    default: return "Over";
    }
}

Json toSave(const LostPack& p) { return {{"at", toSave(p.at)}, {"things", p.things}, {"raid", p.raid}}; }

bool fromSave(const Json& j, LostPack& out) {
    LostPack p;
    if (!j.is_object() || !fromSave(j, "at", p.at) || !fromSave(j, "raid", p.raid) || !j.contains("things") || !j["things"].is_array()) return false;
    p.things = j["things"];
    out = std::move(p);
    return true;
}

Raid::Raid(const RaidRules& rules, Difficulty difficulty, const RaidTide& tide, const RaidMap& map, Carried& carried, int number,
           std::optional<LostPack> pack)
    : m_rules(rules), m_t(rules.timesFor(difficulty)), m_difficulty(difficulty), m_tide(tide), m_map(map), m_carried(carried), m_number(number),
      m_pack(std::move(pack)), m_exits(map.exits.size()) {}

bool Raid::sendBoat(const std::string& exit) {
    for (size_t i = 0; i < m_map.exits.size(); ++i)
        if (m_map.exits[i].name == exit && m_map.exits[i].kind == ExitKind::Boat) return m_sent = static_cast<int>(i), true;
    return false;
}

bool Raid::sendCar(size_t i, float stays) {
    if (m_map.exits[i].kind != ExitKind::Skip || m_exits[i].state != ExitState::Idle || !open(i)) return false;
    constexpr double kDown = 3.0; // s: it is over the place already
    Exit& e = m_exits[i];
    e.state = ExitState::Coming;
    e.comes = m_seconds + kDown;
    e.goes = e.comes + static_cast<double>(stays);
    e.winch = m_seconds;
    e.test = true;
    return true;
}

Phase Raid::phaseAt(double s) const {
    return s < static_cast<double>(m_t.slackFrom)       ? Phase::Ebb
           : s < static_cast<double>(m_t.floodFrom)     ? Phase::Slack
           : s < static_cast<double>(m_t.lastWaterFrom) ? Phase::Flood
           : s < static_cast<double>(m_t.length)        ? Phase::LastWater
                                                        : Phase::Over;
}

double Raid::untilFlooded(float ground) const {
    if (lockdown()) return kNever;
    if (water() > ground) return 0.0;
    const double at = m_tide.reaches(ground, m_seconds);
    return at >= kNever ? kNever : std::max(at - m_seconds, 0.0);
}

// --- Exits ------------------------------------------------------------------------------------

double Raid::securityClose(const ExitPlace& p, double length) {
    if (p.kind == ExitKind::Hoist) return std::max(0.0, length - kHoistWait);
    if (p.kind == ExitKind::Breach || p.name == "South Trail") return length * kSouth;
    return p.name == "East Service" ? length * kEast : length;
}

Raid::Window Raid::window(size_t i) const {
    const ExitPlace& p = m_map.exits[i];
    const double length = static_cast<double>(m_t.length);
    Window w;
    if (p.shut) return w;
    if (lockdown()) {
        const Exit& e = m_exits[i];
        if (e.state == ExitState::Used) return {};
        const double closes = e.state == ExitState::Idle ? securityClose(p, length) : std::min(e.goes, length);
        if (m_seconds >= closes) return {};
        return {0.0, closes};
    }
    switch (p.kind) {
    case ExitKind::Hoist:
    case ExitKind::Breach: return {};
    case ExitKind::Gate: w = {0.0, std::min(m_tide.reaches(p.at.y, m_seconds), length)}; break;
    case ExitKind::Skip:
        if (m_exits[i].state != ExitState::Used) w = {static_cast<double>(m_t.skipFrom), static_cast<double>(m_t.skipTo)};
        break;
    case ExitKind::Boat:
        // The sea is deep enough at the very start as well, but no boat comes in on the ebb.
        // To the last moment a ring still brings one before the last boat leaves.
        w.from = m_tide.reaches(p.at.y + m_t.boatDepth, static_cast<double>(m_t.floodFrom));
        w.to = static_cast<double>(m_t.boatTo - m_t.boatWait);
        break;
    case ExitKind::Hatch: w = {0.0, length}; break;
    }
    if (w.from >= w.to || m_seconds >= w.to) return {};
    return w;
}

bool Raid::open(size_t i) const {
    const Window w = window(i);
    return m_seconds >= w.from && m_seconds < w.to;
}

std::string Raid::status(size_t i) const {
    const Exit& e = m_exits[i];
    if (e.obstructed) return "Clear the landing";
    if (e.state == ExitState::Coming) return "Comes in " + secondsText(e.comes - m_seconds);
    if (e.state == ExitState::Here) return "Here, leaves in " + secondsText(e.goes - m_seconds);
    if (e.state == ExitState::Used) return "Used";
    if (m_map.exits[i].shut) return "Out of order";
    const Window w = window(i);
    if (lockdown() && w.from >= kNever) return "Sealed";
    if (w.from >= kNever) return "Closed";
    if (m_seconds < w.from) return (sent(i) ? "Your boat is here at " : "Opens at ") + clockText(std::round(w.from));
    if (m_map.exits[i].kind == ExitKind::Hatch) return m_carried.count(kHatchKey) > 0 ? "Open with your key" : "Needs a hatch key";
    return "Open until " + clockText(std::round(w.to)); // the tide does not keep to whole seconds
}

bool Raid::near(const vec3& feet, const vec3& at, float distance) const {
    const vec3 p = afloat(at);
    return glm::length(vec2(feet.x - p.x, feet.z - p.z)) <= distance && std::abs(feet.y - p.y) <= kUpDown;
}

int Raid::usable(const vec3& feet) const {
    const bool pack = m_pack && near(feet, m_pack->at, m_t.reach);
    if (pack && !m_packTried) return -2;
    for (size_t i = 0; i < m_exits.size(); ++i) {
        const bool rests = m_exits[i].state == ExitState::Idle || m_exits[i].state == ExitState::Used; // Used: to say so
        const ExitPlace& p = m_map.exits[i];
        if (!rests || p.kind == ExitKind::Gate || !near(feet, p.at, m_t.reach)) continue;
        if (p.kind == ExitKind::Breach) {
            const vec3 delta = glm::angleAxis(-p.yaw, math::kUp) * (feet - p.at);
            if (std::abs(delta.x) > 0.50f || delta.z < -1.50f || delta.z > 0.05f || std::abs(delta.y) > 0.4f) continue;
        }
        if (p.kind == ExitKind::Hoist && (!near(feet, p.at, 0.91f) || std::abs(feet.y - p.at.y) > 0.48f)) continue;
        return static_cast<int>(i);
    }
    return pack ? -2 : -1;
}

Raid::Reach Raid::reach(const RaidPlayer& player) const {
    const int at = !player.alive || ended() ? -1 : usable(player.feet);
    if (at < 0) return {at == -2, {}};
    return {false, static_cast<size_t>(at)};
}

std::string Raid::objective() const {
    if (m_archive && m_relay) return "Archive secure  /  Mill online";
    if (m_archive) return "Archive secure  /  Leave before lockdown";
    return m_relay ? "Mill online  /  Leave before lockdown" : "Leave before lockdown";
}

const Raid::Station& Raid::station(Device d) {
    static constexpr Station stations[] = {
        {{105, 4.73f, -64.56f}, 4.08f, "Retrieve", "Lab archive"},
        {{-105, 5.4f, -69.75f}, 4.06f, "Throw", "Mill relay"},
        {{89, 10.67f, -63.45f}, 9.45f, "Turn", "Specimen dial"},
        {{121, 5.3f, -63.45f}, 4.08f, "Slide", "Specimen index"},
        {{100.5f, 5.3f, -52.45f}, 4.08f, "Pull", "Optics drawer"},
        {{-129, 5.28f, -70}, 4.06f, "Turn", "Intake"},
        {{-129, 10.02f, -59}, 8.8f, "Turn", "Return"},
        {{-117, 5.28f, -56.7f}, 4.06f, "Stroke", "Swage press"},
    };
    static_assert(std::size(stations) == static_cast<size_t>(Device::Count));
    return stations[static_cast<size_t>(d)];
}

WorkMotion Raid::control(Device d, bool moving) const {
    const int states[] = {m_archive, m_relay, m_single, m_double, m_optics, m_intake, m_return, m_pressed};
    const int value = states[static_cast<size_t>(d)];
    const int next = d == Device::Single || d == Device::Double ? value % 3 + 1 : 1 - value;
    return {d, station(d).anchor, 0, value, moving ? next : value};
}

bool Raid::ready(Device d) const {
    if (d == Device::Optics) return !m_optics && m_single == 2 && m_double == 3;
    if (d == Device::Press) return !m_pressed && m_charged;
    return true;
}

std::optional<Device> Raid::deviceAt(const vec3& feet) const {
    if (!lockdown() || ended()) return {};
    for (int i = 0; i < static_cast<int>(Device::Count); ++i) {
        const Device d = static_cast<Device>(i);
        if ((d == Device::Archive && m_archive) || (d == Device::Relay && m_relay) ||
            (d >= Device::Single && d <= Device::Optics && m_optics) || (d >= Device::Intake && m_pressed)) continue;
        const auto& site = station(d);
        const vec3 delta = feet - site.anchor;
        if (std::abs(feet.y - site.floor) < 0.55f && std::abs(delta.x) < 0.92f && delta.z > 0 && delta.z <= 1.95f) return d;
    }
    return {};
}

std::optional<vec3> Raid::terminal(const vec3& feet) const {
    if (auto d = deviceAt(feet)) return station(*d).anchor;
    return {};
}

std::string Raid::prompt(const RaidPlayer& player) const {
    if (!player.alive || ended()) return {};
    if (const auto d = deviceAt(player.feet)) return std::string(station(*d).verb) + " " + station(*d).name;
    const int at = usable(player.feet);
    if (at == -2) return "Take your lost pack";
    if (at < 0) return {};
    const auto i = static_cast<size_t>(at);
    const std::string& name = m_map.exits[i].name;
    if (!open(i)) return name + ": " + status(i);
    switch (m_map.exits[i].kind) {
    case ExitKind::Breach: return player.crouched ? "Crawl through " + name : "Crouch to enter " + name;
    case ExitKind::Hoist: return "Call " + name + ", " + secondsText(kHoistWait);
    case ExitKind::Skip: return "Call the skip, " + secondsText(static_cast<double>(m_t.skipWait));
    case ExitKind::Boat: return "Ring for the boat, " + secondsText(static_cast<double>(m_t.boatWait));
    case ExitKind::Hatch: return m_carried.count(kHatchKey) > 0 ? "Open the hatch and leave" : name + ": " + status(i);
    default: return {};
    }
}

void Raid::use(const vec3& feet, bool crouched) {
    if (const auto d = deviceAt(feet)) {
        const vec3 at = station(*d).anchor;
        if (!ready(*d)) {
            refuse(at, *d == Device::Press ? "No pressure" : "Drawer interlocked");
            return;
        }
        const auto motion = control(*d, true);
        float noise = 9;
        std::string line;
        switch (*d) {
        case Device::Archive: m_archive = true, noise = kReaderNoise, line = "Archive secured"; break;
        case Device::Relay: m_relay = true, noise = kContactorNoise, line = "Mill relay online"; break;
        case Device::Single: m_single = motion.after; break;
        case Device::Double: m_double = motion.after; break;
        case Device::Optics: m_optics = true, line = "Optics released"; break;
        case Device::Intake:
            m_intake = !m_intake;
            m_charged = false;
            noise = 24;
            if (m_return) line = "Pressure venting";
            break;
        case Device::Return:
            m_return = !m_return;
            m_charged = m_intake && m_return;
            noise = 28;
            line = m_charged ? "Accumulator charged" : "Pressure venting";
            break;
        case Device::Press: m_pressed = true, noise = 56, line = "Die released"; break;
        case Device::Count: return;
        }
        events.push_back({RaidFx::News, at, noise, line, *d});
        return;
    }
    const int at = usable(feet);
    if (at == -2) {
        Json left = m_carried.add(m_pack->things);
        const bool all = left.empty();
        events.push_back({RaidFx::PackTaken, m_pack->at, 0.0f, all ? "You have your lost pack back" : "Not all of your lost pack fits"});
        if (all) m_pack.reset();
        else m_pack->things = std::move(left), m_packTried = true;
        return;
    }
    if (at < 0) return;
    const auto i = static_cast<size_t>(at);
    const ExitPlace& p = m_map.exits[i];
    Exit& e = m_exits[i];
    if (!open(i)) {
        refuse(p.at, p.name + ": " + status(i));
        return;
    }
    if (p.kind == ExitKind::Breach) {
        if (!crouched) return refuse(p.at, "Crouch to enter");
        events.push_back({RaidFx::HatchOpened, p.at, 0.0f, {}});
        return finish(RaidEnd::Left, feet, p.name);
    }
    if (p.kind == ExitKind::Hatch) {
        if (!m_carried.useUp(kHatchKey)) {
            refuse(p.at, "You need a hatch key");
            return;
        }
        events.push_back({RaidFx::HatchOpened, p.at, 0.0f, {}});
        finish(RaidEnd::Left, feet, p.name);
        return;
    }
    if (p.kind == ExitKind::Hoist) {
        e.state = ExitState::Coming;
        e.comes = m_seconds + kHoistWait;
        e.goes = std::min(e.comes + kHoistStay, static_cast<double>(m_t.length));
        e.winch = m_seconds + m_t.winchEvery;
        events.push_back({RaidFx::SkipCalled, p.at, m_t.skipNoise, "North Hoist descending"});
        return;
    }
    const bool skip = p.kind == ExitKind::Skip;
    e.state = ExitState::Coming;
    e.comes = m_seconds + static_cast<double>(skip ? m_t.skipWait : m_t.boatWait);
    e.goes = e.comes + static_cast<double>(skip ? m_t.skipStays : m_t.boatStays);
    if (!skip) e.goes = std::min(e.goes, static_cast<double>(m_t.boatTo));
    e.winch = m_seconds + static_cast<double>(m_t.winchEvery);
    if (skip) events.push_back({RaidFx::SkipCalled, afloat(p.at), m_t.skipNoise, "The skip is on its way"});
    else events.push_back({RaidFx::BellRung, afloat(p.at), m_t.boatNoise, "A boat is on its way"});
}

void Raid::stepExit(size_t i, const vec3& feet) {
    const ExitPlace& p = m_map.exits[i];
    Exit& e = m_exits[i];
    if (p.kind == ExitKind::Gate) {
        const bool through = std::abs(feet.x - p.at.x) <= p.half.x && std::abs(feet.z - p.at.z) <= p.half.y && std::abs(feet.y - p.at.y) <= kUpDown;
        if (through && open(i)) finish(RaidEnd::Left, feet, p.name);
        return;
    }
    if (p.kind == ExitKind::Breach) return;
    const bool hoist = p.kind == ExitKind::Hoist;
    const bool skip = p.kind == ExitKind::Skip || hoist;
    if (sent(i) && e.state == ExitState::Idle && open(i)) {
        e.state = ExitState::Here;
        e.comes = m_seconds;
        e.goes = static_cast<double>(m_t.boatTo);
        events.push_back({RaidFx::BoatHere, afloat(p.board), 0.0f, "Your boat waits for you: " + p.name});
    }
    if (e.state == ExitState::Coming) {
        // Hold the cab above head height until the landing is clear. The raid clock keeps running.
        if (hoist && e.comes - m_seconds < 1.75 && std::abs(feet.x - p.board.x) < 1.26f &&
            std::abs(feet.z - p.board.z) < 1.23f && std::abs(feet.y - p.board.y) < 2.5f) {
            if (!e.obstructed) events.push_back({RaidFx::News, p.board, 0, "Stand clear of the hoist"});
            e.obstructed = true;
            e.winch = m_seconds + m_t.winchEvery;
            e.comes = m_seconds + 1.75;
            e.goes = std::min(e.comes + kHoistStay, static_cast<double>(m_t.length));
            if (e.comes >= e.goes) {
                e = {};
                e.state = ExitState::Used;
                events.push_back({RaidFx::CarGone, p.board, 0, "Hoist stopped for lockdown"});
            }
            return;
        }
        e.obstructed = false;
        while (skip && e.winch < std::min(m_seconds, e.comes)) {
            events.push_back({RaidFx::Winch, afloat(p.at), m_t.skipNoise, {}});
            e.winch += static_cast<double>(m_t.winchEvery);
        }
        if (m_seconds < e.comes) return;
        e.state = ExitState::Here;
        events.push_back({skip ? RaidFx::CarHere : RaidFx::BoatHere, afloat(p.board), 0.0f, hoist ? "North Hoist ready. Step aboard" : e.test ? "A test car stands at " + p.name + ": step in" : skip ? "The skip is here" : "The boat is here"});
    }
    if (e.state != ExitState::Here) return;
    if (m_seconds < e.goes) {
        // A caller beside the post or outside a mast has not stepped into the cab.
        const vec3 d = feet - p.board;
        const bool aboard = hoist ? std::abs(d.x) <= 0.48f && d.z >= 0.60f && d.z <= 1.60f && std::abs(d.y) < 0.48f
                                  : near(feet, p.board, m_t.boards);
        if (aboard) finish(RaidEnd::Left, feet, p.name);
        return;
    }
    const bool test = e.test;
    e = {};
    if (skip && !test) e.state = ExitState::Used; // each pylon works once a raid; a buoy can be rung again
    events.push_back({skip ? RaidFx::CarGone : RaidFx::BoatGone, afloat(p.board), 0.0f, hoist ? "North Hoist has left" : test ? "The test car is gone" : skip ? "The skip left without you" : "The boat left without you"});
}

// --- The clock --------------------------------------------------------------------------------

void Raid::clock(double before) {
    if (lockdown()) {
        const auto warn = [&](double at, const char* text) {
            if (before < at && m_seconds >= at) events.push_back({RaidFx::News, {}, 0.0f, text});
        };
        warn(kSouth * m_t.length - 60.0, "South Trail and West Culvert seal in one minute");
        warn(kSouth * m_t.length, "South Trail and West Culvert sealed");
        warn(kEast * m_t.length - 60.0, "East Service seals in one minute");
        warn(kEast * m_t.length, "East Service sealed");
        warn(m_t.length - 60.0, "Perimeter lockdown in one minute");
        return;
    }
    const Phase was = phaseAt(before), now = phase();
    if (now != was && now != Phase::Over) events.push_back({RaidFx::PhaseBegins, vec3(0.0f), 0.0f, phaseName(now)});
    for (const float horn : {m_t.floodFrom, m_t.lastWaterFrom, m_t.lastHorn})
        if (before < static_cast<double>(horn) && m_seconds >= static_cast<double>(horn)) events.push_back({RaidFx::Horn, vec3(0.0f), 0.0f, {}});
}

void Raid::step(const RaidPlayer& player, float dt) {
    if (m_paused || ended()) return;
    const double before = m_seconds;
    m_seconds = std::min(m_seconds + static_cast<double>(dt), static_cast<double>(m_t.length));
    clock(before);
    if (!player.alive) {
        finish(RaidEnd::Down, player.feet);
        return;
    }
    if (player.use) use(player.feet, player.crouched);
    for (size_t i = 0; i < m_exits.size() && !ended(); ++i) stepExit(i, player.feet);
    if (!ended() && m_seconds >= static_cast<double>(m_t.length)) finish(lockdown() ? RaidEnd::Locked : RaidEnd::Sea, player.feet);
}

void Raid::finish(RaidEnd how, const vec3& feet, const std::string& exit) {
    RaidResult r;
    r.how = how;
    r.exit = exit;
    r.seconds = m_seconds;
    r.lasts = static_cast<double>(m_t.length);
    r.difficulty = m_difficulty;
    const WhenDown rule = m_rules.rules(m_difficulty).whenDown;
    r.home = m_carried.takeHome(how == RaidEnd::Left                  ? Keeps::All
                                : rule == WhenDown::KeepAllButLoot ? Keeps::PouchAndOwn
                                                                   : Keeps::Pouch);
    r.lost = m_carried.rest();
    const bool found = rule == WhenDown::OneRaidToFetch && (how != RaidEnd::Sea || m_t.seaLeavesPack);
    if (how != RaidEnd::Left && found && !r.lost.empty()) r.pack = LostPack{m_map.wrack ? m_map.wrack(feet, m_t.wrackLine) : feet, r.lost, m_number};
    events.push_back({how == RaidEnd::Left ? RaidFx::Left : how != RaidEnd::Sea ? RaidFx::Down : RaidFx::SeaTook, feet, 0.0f, {}});
    m_result = std::move(r);
}

// --- Saving -----------------------------------------------------------------------------------

Json Raid::save() const {
    Json exits = Json::array();
    for (size_t i = 0; i < m_exits.size(); ++i) {
        const Exit& e = m_exits[i];
        exits.push_back({{"name", m_map.exits[i].name}, {"state", static_cast<int>(e.state)}, {"comes", e.comes}, {"goes", e.goes}, {"winch", e.winch}});
        if (e.test) exits.back()["test"] = true;
    }
    Json saved = {{"seconds", m_seconds},
            {"difficulty", static_cast<int>(m_difficulty)},
            {"number", m_number},
            {"length", static_cast<double>(m_t.length)},
            {"exits", std::move(exits)},
            {"boat", m_sent >= 0 ? m_map.exits[static_cast<size_t>(m_sent)].name : std::string()},
            {"pack", m_pack ? toSave(*m_pack) : Json()}};
    if (lockdown()) saved["security"] = {{"archive", m_archive}, {"relay", m_relay},
        {"bench", {{"single", m_single}, {"double", m_double}, {"optics", m_optics}, {"intake", m_intake},
                   {"return", m_return}, {"charged", m_charged}, {"press", m_pressed}}}};
    return saved;
}

bool Raid::load(const Json& j) {
    double seconds = 0.0, length = 0.0;
    int difficulty = 0, number = 0;
    if (!j.is_object() || !fromSave(j, "seconds", seconds) || !fromSave(j, "difficulty", difficulty) || !fromSave(j, "number", number) || !fromSave(j, "length", length)) return false;
    const auto exits = j.find("exits"), pack = j.find("pack");
    if (difficulty != static_cast<int>(m_difficulty) || !(seconds >= 0.0) || !(length > 0.0)) return false;
    if (exits == j.end() || !exits->is_array() || pack == j.end()) return false;
    // The original Uplands checkpoints contain just the three gates, in map order.
    const bool legacy = lockdown() && exits->size() == 3 && m_exits.size() == 5 &&
        place(0).name == "West Service" && place(1).name == "East Service" && place(2).name == "South Trail" &&
        place(3).kind == ExitKind::Breach && place(4).kind == ExitKind::Hoist;
    if (!legacy && exits->size() != m_exits.size()) return false;
    // The rules may have been tuned since: the clock keeps its share of the raid.
    const double k = static_cast<double>(m_t.length) / length;
    std::vector<Exit> next(m_exits.size());
    for (size_t i = 0; i < exits->size(); ++i) {
        const Json& e = (*exits)[i];
        std::string name;
        int state = 0;
        if (!e.is_object() || !fromSave(e, "name", name) || name != m_map.exits[i].name || !fromSave(e, "state", state) || state < 0 || state > static_cast<int>(ExitState::Used) ||
            !fromSave(e, "comes", next[i].comes) || !fromSave(e, "goes", next[i].goes) || !fromSave(e, "winch", next[i].winch))
            return false;
        next[i].state = static_cast<ExitState>(state);
        next[i].test = e.contains("test");
        if (lockdown()) {
            const auto& saved = next[i];
            if (saved.test || (place(i).kind != ExitKind::Hoist && saved.state != ExitState::Idle)) return false;
            if ((saved.state == ExitState::Coming || saved.state == ExitState::Here) &&
                (!(saved.comes >= 0 && saved.winch >= 0 && saved.comes < saved.goes && seconds < saved.goes) || (saved.state == ExitState::Coming) != (seconds < saved.comes))) return false;
        }
        if (k != 1.0)
            for (double* at : {&next[i].comes, &next[i].goes, &next[i].winch}) *at = seconds * k + (*at - seconds);
    }
    std::optional<LostPack> lost;
    if (!pack->is_null() && !fromSave(*pack, lost.emplace())) return false;
    if (seconds * k >= static_cast<double>(m_t.length)) return false;
    std::string boat; // not in the files of before
    if (j.contains("boat") && !fromSave(j, "boat", boat)) return false;
    bool copied = false, linked = false;
    if (lockdown() && (!j.contains("security") || !fromSave(j["security"], "archive", copied) || !fromSave(j["security"], "relay", linked))) return false;
    m_sent = -1;
    if (!boat.empty() && !sendBoat(boat)) return false;
    int single = 1, dual = 1;
    bool optics = false, intake = false, outlet = false, charged = false, press = false;
    if (lockdown() && j["security"].contains("bench")) {
        const auto& b = j["security"]["bench"];
        if (!fromSave(b, "single", single) || single < 1 || single > 3 || !fromSave(b, "double", dual) || dual < 1 || dual > 3 ||
            !fromSave(b, "optics", optics) || !fromSave(b, "intake", intake) || !fromSave(b, "return", outlet) ||
            !fromSave(b, "charged", charged) || !fromSave(b, "press", press) || (charged && !(intake && outlet)) ||
            (press && !charged) || (optics && (single != 2 || dual != 3))) return false;
    }
    m_single = single, m_double = dual, m_optics = optics;
    m_intake = intake, m_return = outlet, m_charged = charged, m_pressed = press;
    m_archive = copied;
    m_relay = linked;
    m_seconds = seconds * k;
    m_number = number;
    m_exits = std::move(next);
    m_pack = std::move(lost);
    m_result.reset();
    return true;
}

} // namespace wl
