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
    {"hunted", After::Nothing}, // one is after you
    {"case", After::Number},    // a sealed one is this near
    {"wreck", After::Number},   // one to search
    {"gate", After::Number},    // a way out that can be used now
    {"skip", After::Number},
    {"boat", After::Number},
    {"health", After::Number},  // so much or less
    {"rounds", After::Number},  // in the gun, or fewer
    {"have", After::Name},      // an item, on you
    {"at", After::Name},        // you have been at this site
    {"there", After::Number},   // you have been this near to the place of the goal
    {"gun", After::Nothing},    // in its place
    {"packed", After::Nothing}, // the only one is in the bag, and no case is open: there the same key does something else
    {"searching", After::Nothing}, // a case is open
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

// What stands at one of loot.json's sites on this land.
std::optional<Loot::Site::Place> placeOf(const RaidLand& land, const LootData& loot, const std::string& site, int place) {
    const auto i = static_cast<size_t>(place);
    for (const Loot::Site& s : land.lootSites()) {
        if (s.id != site) continue;
        if (!s.places.empty()) return place >= 0 && i < s.places.size() ? std::optional(s.places[i]) : std::nullopt;
        const auto at = loot.sites.find(site);
        if (at == loot.sites.end() || place < 0 || i >= at->second.places.size()) return std::nullopt;
        Loot::Site::Place p{at->second.places[i].spot, at->second.places[i].piece, "", 1, true};
        p.spot.position += s.origin;
        return p;
    }
    return std::nullopt;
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
Conditions conditions(const Json& j, const char* key, const std::string& in) { // "sees 40, have decoy_bell or at Causeway"
    std::string text;
    take(j, key, text, in);
    Conditions out;
    if (text.empty()) return out;
    out.emplace_back();
    const auto add = [&](std::string one) {
        one.erase(0, one.find_first_not_of(' '));
        one.erase(one.find_last_not_of(' ') + 1);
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
        out.back().push_back(std::move(c));
    };
    constexpr const char* kOr = " or ";
    for (size_t at = 0; at <= text.size();) {
        const size_t comma = std::min(text.find(',', at), text.size()), other = std::min(text.find(kOr, at), text.size()), end = std::min(comma, other);
        add(text.substr(at, end - at));
        if (other < comma) out.emplace_back();
        at = other < comma ? end + 4 : end + 1;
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
    only(j, in, {"id", "name", "about", "danger", "keys", "clock", "damage", "notice", "safe", "radio", "start", "exits", "kit", "machines", "case sites", "cases", "things", "goals", "hands in", "money", "gives", "done", "failed", "hints"});
    take(j, "name", r.name, in, true);
    take(j, "about", r.about, in, true);
    take(j, "danger", r.danger, in, true);
    r.keys = names(j, "keys", in);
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
    const auto isExit = [&](const std::string& name) {
        if (!r.exits.empty() && std::find(r.exits.begin(), r.exits.end(), name) == r.exits.end()) wrong(in + ": \"" + name + "\" is not among its ways out");
    };
    r.kit = things(j, "kit", loot, in);
    if (r.safe == r.kit.empty()) wrong(in + (r.safe ? ": a safe raid needs a kit" : ": only a safe raid has a kit"));

    r.allMachines = !j.contains("machines");
    for (const Json& m : list(j, "machines", in)) {
        FirstRaid::Machine one;
        if (m.is_string()) {
            one.id = m.get<std::string>();
        } else {
            only(m, in + " machine", {"id", "kind", "from", "round"});
            take(m, "id", one.id, in + " machine", true);
            std::string kind;
            take(m, "kind", kind, one.id, true);
            one.own = true;
            one.kind = kindOf(kind, one.id);
            if (m.contains("from")) one.from = place(m["from"], one.id + " from");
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
        only(goals[i], at, {"line", "until", "mark", "to", "leave"});
        FirstRaid::Goal g;
        take(goals[i], "line", g.line, at, true);
        g.until = conditions(goals[i], "until", at);
        g.leave = names(goals[i], "leave", at);
        for (const std::string& e : g.leave) isExit(e);
        std::string mark;
        take(goals[i], "mark", mark, at);
        using Mark = FirstRaid::Goal::Mark;
        const std::map<std::string, Mark> marks{{"", Mark::None}, {"case", Mark::Case}, {"exit", Mark::Exit}, {"machine", Mark::Machine}, {"place", Mark::Place}};
        const auto found = marks.find(mark);
        if (found == marks.end()) wrong(at + ": nothing can be marked with \"" + mark + "\"");
        g.mark = found->second;
        if (goals[i].contains("to")) g.to = place(goals[i]["to"], at + " to");
        if (g.mark == Mark::Place && !g.to) wrong(at + " marks a place, and there is no \"to\"");
        for (const All& all : g.until)
            for (const Condition& c : all)
                if (c.word == "there" && !g.to) wrong(at + ": \"there\" needs a \"to\"");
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
        only(h, at, {"id", "text", "open", "when", "gone", "stays", "now", "pack"});
        take(h, "text", one.text, at, true);
        take(h, "open", one.open, at);
        one.when = conditions(h, "when", at);
        one.gone = conditions(h, "gone", at);
        take(h, "stays", one.stays, at);
        take(h, "now", one.now, at);
        take(h, "pack", one.pack, at);
        if (one.when.empty()) wrong(at + " needs a \"when\"");
        for (const Conditions* c : {&one.when, &one.gone})
            for (const std::vector<Condition>& all : *c)
                if (std::any_of(all.begin(), all.end(), [](const Condition& w) { return w.word == "there"; })) wrong(at + ": \"there\" is for goals only");
        if (!one.open.empty() && !one.pack) wrong(at + ": \"open\" needs \"pack\"");
        if (keyText(one.text + one.open, false, {}).find('{') != std::string::npos) wrong(at + " asks for a key there isn't");
        r.hints.push_back(std::move(one));
    }
    return r;
}

} // namespace

// --- Places -----------------------------------------------------------------------------------

std::optional<vec3> SitePlace::position(const RaidLand& land) const {
    const std::optional<vec3> middle = land.middle(site);
    if (!middle) return std::nullopt;
    const float x = middle->x + at.x, z = middle->z + at.y;
    return vec3(x, land.height(x, z) + up, z);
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
            only(in, "hint times", {"until next", "at least", "stays", "again", "most"});
            take(in, "until next", t.untilNext, "hint times");
            take(in, "at least", t.atLeast, "hint times");
            take(in, "stays", t.stays, "hint times");
            take(in, "again", t.again, "hint times");
            take(in, "most", t.most, "hint times");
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

bool FirstRaidData::fits(const RaidLand& land, const LootData& loot, std::string* error) const {
    const std::vector<ExitPlace> exits = land.map().exits;
    const std::vector<Post> posts = land.field().posts;
    const std::vector<RaidLand::Low> sites = land.sites();
    std::string bad;
    for (const FirstRaid& r : raids) {
        const auto no = [&](const std::string& what) {
            if (bad.empty()) bad = "\"" + r.id + "\": " + land.about() + " has no " + what;
        };
        const auto at = [&](const std::optional<SitePlace>& p) {
            if (p && !p->position(land)) no("site \"" + p->site + "\"");
        };
        const auto name = [&](const Conditions& any) {
            for (const All& all : any)
                for (const Condition& c : all)
                    if (c.word == "at" && std::none_of(sites.begin(), sites.end(), [&](const RaidLand::Low& s) { return s.name == c.what; })) no("site \"" + c.what + "\"");
        };
        const auto way = [&](const std::string& e) {
            if (std::none_of(exits.begin(), exits.end(), [&](const ExitPlace& p) { return p.name == e; })) no("way out \"" + e + "\"");
        };
        at(r.start);
        for (const std::string& e : r.exits) way(e);
        for (const FirstRaid::Machine& m : r.machines) {
            if (!m.own && std::none_of(posts.begin(), posts.end(), [&](const Post& p) { return p.id == m.id; })) no("machine \"" + m.id + "\"");
            at(m.from);
            for (const SitePlace& p : m.round) at(p);
        }
        for (const FirstRaid::Case& c : r.cases)
            if (!placeOf(land, loot, c.site, c.place)) no("place " + std::to_string(c.place) + " at \"" + c.site + "\"");
        for (const FirstRaid::Thing& t : r.things) at(t.at);
        for (const FirstRaid::Goal& g : r.goals) {
            at(g.to);
            name(g.until);
            for (const std::string& e : g.leave) way(e);
        }
        for (const FirstRaid::Hint& h : r.hints) name(h.when), name(h.gone);
    }
    if (error) *error = bad;
    return bad.empty();
}

// --- Keys -------------------------------------------------------------------------------------

std::string keyText(const std::string& text, bool pad, const ControlSettings& c) {
    // As in the controls of the pause page (RaidHud.cpp).
    const std::string crouch = c.crouchHold ? "Hold " : "Press ", aim = c.aimToggle ? "Press " : "Hold ";
    const std::pair<const char*, std::string> keys[] = {
        {"walk", pad ? "[Left stick]" : "[W] [A] [S] [D]"},
        {"look", pad ? "[Right stick]" : "[Mouse]"},
        {"sprint", pad ? "Click [Left stick]" : c.sprintToggle ? "Press [Shift]" : "Hold [Shift]"},
        {"crouch", crouch + (pad ? "[B]" : "[Ctrl]")},
        {"climb", pad ? "Hold [A]" : "Hold [Space]"},
        {"open", pad ? "Press [X]" : "Press [E]"},
        {"pack", pad ? "Press [View]" : "Press [Tab]"},
        {"place", pad ? "[RB]" : "[E]"},
        {"ways", pad ? "Hold [LB]" : "Hold [V]"},
        {"aim", aim + (pad ? "[LT]" : "[Right mouse]")},
        {"fire", pad ? "[RT]" : "[Left mouse]"},
        {"reload", pad ? "Press [X]" : "Press [R]"},
        {"bandage", pad ? "Press [D-pad down]" : "Press [H]"},
        {"bell", pad ? "Hold [D-pad right]" : "Hold [4]"},
    };
    std::string out = text;
    for (const auto& [name, says] : keys) {
        const std::string token = std::string("{") + name + "}";
        for (size_t at; (at = out.find(token)) != std::string::npos;) {
            std::string put = says;
            const bool begins = at == 0 || (at >= 2 && out[at - 2] == '.');
            if (!begins && put[0] != '[') put[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(put[0])));
            out.replace(at, token.size(), put);
        }
    }
    return out;
}

std::string plainText(std::string keys) {
    std::erase_if(keys, [](char c) { return c == '[' || c == ']'; });
    return keys;
}

// --- Which one --------------------------------------------------------------------------------

const FirstRaid* FirstRaids::due() const { return m_next < static_cast<int>(m_data.raids.size()) ? &m_data.raids[static_cast<size_t>(m_next)] : nullptr; }

void FirstRaids::startOver() {
    m_next = 0;
    m_known.clear();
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
    m_said.clear();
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
    const RaidLand& land = game.ground();
    if (const FirstRaid* f = due()) {
        // What this land has not is left out: FirstRaidData::fits() says so, and a test asks it of the shipped files.
        p.exits = f->exits;
        if (f->start)
            if (const auto at = f->start->position(land)) p.start = Spot{*at, math::radians(f->start->yaw)};
        if (!f->allMachines) {
            const std::vector<Post> usual = land.field().posts;
            p.posts.emplace();
            for (const FirstRaid::Machine& m : f->machines) {
                if (!m.own) {
                    if (const auto u = std::find_if(usual.begin(), usual.end(), [&](const Post& u) { return u.id == m.id; }); u != usual.end()) p.posts->push_back(*u);
                    continue;
                }
                Post post;
                post.id = m.id;
                post.kind = m.kind;
                for (const SitePlace& at : m.round)
                    if (const auto on = at.position(land)) post.route.push_back(*on);
                if (post.route.empty()) continue;
                const SitePlace& first = m.from ? *m.from : m.round.front();
                post.at = {first.position(land).value_or(post.route.front()), math::radians(first.yaw)};
                // It fights around its round, and on its way there.
                constexpr float kAround = 18.0f; // m, as the machines of the Flats (FlatsLand.cpp)
                const vec2 at(post.at.position.x, post.at.position.z);
                post.home = {at, at};
                for (const vec3& on : post.route) post.home = {glm::min(post.home.min, vec2(on.x, on.z)), glm::max(post.home.max, vec2(on.x, on.z))};
                post.home = {post.home.min - vec2(kAround), post.home.max + vec2(kAround)};
                p.posts->push_back(std::move(post));
            }
        }
        if (!f->allLoot) p.cases = f->sites;
        for (const FirstRaid::Case& c : f->cases) {
            const auto at = placeOf(land, loot, c.site, c.place);
            if (!at) continue;
            RaidPlan::Case one{c.site, *at, {}};
            for (const KitItem& k : c.holds) one.holds.push_back({k.id, k.count});
            p.more.push_back(std::move(one));
        }
        for (const FirstRaid::Thing& t : f->things)
            if (const auto at = t.at.position(land)) p.things.push_back({t.item.id, t.item.count, *at});
    }
    game.plan(std::move(p));
}

// --- What is going on -------------------------------------------------------------------------

FirstRaids::Facts FirstRaids::look(const RaidGame& game, const Screen& screen) const {
    Facts f;
    f.pack = screen.pack;
    f.searching = screen.searching;
    if (!game.raid()) return f;
    const Raid& raid = *game.raid();
    const Sim& sim = game.sim();
    const PlayerMotor& motor = sim.motor();
    const auto far = [&](const vec3& p) { return glm::length(p - f.feet); };
    const auto nearer = [](float& to, float d) { to = std::min(to, d); };
    f.seconds = raid.seconds();
    f.phase = raid.phase();
    f.feet = motor.feet();
    f.site = game.ground().siteAt(f.feet);
    if (const FirstRaid* r = due())
        for (const FirstRaid::Goal& g : r->goals) {
            const std::optional<vec3> to = g.to ? g.to->position(game.ground()) : std::nullopt;
            f.to.push_back(to ? glm::length(vec2(to->x - f.feet.x, to->z - f.feet.z)) : 1.0e9f);
        }
    f.health = sim.health();
    if (motor.crouched() && motor.state() == MoveState::Ground) f.does.insert("crouched");
    if (motor.sprinting()) f.does.insert("sprinted");
    if (motor.state() == MoveState::Climb) f.does.insert("climbed");
    if (sim.bandaging()) f.does.insert("bandaged");
    if (screen.ways) f.does.insert("ways");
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

    const vec3 eye = sim.camera(1.0f).eye, ahead = yawForward(sim.yaw());
    for (const auto& r : sim.robots()) {
        if (r->dead()) continue;
        const float d = far(r->position());
        nearer(f.machine, d);
        f.notice = std::max(f.notice, r->mood() == Mood::Hostile ? 1.0f : r->notice());
        if (d > kFarthest) continue;
        const vec3 to = r->eye() - eye;
        const float length = glm::length(to);
        if (length < 0.1f || glm::dot(to, ahead) < 0.7f * length || sim.physics().raycast(Ray{eye, to / length}, length, kLayerWorld)) continue;
        nearer(f.seen, d);
        if (r->kind() == RobotKind::Bulwark || r->kind() == RobotKind::Locker || r->kind() == RobotKind::Gantry) nearer(f.heavy, d);
    }
    for (const Loot::Case& c : game.loot().cases()) {
        if (c.bag) continue;
        if (c.sealed) nearer(c.machine.empty() ? f.sealed : f.wreck, far(c.spot.position));
        else f.does.insert(c.machine.empty() ? "opened" : "searched");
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

bool FirstRaids::holds(const Condition& c, const Facts& f, size_t goal) const {
    const std::string& w = c.word;
    const auto way = [&](ExitKind k) { return f.exits.contains(k) && f.exits.at(k) <= c.number; };
    if (w == "seconds") return f.seconds >= static_cast<double>(c.number);
    if (w == "walked") return m_walked >= c.number;
    if (w == "goal") return static_cast<float>(m_goal + 1) == c.number;
    if (w == "there") return m_did.contains("there " + std::to_string(goal));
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
    if (w == "hunted") return f.notice >= 1.0f;
    if (w == "have") return f.has.contains(c.what);
    if (w == "at") return m_did.contains("at " + c.what);
    if (w == "gun") return f.gunHeld;
    if (w == "packed") return f.gunPacked && !f.searching;
    if (w == "searching") return f.searching;
    if (w == "coming") return f.coming;
    if (w == "flood") return f.phase >= Phase::Flood;
    return m_did.contains(w);
}
bool FirstRaids::holds(const Conditions& any, const Facts& f, size_t goal) const {
    return std::any_of(any.begin(), any.end(), [&](const All& all) { return std::all_of(all.begin(), all.end(), [&](const Condition& c) { return holds(c, f, goal); }); });
}

void FirstRaids::step(const Facts& f, float dt, bool hints) {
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
    for (size_t i = 0; i < r->goals.size() && i < f.to.size(); ++i)
        for (const All& all : r->goals[i].until)
            for (const Condition& c : all)
                if (c.word == "there" && f.to[i] <= c.number) m_did.insert("there " + std::to_string(i));

    // What you have can be lost again, so it is looked at anew each time.
    m_goal = 0;
    while (m_goal + 1 < r->goals.size() && holds(r->goals[m_goal].until, f, m_goal)) ++m_goal;
    if (hints) stepHints(*r, f, dt);
    else m_hint.clear();
}

// One at a time, and a while without any between two. What you do unasked is never said; what you were told and did
// not do is said again later, a few times.
void FirstRaids::stepHints(const FirstRaid& r, const Facts& f, float dt) {
    const FirstRaidData::HintTimes& t = m_data.times;
    for (auto& [id, said] : m_said) said.rests = std::max(said.rests - dt, 0.0f);
    const FirstRaid::Hint* shows = hint();
    const auto waits = [&](const FirstRaid::Hint& h) { return f.pack && !h.pack && !h.now; };
    if (shows && waits(*shows)) { // as if it had not been said
        Said& said = m_said[shows->id];
        --said.times;
        said.rests = 0.0f;
        m_hint.clear();
        m_quiet = t.untilNext;
        shows = nullptr;
    }
    for (const FirstRaid::Hint& h : r.hints)
        if (&h != shows && holds(h.gone, f, m_goal)) m_known.insert(h.id); // you know that already
    if (shows) {
        m_hintTime += dt;
        const bool done = holds(shows->gone, f, m_goal);
        if (done) m_known.insert(shows->id);
        if (m_hintTime >= (done ? t.atLeast : shows->stays)) m_hint.clear(), m_quiet = 0.0f;
    } else {
        m_quiet += dt;
    }
    for (const FirstRaid::Hint& h : r.hints) {
        if (h.id == m_hint || m_known.contains(h.id) || waits(h)) continue;
        if (!m_hint.empty() && (!h.now || (shows->now && &h > shows) || m_hintTime < t.atLeast)) continue;
        if (m_hint.empty() && !h.now && m_quiet < t.untilNext) continue;
        Said& said = m_said[h.id];
        if (said.rests > 0.0f || said.times >= (h.gone.empty() ? 1 : t.most) || !holds(h.when, f, m_goal)) continue;
        ++said.times;
        said.rests = h.stays + t.again;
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
    case FirstRaid::Goal::Mark::Case:
        if (const auto at = placeOf(game.ground(), game.loot().data(), r->cases.front().site, r->cases.front().place)) {
            const Container* c = game.loot().data().container(at->piece);
            offer(at->spot.position + vec3(0, (c ? c->mount + c->size.y : 1.0f) + 0.4f, 0)); // over its lid
        }
        break;
    case FirstRaid::Goal::Mark::Place:
        if (const auto at = g->to->position(game.ground())) offer(*at + vec3(0, 1.0f, 0));
        break;
    case FirstRaid::Goal::Mark::Exit:
        for (size_t i = 0; i < raid.exits(); ++i) {
            const ExitPlace& p = raid.place(i);
            if (!g->leave.empty() && std::find(g->leave.begin(), g->leave.end(), p.name) == g->leave.end()) continue;
            const Raid::ExitState state = raid.exit(i).state;
            const bool here = state == Raid::ExitState::Coming || state == Raid::ExitState::Here;
            if (state == Raid::ExitState::Used || raid.window(i).from >= kNever) continue;
            // One that is on its way before all, and what can't be used yet last. A buoy is a small tower.
            offer(raid.afloat(here ? p.board : p.at) + vec3(0, p.kind == ExitKind::Boat && !here ? 3.8f : 2.0f, 0), here ? -1.0e4f : raid.open(i) ? 0.0f : 1.0e4f);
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
        for (const All& all : g.until)
            for (const Condition& c : all)
                if (c.word == "have") o.met = o.met && holds(c, f, 0);
    o.says = o.met ? r->done : r->failed;
    if (o.met) {
        int n = r->handsIn.count;
        for (Thing& t : home)
            if (n > 0 && t.stack.item == r->handsIn.id) n -= t.stack.split(n).count;
        std::erase_if(home, [](const Thing& t) { return t.stack.empty(); });
        o.took = r->handsIn.id;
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
    Json said = Json::object();
    for (const auto& [id, s] : m_said)
        if (s.times > 0) said[id] = {s.times, s.rests};
    return {{"next", r ? r->id : ""}, {"known", m_known}, {"said", said}, {"did", m_did}, {"walked", m_walked}, {"hint", m_hint}, {"hintTime", m_hintTime}};
}

bool FirstRaids::load(const Json& j) {
    if (j.is_null()) {
        skip();
        return true;
    }
    std::string next, hint;
    float walked = 0.0f, time = 0.0f;
    if (!j.is_object() || !fromSave(j, "next", next) || !fromSave(j, "walked", walked) || !fromSave(j, "hint", hint) || !fromSave(j, "hintTime", time)) return false;
    std::set<std::string> known, did;
    for (const auto& [key, to] : {std::pair<const char*, std::set<std::string>*>{"known", &known}, {"did", &did}}) {
        if (!j.contains(key) || !j[key].is_array()) return false;
        for (const Json& s : j[key]) {
            if (!s.is_string()) return false;
            to->insert(s.get<std::string>());
        }
    }
    std::map<std::string, Said> said;
    if (!j.contains("said") || !j["said"].is_object()) return false;
    for (const auto& [id, s] : j["said"].items()) {
        if (!s.is_array() || s.size() != 2 || !s[0].is_number_integer() || !s[1].is_number()) return false;
        said[id] = {s[0].get<int>(), s[1].get<float>()};
    }
    const auto at = std::find_if(m_data.raids.begin(), m_data.raids.end(), [&](const FirstRaid& r) { return r.id == next; });
    begin();
    m_next = static_cast<int>(at - m_data.raids.begin()); // one the game no longer has: past them
    m_known = std::move(known);
    m_said = std::move(said);
    m_did = std::move(did);
    m_walked = std::isfinite(walked) ? walked : 0.0f;
    m_hint = std::move(hint);
    m_hintTime = std::isfinite(time) ? time : 0.0f;
    return true;
}

} // namespace wl
