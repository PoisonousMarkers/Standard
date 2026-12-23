#include "FirstRaids.h"
#include "Gantry.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr float kFarthest = 120.0f; // metres: nobody asks whether a machine further off can be seen

// What a condition of the file can say. A number, a name, or nothing after it.
enum class After { Nothing, Number, Name };
struct Word {
    const char* word;
    After takes;
};
constexpr Word kWords[] = {
    {"seconds", After::Number}, // of the raid, at least
    {"walked", After::Number},  // metres
    {"goal", After::Number},    // the first, the second ... is the one to do now
    {"machine", After::Number}, // one that runs is this near, in metres
    {"sees", After::Number},    // and nothing is in between
    {"heavy", After::Number},   // a Locker, a Bulwark or the Gantry, in sight
    {"noticed", After::Number}, // per cent of the one that has noticed you most
    {"case", After::Number},    // a sealed one is this near
    {"wreck", After::Number},   // one to search
    {"gate", After::Number},    // a way out that can be used now
    {"skip", After::Number},
    {"boat", After::Number},
    {"health", After::Number},  // so much or less
    {"rounds", After::Number},  // in the gun, or fewer
    {"have", After::Name},      // an item, on you
    {"at", After::Name},        // you have been at this site
    {"gun", After::Nothing},    // in its place
    {"packed", After::Nothing}, // the only one is in the bag
    {"coming", After::Nothing}, // a skip or a boat
    {"flood", After::Nothing},  // the sea is coming back
    // Has been done in this raid
    {"moved", After::Nothing}, {"crouched", After::Nothing}, {"sprinted", After::Nothing}, {"climbed", After::Nothing}, {"opened", After::Nothing}, {"searched", After::Nothing}, {"fired", After::Nothing},
    {"reloaded", After::Nothing}, {"bandaged", After::Nothing}, {"threw", After::Nothing}, {"called", After::Nothing}, {"ways", After::Nothing}, {"broke", After::Nothing},
};
const Word* wordOf(const std::string& word) {
    for (const Word& w : kWords)
        if (word == w.word) return &w;
    return nullptr;
}

const RaidSite* siteOf(const std::string& name) {
    for (const RaidSite& s : RaidGround::sites())
        if (name == s.name) return &s;
    return nullptr;
}

// --- Reading. Every mistake is thrown with where it is ---

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

// Whoever reads a part of the file says which keys it knows, so that a typing mistake is not simply ignored.
void only(const Json& j, const std::string& in, std::initializer_list<const char*> keys) {
    if (!j.is_object()) wrong(in + " has to be a { } list");
    for (const auto& [key, value] : j.items())
        if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return key == k; })) wrong(in + " has \"" + key + "\", which means nothing there");
}
template <typename T> void take(const Json& j, const char* key, T& out, const std::string& in, bool must = false) {
    if (j.contains(key)) {
        if (!fromSave(j, key, out)) wrong(in + ": \"" + key + "\" is of the wrong kind");
    } else if (must) {
        wrong(in + " has no \"" + key + "\"");
    }
}
const Json& list(const Json& j, const char* key, const std::string& in) {
    static const Json kNone = Json::array();
    if (!j.contains(key)) return kNone;
    if (!j[key].is_array()) wrong(in + ": \"" + key + "\" has to be a [ ] list");
    return j[key];
}
std::vector<std::string> names(const Json& j, const char* key, const std::string& in) {
    std::vector<std::string> out;
    for (const Json& n : list(j, key, in)) {
        if (!n.is_string()) wrong(in + ": \"" + key + "\" has something that is no name");
        out.push_back(n.get<std::string>());
    }
    return out;
}
SitePlace place(const Json& j, const std::string& in) {
    SitePlace p;
    take(j, "site", p.site, in, true);
    if (!p.known()) wrong(in + ": there is no site \"" + p.site + "\"");
    const Json& at = list(j, "at", in);
    if (!at.empty()) {
        if (at.size() != 2 || !at[0].is_number() || !at[1].is_number()) wrong(in + ": \"at\" has to be two numbers");
        p.at = {at[0].get<float>(), at[1].get<float>()};
    }
    take(j, "up", p.up, in);
    take(j, "yaw", p.yaw, in);
    return p;
}
std::vector<KitItem> things(const Json& j, const char* key, const LootData& loot, const std::string& in) { // {"bandage": 2}
    std::vector<KitItem> out;
    if (!j.contains(key)) return out;
    if (!j[key].is_object()) wrong(in + ": \"" + key + "\" has to be like {\"bandage\": 2}");
    for (const auto& [item, n] : j[key].items()) {
        if (!loot.find(item)) wrong(in + ": there is no item \"" + item + "\"");
        if (!n.is_number_integer() || n.get<int>() < 1) wrong(in + ": \"" + item + "\" needs a whole number");
        out.push_back({item, n.get<int>()});
    }
    return out;
}
Conditions conditions(const Json& j, const char* key, const std::string& in) { // "sees 40, have decoy_bell"
    std::string text;
    take(j, key, text, in);
    Conditions out;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(',', at), text.size());
        std::string one = text.substr(at, end - at);
        at = end + 1;
        one.erase(0, one.find_first_not_of(' '));
        Condition c;
        c.word = one.substr(0, one.find(' '));
        c.what = c.word.size() < one.size() ? one.substr(c.word.size() + 1) : std::string();
        const Word* w = wordOf(c.word);
        if (!w) wrong(in + ": \"" + key + "\" says \"" + one + "\", which means nothing");
        if (w->takes == After::Number) {
            char* rest = nullptr;
            c.number = std::strtof(c.what.c_str(), &rest);
            if (c.what.empty() || *rest) wrong(in + ": \"" + one + "\" needs a number");
        } else if (c.what.empty() != (w->takes == After::Nothing)) {
            wrong(in + ": \"" + one + "\"" + (c.what.empty() ? " needs a name" : " takes nothing after it"));
        }
        if (c.word == "at" && !siteOf(c.what)) wrong(in + ": there is no site \"" + c.what + "\"");
        out.push_back(std::move(c));
    }
    return out;
}

RobotKind kindOf(const std::string& name, const std::string& in) {
    for (const RobotKind k : {RobotKind::Drover, RobotKind::Picker, RobotKind::Lark, RobotKind::Bulwark, RobotKind::Locker})
        if (name == robotName(k)) return k;
    wrong(in + ": there is no machine \"" + name + "\"");
}

FirstRaid raidFrom(const Json& j, const LootData& loot, const FirstRaidData::HintTimes& times) {
    FirstRaid r;
    take(j, "id", r.id, "a raid", true);
    const std::string in = "\"" + r.id + "\"";
    only(j, in, {"id", "name", "about", "clock", "damage", "notice", "safe", "radio", "start", "exits", "kit", "machines", "case sites", "cases", "things", "goals", "hands in", "money", "gives", "done", "failed", "hints"});
    take(j, "name", r.name, in, true);
    take(j, "about", r.about, in, true);
    if (j.contains("clock")) {
        const Json& c = j["clock"];
        only(c, in + " clock", {"length", "slack", "flood", "last water", "last horn", "skips from", "skips to", "boats to"});
        for (const auto& [key, to] : {std::pair<const char*, float*>{"length", &r.length}, {"slack", &r.slackFrom}, {"flood", &r.floodFrom}, {"last water", &r.lastWaterFrom}, {"last horn", &r.lastHorn},
                                      {"skips from", &r.skipFrom}, {"skips to", &r.skipTo}, {"boats to", &r.boatTo}}) {
            take(c, key, *to, in + " clock", true);
            *to *= 60.0f; // minutes in the file
        }
        if (!(0.0f < r.slackFrom && r.slackFrom < r.floodFrom && r.floodFrom < r.lastWaterFrom && r.lastWaterFrom < r.length)) wrong(in + " has the phases of its clock out of order");
        if (!(r.skipFrom < r.skipTo) || std::max({r.skipTo, r.boatTo, r.lastHorn}) > r.length) wrong(in + " has a time after its end");
    }
    take(j, "damage", r.damageTaken, in);
    take(j, "notice", r.noticeTime, in);
    if (!(r.damageTaken >= 0.0f) || !(r.noticeTime > 0.0f)) wrong(in + ": \"damage\" and \"notice\" are shares");
    take(j, "safe", r.safe, in);
    take(j, "radio", r.radio, in);
    if (j.contains("start")) r.start = place(j["start"], in + " start");
    r.exits = names(j, "exits", in);
    const std::vector<ExitPlace> all = RaidGround().map().exits;
    const auto isExit = [&](const std::string& name) {
        if (std::none_of(all.begin(), all.end(), [&](const ExitPlace& e) { return e.name == name; })) wrong(in + ": there is no way out \"" + name + "\"");
        if (!r.exits.empty() && std::find(r.exits.begin(), r.exits.end(), name) == r.exits.end()) wrong(in + ": \"" + name + "\" is not among its ways out");
    };
    for (const std::string& e : r.exits) isExit(e);
    r.kit = things(j, "kit", loot, in);
    if (r.safe == r.kit.empty()) wrong(in + (r.safe ? ": a safe raid needs a kit" : ": only a safe raid has a kit"));

    r.allMachines = !j.contains("machines");
    const std::vector<Post> posts = RaidGround().field().posts;
    for (const Json& m : list(j, "machines", in)) {
        FirstRaid::Machine one;
        if (m.is_string()) {
            one.id = m.get<std::string>();
            if (std::none_of(posts.begin(), posts.end(), [&](const Post& p) { return p.id == one.id; })) wrong(in + ": there is no machine \"" + one.id + "\"");
        } else {
            only(m, in + " machine", {"id", "kind", "round"});
            take(m, "id", one.id, in + " machine", true);
            std::string kind;
            take(m, "kind", kind, one.id, true);
            one.own = true;
            one.kind = kindOf(kind, one.id);
            for (const Json& p : list(m, "round", one.id)) one.round.push_back(place(p, one.id + " round"));
            if (one.round.empty()) wrong(one.id + " has no round");
        }
        r.machines.push_back(std::move(one));
    }

    r.allLoot = !j.contains("case sites");
    r.sites = names(j, "case sites", in);
    for (const std::string& s : r.sites)
        if (!loot.sites.contains(s)) wrong(in + ": loot.json has no site \"" + s + "\"");
    for (const Json& c : list(j, "cases", in)) {
        FirstRaid::Case one;
        only(c, in + " case", {"site", "place", "holds"});
        take(c, "site", one.site, in + " case", true);
        take(c, "place", one.place, in + " case", true);
        const auto s = loot.sites.find(one.site);
        if (s == loot.sites.end() || one.place < 0 || one.place >= static_cast<int>(s->second.places.size())) wrong(in + ": loot.json has no place " + std::to_string(one.place) + " at \"" + one.site + "\"");
        one.holds = things(c, "holds", loot, in + " case");
        r.cases.push_back(std::move(one));
    }
    for (const Json& t : list(j, "things", in)) {
        only(t, in + " thing", {"item", "count", "site", "at", "up"});
        FirstRaid::Thing one;
        take(t, "item", one.item.id, in + " thing", true);
        take(t, "count", one.item.count, in + " thing");
        if (!loot.find(one.item.id) || one.item.count < 1) wrong(in + ": there is no item \"" + one.item.id + "\"");
        one.at = place(t, in + " thing");
        r.things.push_back(std::move(one));
    }

    const Json& goals = list(j, "goals", in);
    for (size_t i = 0; i < goals.size(); ++i) {
        const std::string at = in + " goal " + std::to_string(i + 1);
        only(goals[i], at, {"line", "until", "mark", "leave"});
        FirstRaid::Goal g;
        take(goals[i], "line", g.line, at, true);
        g.until = conditions(goals[i], "until", at);
        g.leave = names(goals[i], "leave", at);
        for (const std::string& e : g.leave) isExit(e);
        std::string mark;
        take(goals[i], "mark", mark, at);
        using Mark = FirstRaid::Goal::Mark;
        const auto found = std::map<std::string, Mark>{{"", Mark::None}, {"case", Mark::Case}, {"exit", Mark::Exit}, {"machine", Mark::Machine}}.find(mark);
        if (mark.size() && found->second == Mark::None) wrong(at + ": nothing can be marked with \"" + mark + "\"");
        g.mark = found->second;
        if (g.mark == Mark::Case && r.cases.empty()) wrong(at + " marks a case, and there is none");
        if (g.until.empty() != (i + 1 == goals.size())) wrong(at + (g.until.empty() ? " needs an \"until\"" : ": the last one is to leave, so it has no \"until\""));
        r.goals.push_back(std::move(g));
    }
    if (r.goals.empty()) wrong(in + " has no goals");

    if (const std::vector<KitItem> in_ = things(j, "hands in", loot, in); !in_.empty()) r.handsIn = in_.front();
    if (double money = 0.0; j.contains("money")) take(j, "money", money, in), r.money = std::llround(money);
    r.gives = things(j, "gives", loot, in);
    take(j, "done", r.done, in, true);
    take(j, "failed", r.failed, in, true);

    for (const Json& h : list(j, "hints", in)) {
        FirstRaid::Hint one;
        one.stays = times.stays;
        take(h, "id", one.id, in + " hint", true);
        const std::string at = in + " hint \"" + one.id + "\"";
        only(h, at, {"id", "text", "when", "gone", "stays"});
        take(h, "text", one.text, at, true);
        one.when = conditions(h, "when", at);
        one.gone = conditions(h, "gone", at);
        take(h, "stays", one.stays, at);
        if (one.when.empty()) wrong(at + " needs a \"when\"");
        if (keyText(one.text, false, {}).find('{') != std::string::npos) wrong(at + " asks for a key there isn't");
        r.hints.push_back(std::move(one));
    }
    return r;
}

} // namespace

// --- Places -----------------------------------------------------------------------------------

bool SitePlace::known() const { return siteOf(site) != nullptr; }

vec3 SitePlace::position() const {
    const RaidSite* s = siteOf(site);
    const float x = at.x, z = (s ? s->middle() : 0.0f) + at.y;
    return {x, RaidGround::height(x, z) + up, z};
}

// --- The file ---------------------------------------------------------------------------------

bool FirstRaidData::parse(const std::string& text, const LootData& loot, std::string* error) {
    const Json j = Json::parse(text, nullptr, false, true);
    try {
        if (j.is_discarded()) wrong("it is not valid JSON");
        only(j, "it", {"hint times", "raids"});
        HintTimes t;
        if (j.contains("hint times")) {
            const Json& in = j["hint times"];
            only(in, "hint times", {"until next", "at least", "stays"});
            take(in, "until next", t.untilNext, "hint times");
            take(in, "at least", t.atLeast, "hint times");
            take(in, "stays", t.stays, "hint times");
        }
        std::vector<FirstRaid> next;
        std::set<std::string> ids;
        for (const Json& r : list(j, "raids", "it")) {
            next.push_back(raidFrom(r, loot, t));
            if (!ids.insert(next.back().id).second) wrong("two raids are called \"" + next.back().id + "\"");
            for (const FirstRaid::Hint& h : next.back().hints)
                if (!ids.insert("hint " + h.id).second) wrong("two hints are called \"" + h.id + "\"");
        }
        raids = std::move(next);
        times = t;
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/first_raids.json: ") + e.what();
        return false;
    }
}

// --- Keys -------------------------------------------------------------------------------------

std::string keyText(const std::string& text, bool pad, const ControlSettings& c) {
    // As in the controls of the pause page (RaidHud.cpp).
    const std::pair<const char*, std::string> keys[] = {
        {"walk", pad ? "Walk with the left stick" : "Walk with W A S D"},
        {"look", pad ? "the right stick" : "the mouse"},
        {"sprint", pad ? "Click the left stick" : c.sprintToggle ? "Press Left Shift" : "Hold Left Shift"},
        {"crouch", std::string(c.crouchHold ? "Hold " : "Press ") + (pad ? "B" : "Ctrl")},
        {"climb", pad ? "Hold A" : "Hold Space"},
        {"open", pad ? "Press X" : "Press E"},
        {"use", pad ? "Hold X" : "Press E"},
        {"pack", pad ? "Press View" : "Press Tab"},
        {"place", pad ? "RB" : "E"},
        {"ways", pad ? "Hold LB" : "Hold V"},
        {"aim", std::string(c.aimToggle ? "Press " : "Hold ") + (pad ? "LT" : "the right mouse button")},
        {"fire", pad ? "RT" : "the left"},
        {"reload", pad ? "Press X" : "Press R"},
        {"bandage", pad ? "Press D-pad down" : "Press H"},
        {"bell", pad ? "Hold D-pad right and let go" : "Hold 4 and let go"},
    };
    std::string out = text;
    for (const auto& [name, says] : keys) {
        const std::string token = std::string("{") + name + "}";
        for (size_t at; (at = out.find(token)) != std::string::npos;) {
            std::string put = says;
            const bool begins = at == 0 || (at >= 2 && out[at - 2] == '.');
            if (!begins && put.find(' ') != std::string::npos) put[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(put[0])));
            out.replace(at, token.size(), put);
        }
    }
    return out;
}

// --- Which one --------------------------------------------------------------------------------

const FirstRaid* FirstRaids::due() const { return m_next < static_cast<int>(m_data.raids.size()) ? &m_data.raids[static_cast<size_t>(m_next)] : nullptr; }

void FirstRaids::startOver() {
    m_next = 0;
    m_told.clear();
    begin();
}

void FirstRaids::skip() {
    m_next = static_cast<int>(m_data.raids.size());
    begin();
}

void FirstRaids::begin() {
    m_did.clear();
    m_walked = m_hintTime = 0.0f;
    m_quiet = m_data.times.untilNext;
    m_goal = 0;
    m_hint.clear();
    m_feetWas.reset();
    m_ammoWas = m_gadgetsWas = -1;
}

RaidRules FirstRaids::rules(RaidRules r) const {
    const FirstRaid* f = due();
    if (!f) return r;
    for (DifficultyRules& d : r.difficulties) {
        if (f->length > 0.0f) d.minutes = f->length / 60.0f;
        else d.minutes = r.rules(Difficulty::Fair).minutes; // the page does not ask for one
        d.name = f->name;
        d.damageTaken = f->damageTaken;
        d.noticeTime = f->noticeTime;
        d.whenDown = f->safe ? WhenDown::KeepAllButLoot : WhenDown::OneRaidToFetch;
    }
    if (f->length > 0.0f) {
        RaidTimes& t = r.times;
        t.length = f->length, t.slackFrom = f->slackFrom, t.floodFrom = f->floodFrom, t.lastWaterFrom = f->lastWaterFrom, t.lastHorn = f->lastHorn;
        t.skipFrom = f->skipFrom, t.skipTo = f->skipTo, t.boatTo = f->boatTo;
    }
    return r;
}

Pack FirstRaids::kit(const LootData& loot) const {
    std::vector<LootRules::KitItem> things;
    if (const FirstRaid* f = due())
        for (const KitItem& k : f->kit) things.push_back({k.id, k.count});
    return RaidGame::freeKit(loot, things);
}

void FirstRaids::set(RaidGame& game, const LootData& loot) const {
    RaidPlan p;
    if (const FirstRaid* f = due()) {
        p.exits = f->exits;
        if (f->start) p.start = Spot{f->start->position(), math::radians(f->start->yaw)};
        if (!f->allMachines) {
            const std::vector<Post> usual = game.ground().field().posts;
            p.posts.emplace();
            for (const FirstRaid::Machine& m : f->machines) {
                if (!m.own) {
                    p.posts->push_back(*std::find_if(usual.begin(), usual.end(), [&](const Post& u) { return u.id == m.id; }));
                    continue;
                }
                Post post;
                post.id = m.id;
                post.kind = m.kind;
                // It fights at the sites of its round, from wall to wall.
                float from = -1.0e9f, to = 1.0e9f;
                for (const SitePlace& at : m.round) {
                    post.route.push_back(at.position());
                    from = std::max(from, siteOf(at.site)->from), to = std::min(to, siteOf(at.site)->to);
                }
                post.home = {{-RaidGround::kHalfWidth, to - 4.0f}, {RaidGround::kHalfWidth, from + 4.0f}};
                post.at = {post.route.front(), math::radians(m.round.front().yaw)};
                p.posts->push_back(std::move(post));
            }
        }
        if (!f->allLoot) p.cases = f->sites;
        const std::vector<Loot::Site> sites = game.ground().lootSites();
        for (const FirstRaid::Case& c : f->cases) {
            RaidPlan::Case one{c.site, loot.sites.at(c.site).places[static_cast<size_t>(c.place)], {}};
            for (const Loot::Site& s : sites)
                if (s.id == c.site) one.at.position += s.origin;
            for (const KitItem& k : c.holds) one.holds.push_back({k.id, k.count});
            p.more.push_back(std::move(one));
        }
        for (const FirstRaid::Thing& t : f->things) p.things.push_back({t.item.id, t.item.count, t.at.position()});
    }
    game.plan(std::move(p));
}

// --- What is going on -------------------------------------------------------------------------

FirstRaids::Facts FirstRaids::look(const RaidGame& game, bool ways) {
    Facts f;
    if (!game.raid()) return f;
    const Raid& raid = *game.raid();
    const Sim& sim = game.sim();
    const PlayerMotor& motor = sim.motor();
    const auto far = [&](const vec3& p) { return glm::length(p - f.feet); };
    const auto nearer = [](float& to, float d) { to = std::min(to, d); };
    f.seconds = raid.seconds();
    f.phase = raid.phase();
    f.feet = motor.feet();
    f.site = RaidGround::siteAt(f.feet.z);
    f.health = sim.health();
    if (motor.crouched() && motor.state() == MoveState::Ground) f.does.insert("crouched");
    if (motor.sprinting()) f.does.insert("sprinted");
    if (motor.state() == MoveState::Climb) f.does.insert("climbed");
    if (sim.bandaging()) f.does.insert("bandaged");
    if (ways) f.does.insert("ways");
    if (game.casesOpened() > 0) f.does.insert("opened");
    if (game.machinesBroken() > 0) f.does.insert("broke");

    const Pack& pack = game.loot().pack;
    for (const Thing& t : pack.all()) f.has[t.stack.item] += t.stack.count;
    for (int g = 0; g < kWeaponCount; ++g) f.gunHeld |= sim.guns().has(g);
    if (!f.gunHeld)
        for (const auto& [item, n] : f.has) f.gunPacked |= weaponOf(item) >= 0;
    if (!sim.guns().bare()) {
        f.ammo = sim.guns().ammo();
        if (sim.guns().reloadProgress() < 1.0f) f.does.insert("reloaded");
    }

    const vec3 eye = sim.camera(1.0f).eye;
    for (const auto& r : sim.robots()) {
        if (r->dead()) continue;
        const float d = far(r->position());
        nearer(f.machine, d);
        f.notice = std::max(f.notice, r->mood() == Mood::Hostile ? 1.0f : r->notice());
        if (d > kFarthest) continue;
        const vec3 to = r->eye() - eye;
        const float length = glm::length(to);
        if (length < 0.1f || sim.physics().raycast(Ray{eye, to / length}, length, kLayerWorld)) continue;
        nearer(f.seen, d);
        if (r->kind() == RobotKind::Bulwark || r->kind() == RobotKind::Locker || r->kind() == RobotKind::Gantry) nearer(f.heavy, d);
    }
    for (const Loot::Case& c : game.loot().cases()) {
        if (c.bag) continue;
        if (c.sealed) nearer(c.machine.empty() ? f.sealed : f.wreck, far(c.spot.position));
        else if (!c.machine.empty()) f.does.insert("searched");
    }
    for (size_t i = 0; i < raid.exits(); ++i) {
        const Raid::ExitState state = raid.exit(i).state;
        const bool coming = state == Raid::ExitState::Coming || state == Raid::ExitState::Here;
        if (coming) f.coming = true, f.does.insert("called");
        if (state == Raid::ExitState::Used || !(coming || raid.open(i))) continue;
        const float d = far(raid.afloat(raid.place(i).at));
        const auto at = f.exits.find(raid.place(i).kind);
        if (at == f.exits.end() || d < at->second) f.exits[raid.place(i).kind] = d;
    }
    return f;
}

bool FirstRaids::holds(const Condition& c, const Facts& f) const {
    const std::string& w = c.word;
    const auto way = [&](ExitKind k) { return f.exits.contains(k) && f.exits.at(k) <= c.number; };
    if (w == "seconds") return f.seconds >= static_cast<double>(c.number);
    if (w == "walked") return m_walked >= c.number;
    if (w == "goal") return static_cast<float>(m_goal + 1) == c.number;
    if (w == "machine") return f.machine <= c.number;
    if (w == "sees") return f.seen <= c.number;
    if (w == "heavy") return f.heavy <= c.number;
    if (w == "noticed") return f.notice * 100.0f >= c.number;
    if (w == "case") return f.sealed <= c.number;
    if (w == "wreck") return f.wreck <= c.number;
    if (w == "gate") return way(ExitKind::Gate);
    if (w == "skip") return way(ExitKind::Skip);
    if (w == "boat") return way(ExitKind::Boat);
    if (w == "health") return f.health <= c.number;
    if (w == "rounds") return f.ammo >= 0 && static_cast<float>(f.ammo) <= c.number;
    if (w == "have") return f.has.contains(c.what);
    if (w == "at") return m_did.contains("at " + c.what);
    if (w == "gun") return f.gunHeld;
    if (w == "packed") return f.gunPacked;
    if (w == "coming") return f.coming;
    if (w == "flood") return f.phase >= Phase::Flood;
    return m_did.contains(w);
}
bool FirstRaids::holds(const Conditions& all, const Facts& f) const {
    return std::all_of(all.begin(), all.end(), [&](const Condition& c) { return holds(c, f); });
}

void FirstRaids::step(const Facts& f, float dt, bool hints, bool seen) {
    const FirstRaid* r = due();
    if (!r) return;
    m_did.insert(f.does.begin(), f.does.end());
    if (!f.site.empty()) m_did.insert("at " + f.site);
    if (m_feetWas) {
        const float gone = glm::length(vec2(f.feet.x - m_feetWas->x, f.feet.z - m_feetWas->z));
        if (gone < 1.0f) m_walked += gone; // more is no walking
    }
    m_feetWas = f.feet;
    if (m_walked > 3.0f) m_did.insert("moved");
    if (f.ammo >= 0 && f.ammo < m_ammoWas) m_did.insert("fired");
    m_ammoWas = f.ammo;
    int gadgets = 0;
    for (const char* g : {"decoy_bell", "fog_pot", "limpet_charge"})
        if (const auto at = f.has.find(g); at != f.has.end()) gadgets += at->second;
    if (gadgets < m_gadgetsWas) m_did.insert("threw"); // or dropped one: then you know where it is, too
    m_gadgetsWas = gadgets;

    // What you have can be lost again, so it is looked at anew each time.
    m_goal = 0;
    while (m_goal + 1 < r->goals.size() && holds(r->goals[m_goal].until, f)) ++m_goal;
    if (hints) stepHints(*r, f, dt, seen);
    else m_hint.clear();
}

void FirstRaids::stepHints(const FirstRaid& r, const Facts& f, float dt, bool seen) {
    if (const FirstRaid::Hint* h = hint()) {
        if (seen) m_hintTime += dt;
        const bool done = !h->gone.empty() && holds(h->gone, f);
        if (m_hintTime < (done ? m_data.times.atLeast : h->stays)) return;
        m_hint.clear();
        m_quiet = 0.0f;
        return;
    }
    m_quiet += dt;
    for (const FirstRaid::Hint& h : r.hints) {
        if (m_told.contains(h.id)) continue;
        if (!h.gone.empty() && holds(h.gone, f)) { // you know that already
            m_told.insert(h.id);
            continue;
        }
        if (m_quiet < m_data.times.untilNext || !holds(h.when, f)) continue;
        m_told.insert(h.id);
        m_hint = h.id;
        m_hintTime = 0.0f;
        return;
    }
}

const FirstRaid::Goal* FirstRaids::goal() const {
    const FirstRaid* r = due();
    return r ? &r->goals[std::min(m_goal, r->goals.size() - 1)] : nullptr;
}

const FirstRaid::Hint* FirstRaids::hint() const {
    const FirstRaid* r = due();
    if (!r || m_hint.empty()) return nullptr;
    const auto at = std::find_if(r->hints.begin(), r->hints.end(), [&](const FirstRaid::Hint& h) { return h.id == m_hint; });
    return at == r->hints.end() ? nullptr : &*at;
}

std::optional<vec3> FirstRaids::mark(const RaidGame& game) const {
    const FirstRaid* r = due();
    const FirstRaid::Goal* g = goal();
    if (!r || !g || !game.raid()) return std::nullopt;
    const Raid& raid = *game.raid();
    const vec3 feet = game.sim().motor().feet();
    std::optional<vec3> best;
    float least = 1.0e9f;
    const auto offer = [&](const vec3& at, float more = 0.0f) {
        if (const float d = glm::length(at - feet) + more; d < least) least = d, best = at;
    };
    switch (g->mark) {
    case FirstRaid::Goal::Mark::Case: {
        const FirstRaid::Case& c = r->cases.front();
        vec3 at = game.loot().data().sites.at(c.site).places[static_cast<size_t>(c.place)].position;
        for (const Loot::Site& s : game.ground().lootSites())
            if (s.id == c.site) at += s.origin;
        offer(at + vec3(0, 1.0f, 0));
        break;
    }
    case FirstRaid::Goal::Mark::Exit:
        for (size_t i = 0; i < raid.exits(); ++i) {
            const ExitPlace& p = raid.place(i);
            if (!g->leave.empty() && std::find(g->leave.begin(), g->leave.end(), p.name) == g->leave.end()) continue;
            const Raid::ExitState state = raid.exit(i).state;
            const bool here = state == Raid::ExitState::Coming || state == Raid::ExitState::Here;
            if (state == Raid::ExitState::Used || raid.window(i).from >= kNever) continue;
            // One that is on its way before all, and what can't be used yet last.
            offer(raid.afloat(here ? p.board : p.at) + vec3(0, 2.0f, 0), here ? -1.0e4f : raid.open(i) ? 0.0f : 1.0e4f);
        }
        break;
    case FirstRaid::Goal::Mark::Machine:
        for (const auto& m : game.sim().robots())
            if (!m->dead()) offer(m->position() + vec3(0, 2.6f, 0));
        break;
    default: break;
    }
    return best;
}

// --- The end ----------------------------------------------------------------------------------

FirstRaids::Outcome FirstRaids::finish(const RaidResult& result, Things& home) {
    Outcome o;
    const FirstRaid* r = due();
    if (!r) return o;
    o.number = number();
    o.name = r->name;
    o.safe = r->safe;
    const std::vector<std::string>& by = r->goals.back().leave;
    o.met = result.how == RaidEnd::Left && (by.empty() || std::find(by.begin(), by.end(), result.exit) != by.end());
    // What was to be found has to be there still, now that you are home.
    Facts f;
    for (const Thing& t : home) f.has[t.stack.item] += t.stack.count;
    for (const FirstRaid::Goal& g : r->goals)
        for (const Condition& c : g.until)
            if (c.word == "have") o.met = o.met && holds(c, f);
    o.says = o.met ? r->done : r->failed;
    if (o.met) {
        int n = r->handsIn.count;
        for (Thing& t : home)
            if (n > 0 && t.stack.item == r->handsIn.id) n -= t.stack.split(n).count;
        std::erase_if(home, [](const Thing& t) { return t.stack.empty(); });
        o.money = r->money;
        o.gives = r->gives;
        ++m_next;
        o.last = !due();
    }
    begin();
    return o;
}

// --- Saving -----------------------------------------------------------------------------------

Json FirstRaids::save() const {
    const FirstRaid* r = due();
    return {{"next", r ? r->id : ""}, {"told", m_told}, {"did", m_did}, {"walked", m_walked}, {"hint", m_hint}, {"hintTime", m_hintTime}};
}

bool FirstRaids::load(const Json& j) {
    if (j.is_null()) {
        skip();
        return true;
    }
    std::string next, hint;
    float walked = 0.0f, time = 0.0f;
    if (!j.is_object() || !fromSave(j, "next", next) || !fromSave(j, "walked", walked) || !fromSave(j, "hint", hint) || !fromSave(j, "hintTime", time)) return false;
    std::set<std::string> told, did;
    for (const auto& [key, to] : {std::pair<const char*, std::set<std::string>*>{"told", &told}, {"did", &did}}) {
        if (!j.contains(key) || !j[key].is_array()) return false;
        for (const Json& s : j[key]) {
            if (!s.is_string()) return false;
            to->insert(s.get<std::string>());
        }
    }
    const auto at = std::find_if(m_data.raids.begin(), m_data.raids.end(), [&](const FirstRaid& r) { return r.id == next; });
    begin();
    m_next = static_cast<int>(at - m_data.raids.begin()); // one the game no longer has: past them
    m_told = std::move(told);
    m_did = std::move(did);
    m_walked = std::isfinite(walked) ? walked : 0.0f;
    m_hint = std::move(hint);
    m_hintTime = std::isfinite(time) ? time : 0.0f;
    return true;
}

} // namespace wl
