#include "WalkedRaid.h"
#include "PackCarried.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>

namespace wl {

namespace {

constexpr float kHealth = 100.0f, kBandage = 40.0f;
constexpr double kBandageTime = 4.0; // s, with looking for a corner

double d(float v) { return static_cast<double>(v); }
float f(double v) { return static_cast<float>(v); }
double flat(const vec3& a, const vec3& b) { return d(glm::length(vec2(a.x - b.x, a.z - b.z))); }

double gauss(Dice& dice) {
    const double u = std::max(d(dice.share()), 1.0e-7), v = d(dice.share());
    return std::sqrt(-2.0 * std::log(u)) * std::cos(2.0 * math::kPi * v);
}
// How many standard deviations up a share of them lies (Acklam's middle and tails, good to a few thousandths).
double deviations(double share) {
    share = std::clamp(share, 0.001, 0.999);
    if (share > 0.5) return -deviations(1.0 - share);
    const double t = std::sqrt(-2.0 * std::log(share));
    return -(t - (2.515517 + 0.802853 * t + 0.010328 * t * t) / (1.0 + 1.432788 * t + 0.189269 * t * t + 0.001308 * t * t * t));
}

// Nearest point of a machine's round to a way from a to b, seen from above.
struct Near {
    double distance = 1.0e9;
    vec3 at{0.0f}; // on the way
};
vec3 onto(const vec3& p, const vec3& a, const vec3& b) {
    const vec2 ab(b.x - a.x, b.z - a.z), ap(p.x - a.x, p.z - a.z);
    const float l = glm::dot(ab, ab);
    return l < 1.0e-4f ? a : a + (b - a) * math::saturate(glm::dot(ab, ap) / l);
}
Near nearest(const std::vector<vec3>& round, const vec3& a, const vec3& b) {
    Near n;
    const auto look = [&](const vec3& onRound) {
        const vec3 p = onto(onRound, a, b);
        if (const double far = flat(p, onRound); far < n.distance) n = {far, p};
    };
    for (size_t i = 0; i < round.size(); ++i) {
        look(round[i]);
        if (round.size() < 2) break;
        const vec3 &from = round[i], &to = round[(i + 1) % round.size()];
        look(0.5f * (from + to));
        look(onto(a, from, to));
        look(onto(b, from, to));
    }
    return n;
}

const char* kindOf(RobotKind k) { // as in loot.json
    switch (k) {
    case RobotKind::Lark: return "lark";
    case RobotKind::Picker: return "picker";
    case RobotKind::Drover: return "drover";
    case RobotKind::Locker: return "locker";
    case RobotKind::Bulwark: return "bulwark";
    case RobotKind::Gantry: return "gantry";
    default: return "";
    }
}

// From how far a machine can see you: the "Sees You At" of robots.json.
double sees(const std::string& kind) {
    return kind == "picker" ? 25.0 : kind == "lark" ? 40.0 : kind == "locker" ? 50.0 : kind == "bulwark" ? 60.0 : 45.0;
}
// GUESS: how often somebody who runs gets away.
double getsAway(const std::string& kind, int skill) {
    const double usual = kind == "picker" ? 0.30 : kind == "lark" ? 0.40 : kind == "drover" ? 0.62 : kind == "locker" ? 0.74 : 0.80;
    return std::clamp(usual + 0.12 * (skill - FightTable::kUsual), 0.0, 0.95);
}

} // namespace

// --- Fights -----------------------------------------------------------------------------------

int FightTable::tier(const std::string& gun) {
    static const std::map<std::string, int> kTiers = {{"bodkin", 0}, {"scupper", 1}, {"gaff", 1}, {"halyard", 2}, {"sprat", 2}, {"fid", 2},
                                                      {"longshore", 3}, {"windlass", 3}, {"donkey", 3}, {"keelson", 4}, {"bollard", 4}, {"kedge", 4}};
    const auto t = kTiers.find(gun);
    return t == kTiers.end() ? 0 : t->second;
}

// A first run of wrackline_fight_sim (40 duels each with every gun, level I, no bandages, no vest), the guns of a tier taken
// together: seconds, damage, rounds, share not lost. In a line the Bodkin, then tiers 1 to 4. Its bot is made up as well.
const std::map<std::string, std::array<std::array<FightOdds, 5>, 3>> kGuess = {
    {"lark",
     {{{{{4, 0, 7, 1.00f}, {6, 9, 5, 1.00f}, {4, 0, 10, 1.00f}, {4, 6, 8, 1.00f}, {4, 1, 4, 1.00f}}},
       {{{4, 0, 7, 1.00f}, {5, 3, 4, 1.00f}, {3, 0, 9, 1.00f}, {3, 2, 6, 1.00f}, {2, 0, 4, 1.00f}}},
       {{{2, 0, 5, 1.00f}, {4, 0, 3, 1.00f}, {1, 0, 7, 1.00f}, {2, 0, 5, 1.00f}, {1, 0, 3, 1.00f}}}}}},
    {"picker",
     {{{{{4, 0, 11, 1.00f}, {4, 0, 6, 1.00f}, {4, 0, 20, 1.00f}, {3, 0, 11, 1.00f}, {4, 0, 7, 1.00f}}},
       {{{3, 0, 6, 1.00f}, {2, 0, 4, 1.00f}, {2, 0, 8, 1.00f}, {1, 0, 5, 1.00f}, {1, 0, 3, 1.00f}}},
       {{{1, 0, 4, 1.00f}, {1, 0, 3, 1.00f}, {1, 0, 5, 1.00f}, {1, 0, 4, 1.00f}, {1, 0, 2, 1.00f}}}}}},
    {"drover",
     {{{{{20, 65, 32, 0.75f}, {16, 68, 17, 0.78f}, {15, 61, 49, 0.73f}, {12, 55, 25, 0.73f}, {13, 57, 18, 0.77f}}},
       {{{15, 15, 26, 1.00f}, {13, 19, 14, 0.96f}, {14, 13, 34, 1.00f}, {9, 17, 18, 0.98f}, {10, 13, 14, 1.00f}}},
       {{{13, 6, 23, 1.00f}, {10, 3, 12, 1.00f}, {11, 3, 27, 1.00f}, {8, 2, 15, 1.00f}, {8, 2, 11, 1.00f}}}}}},
    {"locker",
     {{{{{10, 18, 20, 1.00f}, {8, 13, 10, 1.00f}, {9, 20, 34, 1.00f}, {6, 10, 14, 1.00f}, {7, 16, 11, 1.00f}}},
       {{{9, 11, 20, 1.00f}, {10, 8, 11, 1.00f}, {11, 11, 26, 1.00f}, {7, 6, 13, 1.00f}, {8, 7, 11, 1.00f}}},
       {{{8, 1, 16, 1.00f}, {8, 1, 9, 1.00f}, {10, 3, 20, 1.00f}, {7, 1, 11, 1.00f}, {6, 1, 9, 1.00f}}}}}},
    {"bulwark",
     {{{{{18, 128, 43, 0.18f}, {18, 102, 20, 0.44f}, {19, 111, 66, 0.32f}, {15, 78, 31, 0.61f}, {18, 99, 28, 0.50f}}},
       {{{23, 44, 62, 0.85f}, {22, 43, 24, 0.88f}, {20, 34, 77, 0.96f}, {15, 21, 30, 0.97f}, {18, 33, 28, 0.92f}}},
       {{{22, 14, 50, 1.00f}, {21, 7, 23, 1.00f}, {20, 8, 66, 0.99f}, {15, 4, 27, 1.00f}, {18, 4, 25, 1.00f}}}}}},
    {"gantry",
     {{{{{28, 50, 78, 0.90f}, {29, 52, 37, 0.85f}, {21, 41, 96, 0.97f}, {21, 33, 46, 0.97f}, {22, 39, 40, 0.94f}}},
       {{{25, 22, 77, 1.00f}, {31, 25, 36, 0.99f}, {22, 18, 93, 1.00f}, {21, 15, 42, 1.00f}, {23, 16, 37, 1.00f}}},
       {{{26, 8, 75, 1.00f}, {29, 8, 35, 1.00f}, {22, 7, 90, 1.00f}, {22, 5, 40, 1.00f}, {23, 6, 37, 1.00f}}}}}}};
FightOdds FightTable::of(const std::string& robot, const std::string& gun, int skill, int level, int parts) const {
    skill = std::clamp(skill, kSlow, kGood);
    const auto t = static_cast<size_t>(tier(gun));
    const auto guess = [&](int s) -> const FightOdds* {
        const auto g = kGuess.find(robot);
        return g == kGuess.end() ? nullptr : &g->second[static_cast<size_t>(s)][t];
    };
    const auto better = [](FightOdds o, float by) { return FightOdds{o.seconds * (1.0f - by), o.damage * (1.0f - by), o.rounds, 1.0f - (1.0f - o.wins) * (1.0f - 1.5f * by)}; };
    // From one raider's numbers to another's, by how the table's differ.
    const auto as = [&](FightOdds o, int from) {
        const FightOdds *a = guess(from), *b = guess(skill);
        if (from == skill || !a) return o;
        const auto times = [](float x, float y) { return std::clamp((y + 1.0f) / (x + 1.0f), 0.05f, 12.0f); };
        return FightOdds{o.seconds * times(a->seconds, b->seconds), o.damage * times(a->damage, b->damage), o.rounds * times(a->rounds, b->rounds), 1.0f - std::min((1.0f - o.wins) * times(a->damage, b->damage), 0.98f)};
    };
    const float fromParts = 0.01f * static_cast<float>(parts); // a GUESS as well: one part of tier 2 is worth 2%
    for (const std::string& what : {gun, "tier " + std::to_string(t)}) {
        if (t == 0 && what != gun) break; // the Bodkin is no match for the other guns of its tier
        for (const int s : {skill, static_cast<int>(kUsual)})
            for (int l = level; l >= 1; --l)
                if (const auto m = m_measured.find({robot, what, s, l}); m != m_measured.end()) return better(as(m->second, s), 0.04f * static_cast<float>(level - l) + fromParts);
    }
    if (const FightOdds* g = guess(skill)) return better(*g, 0.04f * static_cast<float>(level - 1) + fromParts);
    return {};
}

bool FightTable::parse(const std::string& text, std::string* error) {
    std::map<Key, FightOdds> read;
    const auto skillOf = [](const std::string& name) {
        const int s = name == "slow" ? kSlow : name == "usual" ? kUsual : name == "good" ? kGood : -1;
        if (s < 0) throw std::runtime_error("no raider is called " + name + ": slow, usual or good");
        return s;
    };
    const auto checked = [](const Key& k, const FightOdds& o) {
        if (!(o.seconds >= 0.0f) || !(o.damage >= 0.0f) || !(o.rounds >= 0.0f) || !(o.wins >= 0.0f && o.wins <= 1.0f)) throw std::runtime_error("a fight with a " + k.robot + " has a number out of range");
        return o;
    };
    try {
        if (const size_t at = text.find_first_not_of(" \t\r\n"); at != std::string::npos && text[at] != '{') {
            // What wrackline_fight_sim --csv writes: a line for each gun, robot, skill and level.
            std::istringstream lines(text);
            std::string line;
            const auto cells = [&] {
                std::vector<std::string> out;
                std::istringstream in(line);
                for (std::string c; std::getline(in, c, ',');) out.push_back(c.empty() || c.back() != '\r' ? c : c.substr(0, c.size() - 1));
                return out;
            };
            std::getline(lines, line);
            const std::vector<std::string> head = cells();
            const auto column = [&](const char* name) {
                const auto c = std::find(head.begin(), head.end(), name);
                if (c == head.end()) throw std::runtime_error(std::string("neither JSON nor a table with a column ") + name);
                return static_cast<size_t>(c - head.begin());
            };
            const size_t way = column("way"), skill = column("skill"), gun = column("gun"), level = column("level"), robots = column("robots"), seconds = column("seconds_any_end"), damage = column("damage_taken"), rounds = column("rounds"),
                         died = column("died");
            while (std::getline(lines, line)) {
                const std::vector<std::string> c = cells();
                if (c.size() < head.size() || c[way] != "fights" || c[robots].find('+') != std::string::npos) continue; // duels only
                Key k{c[robots], c[gun], skillOf(c[skill]), std::stoi(c[level])};
                std::transform(k.gun.begin(), k.gun.end(), k.gun.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
                // Out of rounds or of time is not lost: whether there are rounds enough is seen to in the raid.
                read[k] = checked(k, {std::stof(c[seconds]), std::stof(c[damage]), std::stof(c[rounds]), 1.0f - std::stof(c[died])});
            }
            if (read.empty()) throw std::runtime_error("not one duel in it");
        } else {
            const Json all = Json::parse(text, nullptr, true, true);
            for (const Json& j : all.at("fights")) {
                const Key k{j.at("robot").get<std::string>(), j.contains("gun") ? j["gun"].get<std::string>() : "tier " + std::to_string(j.at("tier").get<int>()), skillOf(j.value("skill", std::string("usual"))), j.value("level", 1)};
                read[k] = checked(k, {j.at("seconds").get<float>(), j.at("damage").get<float>(), j.at("rounds").get<float>(), j.at("wins").get<float>()});
            }
        }
    } catch (const std::exception& e) {
        if (error) *error = std::string("the fights: ") + e.what();
        return false;
    }
    m_measured = std::move(read);
    return true;
}

// --- The raiders ------------------------------------------------------------------------------

Walker Walker::slow() { return {"slow", FightTable::kSlow, 0.5f, 0.25f, 19.0f, 0.65f, 1.25f, Walker().caught, 60.0f, 75.0f, 0}; }
Walker Walker::usual() { return {}; }
Walker Walker::good() { return {"good", FightTable::kGood, 0.5f, 0.55f, 8.0f, 0.92f, 0.7f, Walker().caught, 60.0f, 20.0f, 0}; }

// --- The map ----------------------------------------------------------------------------------

struct WalkedRaid::Ground {
    World world;
    PhysicsWorld physics{world};
    Art art; // nothing is drawn
    Loot loot;
    explicit Ground(const LootData& items) : loot(world, physics, art, items) {}
};

WalkedMap::WalkedMap(const LootData& data, const RaidRules& r, const MovementTuning& m, std::shared_ptr<const FlatsLand> flats, const Worth& worth, int tries)
    : items(data), rules(r), move(m), land(std::move(flats)), tide(rules, Difficulty::Fair), map(land->map()), times(forecast(*land, rules, Difficulty::Fair)), start(land->start()), lootSites(land->lootSites()),
      m_heights(static_cast<size_t>(kGrid) * kGrid) {
    constexpr float kHalf = 0.5f * FlatsLand::kSize, kStep = FlatsLand::kSize / static_cast<float>(kGrid - 1);
    for (int z = 0; z < kGrid; ++z)
        for (int x = 0; x < kGrid; ++x) m_heights[static_cast<size_t>(z * kGrid + x)] = land->height(static_cast<float>(x) * kStep - kHalf, static_cast<float>(z) * kStep - kHalf);

    // How much longer than a straight line it is from one place of a site to the next ones. Measured on the baked ways of the
    // smallest machine (market_sim --ways: 1.15, 3.3, 2.0, 1.15, 1.33, 1.63 from the lightship to the Outfall), and 1.5
    // where no machine gets to: 4 places of 10, over a climb, which are most of those of the Causeway.
    static const std::map<std::string, float> kDetours = {{"causeway", 1.45f}, {"marigold", 1.35f}, {"pumphouse", 2.2f}, {"ponds", 1.75f}, {"cable-halls", 1.35f}, {"keelyard", 1.4f}, {"outfall", 1.6f}, {"flats", 1.07f}};
    for (const SiteFile& s : land->files()) {
        const auto plan = std::find_if(sitePlans().begin(), sitePlans().end(), [&](const SitePlan& p) { return p.key == s.key; });
        Site o{s.land() ? "flats" : plan->loot, s.name, s.at, s.bounds, s.land()};
        if (const auto k = kDetours.find(s.key); k != kDetours.end()) o.detour = k->second;
        o.floods = tide.reaches(s.at.y, times.lowTo);
        if (s.at.y < tide.height(0.0)) // the ebb, which reaches() does not look for
            while (o.dryFrom < times.lowFrom && tide.height(o.dryFrom) > s.at.y) o.dryFrom += 1.0;
        if (s.land()) o.dryFrom = 0.0, o.floods = kNever;
        o.wayIn = flat(start.position, s.at);
        sites.push_back(std::move(o));
    }
    const auto siteOf = [&](const std::string& id) { return static_cast<int>(std::find_if(sites.begin(), sites.end(), [&](const Site& s) { return s.id == id; }) - sites.begin()); };
    for (const Loot::Site& s : lootSites)
        for (const Loot::Site::Place& p : s.places) places.push_back({siteOf(s.id), p.spot.position, p.piece, p.label, p.tier, 1, 0.0, 0.0});
    for (const RaidThing& t : land->things())
        if (items.find(t.item)) places.push_back({siteAt(t.at), t.at, "", t.item, 0, t.count, 1.0, worth(t.item) * t.count});

    // What is usually there: the game's own dice, thrown many times.
    WalkedRaid::Ground ground(items);
    const auto sum = [&](const Store& s) {
        double w = 0.0;
        for (const Stack& x : s.slots)
            if (!x.empty()) w += worth(x.item) * x.count;
        return w;
    };
    for (int n = 1; n <= tries; ++n) {
        ground.loot.start(Dice(static_cast<u64>(n), "what is usually there").next(), lootSites);
        for (const Loot::Case& c : ground.loot.cases())
            if (const int p = place(c.site, c.spot.position); p >= 0) places[static_cast<size_t>(p)].there += 1.0, places[static_cast<size_t>(p)].worth += sum(c.holds);
    }
    for (Place& p : places) {
        if (!p.piece.empty()) p.worth /= std::max(p.there, 1.0), p.there /= std::max(tries, 1);
        sites[static_cast<size_t>(p.site)].worth += p.there * p.worth;
        ++sites[static_cast<size_t>(p.site)].places;
    }

    for (const Post& p : land->field().posts) {
        const std::string kind = kindOf(p.kind);
        if (kind.empty()) continue;
        Robot o{p.id, kind, 0, p.route, 0.0};
        // A Lark circles the middle of its home.
        if (o.round.empty()) o.round = {p.kind == RobotKind::Lark ? p.home.centre() + vec3(0.0f, p.at.position.y, 0.0f) : p.at.position};
        o.site = siteAt(o.round[0]);
        if (const auto wreck = items.machines.find(kind); wreck != items.machines.end()) {
            const auto part = [&](const std::string& item, float chance) {
                const ItemDef* def = items.find(item);
                o.worth += def ? d(chance) * worth(item) * 0.5 * (def->foundMin + def->foundMax) : 0.0;
            };
            part(wreck->second.core, wreck->second.coreChance);
            for (const Salvage& s : wreck->second.parts) part(s.item, s.chance);
        }
        robots.push_back(std::move(o));
    }
}

float WalkedMap::ground(float x, float z) const {
    constexpr float kHalf = 0.5f * FlatsLand::kSize, kStep = FlatsLand::kSize / static_cast<float>(kGrid - 1);
    const auto cell = [](float v) { return std::clamp(static_cast<int>(std::lround((v + kHalf) / kStep)), 0, kGrid - 1); };
    return m_heights[static_cast<size_t>(cell(z) * kGrid + cell(x))];
}

int WalkedMap::siteAt(const vec3& p) const {
    int between = 0;
    for (size_t i = 0; i < sites.size(); ++i) {
        if (sites[i].land) between = static_cast<int>(i);
        else if (sites[i].bounds.contains(p)) return static_cast<int>(i);
    }
    return between;
}

int WalkedMap::place(const std::string& site, const vec3& at) const {
    for (size_t i = 0; i < places.size(); ++i)
        if (!places[i].piece.empty() && places[i].at == at && sites[static_cast<size_t>(places[i].site)].id == site) return static_cast<int>(i);
    return -1;
}

// --- One raid ---------------------------------------------------------------------------------

namespace {

class Walk {
public:
    Walk(const WalkedMap& map, const FightTable& fights, const WalkGuesses& guesses, Loot& loot, WalkedInput in)
        : m_map(map), m_fights(fights), m_g(guesses), m_loot(loot), m_in(std::move(in)), m_who(m_in.who), m_pack(m_in.pack), m_dice(m_in.seed, "walked raid"), m_at(map.start.position),
          m_gone(map.robots.size(), false), m_visited(map.sites.size(), false), m_used(map.map.exits.size(), false) {}

    WalkedHaul play() {
        m_loot.start(m_in.seed, m_map.lootSites);
        takeGun();
        lookAhead();
        note("sets out with %s, %d rounds, %d bandages%s", m_gun.empty() ? "no gun" : m_gun.c_str(), rounds(), m_pack.count("bandage"), vest() > 0.0f ? " and a vest" : "");
        fetch();
        while (!m_down && !m_enough) {
            const int next = choose();
            if (next < 0) break;
            work(next);
        }
        if (!m_down) leave();
        finish();
        return std::move(m_haul);
    }

private:
    struct Stop {
        vec3 at{0.0f};
        int site = 0, tier = 0;
        int box = -1;          // among the Loot's cases
        int thing = -1;        // or among the map's places
        bool open = true;      // still to do, and noticed
    };
    static constexpr double kNo = kNever;

#ifdef __GNUC__
    __attribute__((format(printf, 2, 3)))
#endif
    void note(const char* format, ...) {
        if (!m_in.log) return;
        char text[240];
        va_list args;
        va_start(args, format);
        std::vsnprintf(text, sizeof text, format, args);
        va_end(args);
        char head[80];
        std::snprintf(head, sizeof head, "%s  %-18s hp %3.0f  ", clockText(m_t).c_str(), m_map.sites[static_cast<size_t>(m_map.siteAt(m_at))].name.c_str(), d(m_hp));
        m_haul.log.push_back(head + std::string(text));
    }
    bool chance(double share) { return d(m_dice.share()) < share; }
    const WalkedMap::Site& site(int i) const { return m_map.sites[static_cast<size_t>(i)]; }
    double knows() const { return std::min(m_who.raids / 12.0, 1.0); }

    // --- What you carry ---
    void takeGun() {
        for (int i = Pack::kGuns; i < Pack::kTool; ++i) {
            const Stack& s = m_pack.kit.slots[static_cast<size_t>(i)];
            const ItemDef* r = s.empty() ? nullptr : m_map.items.ammoFor(s.item);
            if (!r || m_pack.count(r->id) == 0) continue;
            if (!m_gun.empty() && FightTable::tier(s.item) <= FightTable::tier(m_gun)) continue;
            m_gun = s.item, m_ammo = r->id, m_level = s.level, m_parts = 0;
            for (const std::string& part : s.mods)
                if (const ItemDef* p = m_map.items.find(part)) m_parts += p->tier;
        }
    }
    int rounds() const { return m_ammo.empty() ? 0 : m_pack.count(m_ammo); }
    float vest() const {
        const Stack& s = m_pack.kit.slots[Pack::kVest];
        const ItemDef* v = s.empty() ? nullptr : m_map.items.find(s.item);
        return v ? std::max(v->points - s.worn, 0.0f) : 0.0f;
    }
    double worth(const std::string& item) const { return m_in.worth(item); }
    double carriedWorth() const {
        double w = 0.0;
        for (const Store* s : {&m_pack.bag, &m_pack.pouch})
            for (const Stack& x : s->slots)
                if (x.found() > 0) w += worth(x.item) * x.found();
        return w;
    }
    float slotsFull() const {
        const auto used = std::count_if(m_pack.bag.slots.begin(), m_pack.bag.slots.end(), [](const Stack& s) { return !s.empty(); });
        return m_pack.bag.slots.empty() ? 1.0f : static_cast<float>(used) / static_cast<float>(m_pack.bag.slots.size());
    }
    float kgFull() const { return m_pack.carries > 0.0f ? m_pack.bag.weight(m_map.items) / m_pack.carries : 1.0f; }

    // Everything found is laid out and packed again with this added: the best for its room and weight first, and the best
    // small things in the pouch, which comes home either way. Gives how many of it stayed on the ground.
    void stow(const std::vector<Stack>& more) {
        std::map<std::string, int> all;
        for (Store* s : {&m_pack.bag, &m_pack.pouch})
            for (Stack& x : s->slots)
                if (const int n = x.found(); n > 0 && x.plain()) {
                    all[x.item] += n;
                    x.count -= n;
                    if (x.empty()) x = {};
                }
        for (const Stack& x : more)
            if (worth(x.item) > 0.0) all[x.item] += x.count;
        struct Row {
            std::string item;
            int count;
            double pouch, bag;
        };
        std::vector<Row> rows;
        for (const auto& [item, n] : all) {
            const ItemDef* def = m_map.items.find(item);
            if (!def) continue;
            const double w = worth(item);
            const int inPouch = def->bulky ? 0 : std::min(def->stack, def->kg > 0.0f ? static_cast<int>(m_pack.pouch.mostSlotKg / def->kg + 1.0e-4f) : def->stack);
            const double cost = d(def->kg) / std::max(d(m_pack.carries), 1.0) + 1.0 / (def->stack * std::max(static_cast<double>(m_pack.bag.slots.size()), 1.0));
            rows.push_back({item, n, w * std::min(inPouch, n), w / cost});
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.pouch > b.pouch; });
        for (Row& r : rows)
            if (r.pouch > 0.0) r.count -= m_pack.pouch.add(m_map.items, r.item, r.count);
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.bag > b.bag; });
        m_full = false;
        for (Row& r : rows)
            if (r.count > 0) {
                r.count -= m_pack.bag.add(m_map.items, r.item, r.count);
                m_full = m_full || r.count > 0;
            }
    }
    // Things turn up: noted, and what is worth it goes into the pack.
    void find(const std::vector<Stack>& things, WalkedFind like) {
        std::string text;
        for (const Stack& s : things) {
            if (s.empty()) continue;
            like.what = s;
            m_haul.finds.push_back(like);
            if (m_in.log) text += (text.empty() ? "" : ", ") + std::to_string(s.count) + " " + s.item;
        }
        const double before = carriedWorth();
        stow(things);
        m_gained = 0.5 * m_gained + 0.5 * (carriedWorth() - before) / std::max(before, 10.0);
        if (m_in.log) note("  finds %s%s", text.empty() ? "nothing" : text.c_str(), m_full ? " (not all of it fits)" : "");
    }

    // --- Walking ---
    double pace() const { // m/s on dry ground
        const MovementTuning& t = m_map.move;
        const float kg = m_pack.load(m_map.items);
        const float slower = kg <= 15.0f ? 1.0f : math::lerp(1.0f, 0.88f, math::saturate((kg - 15.0f) / 15.0f)); // as PlayerMotor has it
        // Stamina allows so much of the time in a sprint, the wait before it comes back left out.
        const float most = t.staminaRefill / (t.staminaRefill + t.sprintCost), share = kg > 45.0f ? 0.0f : std::min(m_who.sprints, most);
        const float sprint = kg > 30.0f ? std::min(t.sprintSpeed, 5.4f) : t.sprintSpeed;
        return d((share * sprint + (1.0f - share) * t.jogSpeed) * slower);
    }
    double detour(const vec3& a, const vec3& b) const {
        const int s = m_map.siteAt(a);
        return s == m_map.siteAt(b) ? d(site(s).detour) : d(m_g.between);
    }
    // Seconds from a to b when you leave at `from`: slower in water, and swimming where it is deep.
    double walk(const vec3& a, const vec3& b, double from) const {
        const double far = flat(a, b) * detour(a, b), dry = pace();
        const int sa = m_map.siteAt(a);
        const bool within = sa == m_map.siteAt(b) && !site(sa).land;
        const float floor = std::min(a.y, b.y);
        if (within && d(floor) > std::max(d(m_map.tide.height(from)), d(m_map.tide.height(from + far / dry)))) return far / dry;
        const int n = std::max(1, static_cast<int>(far / 14.0));
        const MovementTuning& t = m_map.move;
        const double swim = d(std::max(t.swimSpeed - 0.02f * std::max(m_pack.load(m_map.items) - 15.0f, 0.0f), 0.4f));
        double now = from;
        for (int i = 0; i < n; ++i) {
            const vec3 p = a + (b - a) * ((static_cast<float>(i) + 0.5f) / static_cast<float>(n));
            const float deep = m_map.tide.height(now) - (within ? floor : m_map.ground(p.x, p.z));
            const double v = deep > 1.2f ? swim : deep > 0.7f ? dry * d(t.deepWadeSpeed) : deep > 0.3f ? dry * d(t.wadeSpeed) : dry;
            now += far / n / v;
        }
        return now - from;
    }
    void pass(double seconds) {
        m_haul.at[m_map.siteAt(m_at) == m_landSite ? "" : site(m_map.siteAt(m_at)).id] += seconds;
        m_t += seconds;
    }
    // Goes there, past what stands on the way. False: you went down.
    bool go(const vec3& to) {
        const double far = flat(m_at, to);
        const int n = std::max(1, static_cast<int>(std::ceil(far / 45.0)));
        const vec3 from = m_at;
        for (int i = 1; i <= n && !m_down; ++i) {
            const vec3 a = m_at, b = i == n ? to : from + (to - from) * (static_cast<float>(i) / static_cast<float>(n));
            const double seconds = walk(a, b, m_t);
            m_at = b;
            pass(seconds);
            watch(a, b, seconds);
        }
        return !m_down;
    }

    // --- Machines ---
    bool active(size_t i) const {
        const WalkedMap::Robot& r = m_map.robots[i];
        if (m_gone[i]) return false;
        if (r.kind == "lark") return true;
        if (r.kind == "gantry" && (m_t < 240.0 || m_t > 1200.0)) return false;
        return m_map.tide.height(m_t) < r.round[0].y + 0.3f; // it leaves for high ground
    }
    FightOdds odds(size_t i) const { return m_fights.of(m_map.robots[i].kind, m_gun, m_who.skill, m_level, m_parts); }
    // What a fight in a raid costs: the duel, its damage spread so that `wins` of them stay below 100, and being caught.
    struct Toll {
        double middle = 0.0, spread = 0.5, caught = 0.0;
    };
    Toll toll(size_t i, bool ambush) const {
        const FightOdds o = odds(i);
        const double up = std::max(deviations(d(o.wins)), 0.05), full = std::log(d(kHealth));
        Toll t;
        t.spread = std::clamp((full - std::log(std::max(d(o.damage), 1.0))) / up, 0.25, 1.3);
        t.middle = std::min(full - deviations(d(o.wins)) * t.spread, std::log(std::max(d(o.damage), 1.0)) + 0.5);
        const auto hit = m_g.hit.find(m_map.robots[i].kind);
        t.caught = (hit == m_g.hit.end() ? 15.0 : d(hit->second)) * d(m_who.caught) * (1.2 - 0.2 * knows()) * (ambush ? d(m_g.ambush) : 1.0);
        return t;
    }
    double damage(const Toll& t) { return std::exp(t.middle + gauss(m_dice) * t.spread) + t.caught * std::exp(0.6 * gauss(m_dice)); }
    // The chance to get through it with the health and the vest you have now.
    double survives(size_t i, bool ambush = false) const {
        if (m_gun.empty()) return 0.0;
        const Toll t = toll(i, ambush);
        const double both = std::exp(t.middle) + t.caught, spread = std::max(0.6 * t.caught / both + t.spread * (1.0 - t.caught / both), 0.25);
        return 0.5 * std::erfc(-(std::log(std::max(d(m_hp + vest()), 1.0)) - std::log(both)) / spread / std::sqrt(2.0));
    }

    // Somebody may have noticed you on that way, or at that place.
    void watch(const vec3& a, const vec3& b, double seconds) {
        const float boots = m_pack.kit.slots[Pack::kBoots].empty() ? 1.0f : 0.8f;
        for (size_t i = 0; i < m_map.robots.size() && !m_down; ++i) {
            const WalkedMap::Robot& r = m_map.robots[i];
            const double range = sees(r.kind);
            if (m_gone[i] || flat(r.round[0], a) > 260.0) continue;
            const Near n = nearest(r.round, a, b);
            if (n.distance > range || !active(i)) continue;
            // It is only somewhere on its round.
            double length = 0.0;
            for (size_t k = 0; k + 1 < r.round.size(); ++k) length += flat(r.round[k], r.round[k + 1]);
            const double here = std::min(1.0, 1.2 * range / std::max(length, 1.0)), close = 1.0 - n.distance / range;
            const double rate = d(m_g.notices) * close * here * d(m_who.seen * boots) * (1.4 - 0.4 * knows()) * (0.7 + 0.6 * d(m_who.greed)) * (site(r.site).land ? 1.0 : d(m_g.walls));
            if (chance(1.0 - std::exp(-rate * std::min(seconds, 90.0)))) meet(i, false);
        }
    }

    // It has seen you, or you begin.
    void meet(size_t i, bool ambush, bool joins = false) {
        const WalkedMap::Robot& r = m_map.robots[i];
        WalkedHaul::Met& met = m_haul.met[r.kind];
        const FightOdds o = odds(i);
        const double need = d(o.rounds) * std::clamp(1.0 + 0.3 * gauss(m_dice), 0.5, 2.0);
        const bool enoughRounds = rounds() >= need;
        ++met.fights;
        // Most people run from what they can't win.
        const double least = 0.88 - 0.3 * d(m_who.greed);
        if (!ambush && (!enoughRounds || survives(i, ambush) < least)) {
            ++met.ran;
            const bool away = chance(getsAway(r.kind, m_who.skill));
            if (away || !enoughRounds) {
                // Without rounds it goes on for longer, but nobody stays to be shot.
                hurt(i, damage(toll(i, false)) * (away ? d(m_g.runCosts) : 0.8));
                pass(d(m_g.runTakes) * (away ? 1.0 : 2.5));
                met.seconds += d(m_g.runTakes);
                if (!m_down) note("a %s sees you%s: away from it", r.kind.c_str(), enoughRounds ? "" : ", and there are too few rounds for that");
                rest();
                return;
            }
        }
        const double usual = std::exp(gauss(m_dice) * 0.25) * d(o.seconds);
        pass(usual);
        met.seconds += usual;
        const int fired = std::min(static_cast<int>(std::lround(need)), rounds());
        if (fired > 0) m_pack.useUp(m_ammo, fired), m_haul.rounds += fired;
        hurt(i, damage(toll(i, ambush)));
        if (m_down) return;
        ++met.broken;
        ++m_haul.machines;
        m_gone[i] = true;
        note("%s a %s: breaks it in %.0f s with %d rounds", ambush ? "goes for" : joins ? "is joined by" : "is seen by", r.kind.c_str(), usual, fired);
        // The noise brings others, before there is time for a bandage.
        if (!joins)
            for (size_t k = 0; k < m_map.robots.size() && !m_down; ++k)
                if (!m_gone[k] && active(k) && m_map.robots[k].kind != "gantry" && nearest(m_map.robots[k].round, m_at, m_at).distance < d(m_g.joinsWithin) && chance(d(m_g.joins))) meet(k, false, true);
        rest();
        if (m_down) return;
        // Its wreck.
        const int before = static_cast<int>(m_loot.cases().size());
        if (m_loot.machineBroke({r.kind, r.id, m_at, 0.0f, false}) > 0) {
            const Loot::Case& c = m_loot.cases()[static_cast<size_t>(before)];
            WalkedFind like{WalkedFind::From::Wreck, {}, 0, site(r.site).id, r.kind, 0, 0};
            const auto machine = m_map.items.machines.find(r.kind);
            search(c, machine == m_map.items.machines.end() ? 1.0 : d(machine->second.openTime), like);
        }
    }
    void hurt(size_t i, double damage) {
        const WalkedMap::Robot& r = m_map.robots[i];
        WalkedHaul::Met& met = m_haul.met[r.kind];
        met.damage += damage;
        const float inVest = std::min(vest(), f(damage));
        if (inVest > 0.0f) m_pack.kit.slots[Pack::kVest].worn += inVest;
        m_hp -= f(damage) - inVest;
        if (m_hp > 0.0f) return;
        m_hp = 0.0f;
        m_down = true;
        ++met.downed;
        note("goes down to a %s", r.kind.c_str());
    }
    void rest() {
        while (!m_down && m_hp <= (m_pack.count("bandage") > 2 ? 75.0f : 62.0f) && m_pack.useUp("bandage")) {
            m_hp = std::min(m_hp + kBandage, kHealth);
            ++m_haul.bandages;
            pass(kBandageTime);
        }
    }

    // --- Plans ---
    void lookAhead() {
        for (size_t i = 0; i < m_map.sites.size(); ++i)
            if (m_map.sites[i].land) m_landSite = static_cast<int>(i);
        const auto notices = [&](double easier) { return chance(std::min(d(m_who.finds) * easier * (0.85 + 0.15 * knows()), 1.0)); };
        for (size_t i = 0; i < m_loot.cases().size(); ++i) {
            const Loot::Case& c = m_loot.cases()[i];
            const int p = m_map.place(c.site, c.spot.position);
            if (p < 0) continue;
            // A sealed case has a light on it.
            const WalkedMap::Place& place = m_map.places[static_cast<size_t>(p)];
            m_stops.push_back({c.spot.position, place.site, place.tier, static_cast<int>(i), -1, notices(c.piece == "loot_case" ? 1.15 : 0.9)});
        }
        for (size_t i = 0; i < m_map.places.size(); ++i)
            if (m_map.places[i].piece.empty()) m_stops.push_back({m_map.places[i].at, m_map.places[i].site, 0, -1, static_cast<int>(i), notices(0.7)});
        // When this one would like to be on the way home, whatever is left.
        m_wants = std::clamp(700.0 + 560.0 * d(m_who.greed) + 110.0 * gauss(m_dice), 420.0, 1330.0);
        m_spare = std::max(d(m_who.spare) + d(m_who.misjudges) * gauss(m_dice), 5.0);
    }

    struct Way {
        int exit = -1;
        double call = kNo, leaves = kNo; // when you are there, and when you are out
    };
    // The quickest way out from there when you leave at `from`. None: exit is -1.
    Way wayOut(const vec3& at, double from) const {
        Way best;
        const RaidTimes& t = m_map.rules.times;
        for (size_t i = 0; i < m_map.map.exits.size(); ++i) {
            const ExitPlace& e = m_map.map.exits[i];
            const Forecast::Exit& when = m_map.times.exits[i];
            if (m_used[i] || when.from >= kNever || (e.kind == ExitKind::Hatch && m_pack.count(kHatchKey) == 0)) continue;
            double to = when.to, wait = 0.0;
            if (e.kind == ExitKind::Skip) wait = d(t.skipWait);
            if (e.kind == ExitKind::Boat) {
                const bool there = e.name == m_in.boat;
                wait = there ? 0.0 : d(m_in.boatWait);
                to = d(t.boatTo) - (there ? 0.0 : wait);
            }
            if (from + flat(at, e.at) / 6.6 > std::min(to, best.leaves)) continue; // nobody is that quick
            const double call = std::max(from + walk(at, e.at, from), when.from);
            if (call >= to || call + wait >= best.leaves) continue;
            best = {static_cast<int>(i), call, call + wait + 2.0};
        }
        return best;
    }

    // How dangerous a site is to this raider: shares of going down, added up.
    double danger(int s) const {
        double all = 0.0;
        for (size_t i = 0; i < m_map.robots.size(); ++i)
            if (m_map.robots[i].site == s && !m_gone[i] && !m_gun.empty()) all += 0.3 * (1.0 - survives(i));
        return all;
    }
    // Good enough for the machine whose wreck is wanted.
    static constexpr double kEnough = 1.4; // times the rounds it usually takes
    bool dares(size_t i) const { return rounds() >= kEnough * d(odds(i).rounds) && 1.0 - survives(i, true) <= 0.06 + 0.2 * d(m_who.greed); }
    // Which site next; -1: home.
    int choose() {
        if (m_t > m_wants) return m_haul.why = "late enough", note("has had enough for today"), -1;
        double usual = 0.0;
        for (const WalkedMap::Site& s : m_map.sites) usual += s.land ? 0.0 : s.worth / std::max<double>(static_cast<double>(m_map.sites.size()) - 1.0, 1.0);
        int best = -1;
        double most = 0.0;
        for (size_t i = 0; i < m_map.sites.size(); ++i) {
            const WalkedMap::Site& s = m_map.sites[i];
            if (s.land || m_visited[i]) continue;
            const double way = walk(m_at, s.at, m_t), there = std::max(m_t + way, s.dryFrom);
            const double until = std::min(s.floods, m_wants), stay = until - there;
            const double need = s.places * d(m_who.finds) * (d(m_who.looks) + 9.0);
            if (stay < 60.0 || wayOut(s.at, there + 60.0 + m_spare).exit < 0) continue;
            const double worthOf = std::lerp(usual, s.worth, knows()) * std::min(1.0, stay / std::max(need, 1.0));
            const double fear = (3.2 - 2.4 * d(m_who.greed)) * (0.4 + 0.6 * knows());
            bool hunts = false;
            for (size_t k = 0; k < m_map.robots.size() && !m_in.quarry.empty(); ++k) hunts = hunts || (m_map.robots[k].site == static_cast<int>(i) && m_map.robots[k].kind == m_in.quarry && !m_gone[k] && dares(k));
            const double score = (hunts ? 6.0 : 1.0) * worthOf * std::exp(-fear * danger(static_cast<int>(i))) / (there - m_t + std::min(stay, need) + 30.0) * std::exp(0.6 * gauss(m_dice));
            if (score > most) most = score, best = static_cast<int>(i);
        }
        if (best < 0) m_haul.why = "nothing more in time", note("finds nothing more to go to in time");
        return best;
    }

    // What lies beside the way there is picked up as well.
    bool onTheWay(const vec3& to) {
        const double aside = 12.0 + 26.0 * d(m_who.greed);
        for (int most = 0; most < 6 && !m_enough; ++most) {
            Stop* next = nullptr;
            double near = 1.0e9;
            for (Stop& s : m_stops) {
                if (!s.open || !site(s.site).land || flat(s.at, onto(s.at, m_at, to)) > aside) continue;
                if (const double far = flat(m_at, s.at); far < near) near = far, next = &s;
            }
            if (!next || !inTime(*next)) break;
            next->open = false;
            if (!go(next->at) || !take(*next)) return false;
        }
        return true;
    }

    bool inTime(const Stop& s) const {
        const double there = m_t + walk(m_at, s.at, m_t);
        return m_map.tide.height(there) < s.at.y + 0.7f && wayOut(s.at, there + d(m_who.looks) + 6.0 + m_spare).exit >= 0;
    }

    void work(int s) {
        const auto at = static_cast<size_t>(s);
        m_visited[at] = true;
        ++m_haul.sites;
        note("goes to %s", site(s).name.c_str());
        // To the edge of it on this side.
        const vec3 middle = site(s).at;
        vec3 edge = site(s).bounds.clamp(m_at, 4.0f);
        edge.y = middle.y;
        if (!onTheWay(edge) || m_enough || !go(edge)) return;
        if (const double dry = site(s).dryFrom; m_t < dry) note("waits for the ebb"), pass(dry - m_t);
        pass(3.0 * d(m_who.looks) * (1.5 - 0.5 * knows()));
        if (!hunt(s)) return;
        while (!enough()) {
            Stop* next = nullptr;
            double least = 1.0e9;
            for (Stop& x : m_stops) {
                if (!x.open || x.site != s) continue;
                const double cost = (flat(m_at, x.at) + 3.0 * std::abs(d(x.at.y - m_at.y)) + 4.0) / (1.0 + 0.4 * std::max(x.tier - 1, 0));
                if (cost < least) least = cost, next = &x;
            }
            if (!next) return;
            next->open = false;
            if (tooHot(*next)) continue;
            if (!inTime(*next)) continue;
            if (!go(next->at) || !take(*next)) return;
        }
    }
    // Right beside a machine that this raider can't beat: left alone.
    bool tooHot(const Stop& s) {
        for (size_t i = 0; i < m_map.robots.size(); ++i)
            if (active(i) && flat(m_map.robots[i].round[0], s.at) < 90.0 && nearest(m_map.robots[i].round, s.at, s.at).distance < 9.0 && survives(i) < 0.8 - 0.35 * d(m_who.greed)) return chance(0.75);
        return false;
    }
    // Machines worth going for.
    bool hunt(int s) {
        for (size_t i = 0; i < m_map.robots.size(); ++i) {
            const WalkedMap::Robot& r = m_map.robots[i];
            if (r.site != s || !active(i) || m_hp < 70.0f) continue;
            const bool wanted = r.kind == m_in.quarry;
            if (!wanted && !chance(0.7)) continue; // not all of them are in sight
            const FightOdds o = odds(i);
            if (rounds() < kEnough * d(o.rounds)) continue;
            double wreck = 0.0;
            const Machine& m = m_map.items.machines.at(r.kind);
            const auto part = [&](const std::string& item, float share) { const ItemDef* x = m_map.items.find(item); wreck += x ? 0.5 * d(share) * worth(item) * 0.5 * (x->foundMin + x->foundMax) : 0.0; };
            part(m.core, m.coreChance);
            for (const Salvage& x : m.parts) part(x.item, x.chance);
            // In what traders pay: against the time, the damage, and all you have on you.
            const double loses = 1.0 - survives(i, true), fear = 2.6 - 2.0 * d(m_who.greed);
            const double costs = 0.15 * (d(o.seconds) + 15.0) + 0.12 * (d(o.damage) + toll(i, true).caught) + fear * loses * (0.5 * m_in.kitWorth + 0.5 * carriedWorth() + 25.0);
            if (wanted ? !dares(i) : wreck * d(0.4f + 1.2f * m_who.greed) < costs) continue;
            const vec3 to = nearest(r.round, m_at, m_at).distance < 1.0e8 ? r.round[static_cast<size_t>(m_dice.between(0, static_cast<int>(r.round.size()) - 1))] : r.round[0];
            if (!go(vec3(to.x, r.kind == "lark" ? m_at.y : to.y, to.z))) return false;
            if (!m_gone[i] && active(i)) meet(i, true);
            if (m_down) return false;
            if (enough()) return true;
        }
        return true;
    }
    // Reasons to go home.
    bool enough() {
        const auto yes = [&](const char* why) {
            if (!m_enough) note("goes home: %s", why), m_haul.why = why;
            return m_enough = true;
        };
        if (m_enough) return true;
        if (m_hp < 62.0f - 34.0f * m_who.greed && m_pack.count("bandage") == 0) return yes("hurt, and no bandage left");
        // Something had to stay there. The cautious go now, the others look on for something better until that brings little.
        if (m_full && m_gained < 0.09 - 0.06 * d(m_who.greed)) return yes("the pack is full");
        if (!m_gun.empty() && rounds() < 4 && m_who.greed < 0.8f) return yes("out of rounds");
        if (m_t > m_wants) return yes("late enough");
        return false;
    }

    // --- Opening things ---
    void search(const Loot::Case& c, double open, const WalkedFind& like) {
        std::vector<Stack> things;
        for (const Stack& x : c.holds.slots)
            if (!x.empty()) things.push_back(x);
        pass(open + static_cast<double>(things.size()) * (d(m_map.items.rules.itemTime) + 0.6)); // and a moment to take each
        find(things, like);
    }
    bool take(const Stop& s) {
        const vec3 at = m_at;
        const double before = m_t;
        const std::string& id = site(s.site).id;
        if (s.thing >= 0) {
            const WalkedMap::Place& p = m_map.places[static_cast<size_t>(s.thing)];
            pass(0.3 * d(m_who.looks));
            find({Stack{.item = p.label, .count = p.count}}, {WalkedFind::From::Lying, {}, 0, id, {}, 0, 0});
        } else {
            const Loot::Case& c = m_loot.cases()[static_cast<size_t>(s.box)];
            const bool sealed = c.piece == "loot_case";
            ++(sealed ? m_haul.cases : m_haul.furniture);
            pass(d(m_who.looks) * (1.5 - 0.5 * knows()));
            note("opens a %s, tier %d", c.name.c_str(), s.tier);
            search(c, d(m_map.items.rules.openTime), {sealed ? WalkedFind::From::Case : WalkedFind::From::Furniture, {}, s.tier, id, {}, 0, 0});
        }
        watch(at, at, m_t - before);
        return !m_down;
    }
    // The pack you lost last time lies on the wrack line, in this raid only.
    void fetch() {
        if (!m_in.lost) return;
        note("goes for the pack lost last time, %.0f m away", flat(m_at, m_in.lost->at));
        if (!go(m_in.lost->at)) return;
        pass(3.0);
        for (const Thing& t : m_in.lost->things) m_haul.finds.push_back({WalkedFind::From::Fetched, t.stack, 0, "", "", 0, 0});
        PackCarried(m_pack, m_map.items).add(toJson(m_in.lost->things));
        m_haul.fetched = true;
        takeGun();
        note("has it back");
    }

    // --- Going home ---
    void leave() {
        for (int tries = 0; tries < 6 && !m_down; ++tries) {
            const Way w = wayOut(m_at, m_t);
            if (w.exit < 0) break;
            const auto i = static_cast<size_t>(w.exit);
            const ExitPlace& e = m_map.map.exits[i];
            note("makes for %s", e.name.c_str());
            if (!go(e.at)) return;
            const Forecast::Exit& when = m_map.times.exits[i];
            if (m_t < when.from) pass(when.from - m_t);
            const RaidTimes& t = m_map.rules.times;
            if (e.kind == ExitKind::Gate || e.kind == ExitKind::Hatch) {
                if (m_t >= when.to) continue;
                if (e.kind == ExitKind::Hatch) m_pack.useUp(kHatchKey);
                return out(e);
            }
            const bool skip = e.kind == ExitKind::Skip, there = !skip && e.name == m_in.boat;
            const double wait = there ? 0.0 : skip ? d(t.skipWait) : d(m_in.boatWait), last = skip ? d(t.skipTo) : d(t.boatTo) - wait;
            if (m_t >= last) continue;
            const double comes = m_t + wait, goes = there ? d(t.boatTo) : skip ? comes + d(t.skipStays) : std::min(comes + d(t.boatStays), d(t.boatTo));
            note("%s", there ? "the boat waits" : skip ? "calls the skip" : "rings for the boat");
            // Everything near hears it.
            const double heard = there ? 0.0 : d(skip ? t.skipNoise : t.boatNoise);
            for (size_t k = 0; k < m_map.robots.size() && !m_down; ++k)
                if (const double far = nearest(m_map.robots[k].round, m_at, m_at).distance; far < heard && active(k) && chance(0.35 * (1.0 - far / heard) * d(m_who.seen))) meet(k, false);
            if (m_down) return;
            if (m_t < comes) pass(comes - m_t);
            if (m_t < goes) return out(e);
            if (skip) m_used[i] = true;
            note("%s left without you", skip ? "the skip" : "the boat");
        }
        if (!m_down) m_t = std::max(m_t, d(m_map.rules.times.length)), note("the sea takes what there is");
    }
    void out(const ExitPlace& e) {
        pass(2.0);
        m_haul.exit = e.name;
        note("is out by %s", e.name.c_str());
    }
    void finish() {
        // A raid is over at its end, whatever was still being done.
        if (const double end = d(m_map.rules.times.length); !m_down && m_haul.exit.empty()) m_t = end;
        m_haul.how = m_down ? RaidEnd::Down : m_haul.exit.empty() ? RaidEnd::Sea : RaidEnd::Left;
        m_haul.home = m_haul.how == RaidEnd::Left;
        m_haul.seconds = std::min(m_t, d(m_map.rules.times.length));
        m_haul.slots = slotsFull();
        m_haul.kg = kgFull();
        const auto count = [&](const auto& stacks, auto&& stackOf, int WalkedFind::* into) {
            std::map<std::string, int> left;
            for (const auto& x : stacks)
                if (const Stack& s = stackOf(x); !s.empty()) left[s.item] += s.found();
            for (WalkedFind& x : m_haul.finds) {
                const int n = std::min(x.what.found(), left[x.what.item]);
                x.*into = n;
                left[x.what.item] -= n;
            }
        };
        count(m_pack.all(), [](const Thing& t) -> const Stack& { return t.stack; }, &WalkedFind::carried);
        m_haul.things = m_pack.takeHome(m_haul.home ? Keep::All : Keep::Pouch);
        count(m_haul.things, [](const Thing& t) -> const Stack& { return t.stack; }, &WalkedFind::home);
        if (m_haul.home) return;
        Things rest = m_pack.rest();
        if (!rest.empty()) m_haul.lost = WalkedLost{m_map.map.wrack(m_at, m_map.rules.times.wrackLine), std::move(rest)};
    }

    const WalkedMap& m_map;
    const FightTable& m_fights;
    const WalkGuesses& m_g;
    Loot& m_loot;
    WalkedInput m_in;
    const Walker& m_who;
    Pack m_pack;
    Dice m_dice;
    WalkedHaul m_haul;
    std::vector<Stop> m_stops;
    vec3 m_at;
    double m_t = 0.0;
    float m_hp = kHealth;
    std::string m_gun, m_ammo;
    int m_level = 1, m_parts = 0, m_landSite = 0;
    double m_wants = 0.0, m_spare = 0.0, m_gained = 1.0; // the last places' share of all that is in the pack
    std::vector<bool> m_gone, m_visited, m_used; // machines, sites, skips
    bool m_down = false, m_enough = false, m_full = false;
};

} // namespace

WalkedRaid::WalkedRaid(const WalkedMap& map, const FightTable& fights, const WalkGuesses& guesses) : m_map(map), m_fights(fights), m_guesses(guesses), m_ground(std::make_unique<Ground>(map.items)) {}
WalkedRaid::~WalkedRaid() = default;

WalkedHaul WalkedRaid::play(WalkedInput in) { return Walk(m_map, m_fights, m_guesses, m_ground->loot, std::move(in)).play(); }

} // namespace wl
