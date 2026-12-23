// Lets a pretend player fight the real robots in the real game, thousands of times, and says how that went:
// for choosing the numbers in weapons.json, robots.json, gun_levels.json and movement.json.
//
//   wrackline_fight_sim                             every gun against every robot, level 1, skill `usual`
//   wrackline_fight_sim --guns halyard,scupper --robots drover,groups --levels 1,4 --skill all
//   wrackline_fight_sim --incoming                  how long he lasts who does nothing, who only walks, who dodges
//   wrackline_fight_sim --guns halyard --robots drover --trace 3          one fight, all that happens in it
//
//   wrackline_fight_sim --sides                     what of each robot is bare and what is plated, seen from all round
//
//   --guns a,b     names as in weapons.json, or all
//   --robots a,b   drover lark picker bulwark locker gantry; several together: drover+lark; or all, or groups
//   --levels 1,4   --skill slow,usual,good|all   --seeds 20   --first 1 (the first seed)
//   --distance M   to the first of them at the start; without it each kind has its own (see kKinds)
//   --rounds N     that he has in all; without it three full stacks of the kind his gun takes
//   --ambush       they know nothing of him when he starts to shoot; without it they hear of him as he sees them
//   --bandages 2   --vest 0 (points)   --health 0 (0: all of it)   --limit S   --open 1 (no cover anywhere)
//   --data DIR     reads weapons.json, robots.json, gun_levels.json, gun_mods.json and movement.json from there,
//                  so that numbers can be tried without building. What is not there is taken from the game
//   --csv FILE     a line for every row; --fights FILE a line for every fight
//   --long         one line for each row on the screen as well, with everything in it
//   --threads N    how many fights at once; the numbers do not depend on it
//
// What the player knows and how well he aims is made up: see Skill in fight_bot.h. Compare rows with each
// other and before with after; do not take one number for what real people will do.
#include "Loot.h"
#include "fight_bot.h"
#include "core/Log.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

namespace wl {
namespace {

using namespace fight;

// The robots, where a fight with each usually starts, and when it has taken too long.
struct Kind { RobotKind robot; const char* name; float distance, limit; };
constexpr Kind kKinds[] = {
    {RobotKind::Drover, "drover", 25.0f, 120.0f}, {RobotKind::Lark, "lark", 25.0f, 120.0f},       {RobotKind::Picker, "picker", 18.0f, 120.0f},
    {RobotKind::Bulwark, "bulwark", 30.0f, 240.0f}, {RobotKind::Locker, "locker", 30.0f, 180.0f}, {RobotKind::Gantry, "gantry", 35.0f, 360.0f},
};
const Kind& kindOf(RobotKind k) {
    for (const Kind& x : kKinds)
        if (x.robot == k) return x;
    return kKinds[0];
}
constexpr const char* kGroups = "picker+picker,drover+lark,drover+picker"; // as they stand near each other in the sites

struct Options {
    std::vector<int> guns, levels{1};
    std::vector<std::vector<RobotKind>> robots;
    std::vector<Skill> skill{skills()[1]};
    int seeds = 20, first = 1, threads = 0, rounds = 0, bandages = 2;
    float distance = 0.0f, vest = 0.0f, health = 0.0f, limit = 0.0f;
    bool open = false, incoming = false, ambush = false, sides = false, chosen = false, table = false, help = false;
    std::optional<u32> trace;
    std::string data, csv, fights;
};

std::vector<std::string> split(const std::string& s, char at) {
    std::vector<std::string> out;
    std::stringstream in(s);
    for (std::string part; std::getline(in, part, at);)
        if (!part.empty()) out.push_back(part);
    return out;
}
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string nameOf(const std::vector<RobotKind>& all) {
    std::string s;
    for (const RobotKind k : all) s += (s.empty() ? "" : "+") + std::string(kindOf(k).name);
    return s;
}

std::vector<RobotKind> group(const std::string& name) {
    std::vector<RobotKind> out;
    for (const std::string& one : split(name, '+')) {
        const auto k = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Kind& x) { return one == x.name; });
        if (k == std::end(kKinds)) throw std::runtime_error("there is no robot '" + one + "'");
        out.push_back(k->robot);
    }
    if (out.empty()) throw std::runtime_error("a group without a robot");
    return out;
}

Options options(int argc, char** argv) {
    Options o;
    std::string guns = "all", robots = "all";
    const auto number = [](const std::string& key, const std::string& text, double lo, double hi) {
        size_t end = 0;
        double v = 0.0;
        try {
            v = std::stod(text, &end);
        } catch (const std::exception&) {
        }
        if (end != text.size() || text.empty() || !(v >= lo && v <= hi)) throw std::runtime_error(key + " wants a number from " + std::to_string(lo) + " to " + std::to_string(hi));
        return v;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--help" || key == "-h") return o.help = true, o;
        if (key == "--incoming") { o.incoming = true; continue; }
        if (key == "--ambush") { o.ambush = true; continue; }
        if (key == "--sides") { o.sides = true; continue; }
        if (key == "--long") { o.table = true; continue; }
        if (i + 1 >= argc) throw std::runtime_error(key + " wants a value");
        const std::string value = argv[++i];
        const auto whole = [&](double lo, double hi) { return static_cast<int>(number(key, value, lo, hi)); };
        const auto real = [&](double lo, double hi) { return static_cast<float>(number(key, value, lo, hi)); };
        if (key == "--guns") guns = lower(value);
        else if (key == "--robots") robots = lower(value);
        else if (key == "--levels") {
            o.levels.clear();
            for (const std::string& l : split(value, ',')) o.levels.push_back(static_cast<int>(number(key, l, 1, kMostLevel)));
        } else if (key == "--skill") {
            o.skill.clear();
            o.chosen = true;
            for (const std::string& s : split(value == "all" ? "slow,usual,good" : value, ',')) {
                const auto at = std::find_if(skills().begin(), skills().end(), [&](const Skill& x) { return s == x.name; });
                if (at == skills().end()) throw std::runtime_error("--skill wants slow, usual, good or all");
                o.skill.push_back(*at);
            }
        } else if (key == "--seeds") o.seeds = whole(1, 100000);
        else if (key == "--first") o.first = whole(1, 1000000);
        else if (key == "--distance") o.distance = real(3, 45);
        else if (key == "--rounds") o.rounds = whole(1, 100000);
        else if (key == "--bandages") o.bandages = whole(0, 99);
        else if (key == "--vest") o.vest = real(0, 1000);
        else if (key == "--health") o.health = real(0, 1000);
        else if (key == "--limit") o.limit = real(1, 3600);
        else if (key == "--threads") o.threads = whole(1, 64);
        else if (key == "--open") o.open = whole(0, 1) == 1;
        else if (key == "--trace") o.trace = static_cast<u32>(whole(1, 1000000));
        else if (key == "--data") o.data = value;
        else if (key == "--csv") o.csv = value;
        else if (key == "--fights") o.fights = value;
        else throw std::runtime_error("there is no option " + key + "; --help lists them");
    }
    if (guns == "all") for (int g = 0; g < kWeaponCount; ++g) o.guns.push_back(g);
    else
        for (const std::string& name : split(guns, ',')) {
            int found = -1;
            for (int g = 0; g < kWeaponCount; ++g)
                if (lower(weaponName(g)) == name || lower(weaponItem(g)) == name) found = g;
            if (found < 0) throw std::runtime_error("there is no gun '" + name + "'");
            o.guns.push_back(found);
        }
    for (const std::string& name : split(robots, ',')) {
        if (name == "all") for (const Kind& k : kKinds) o.robots.push_back({k.robot});
        else if (name == "groups") for (const std::string& g : split(kGroups, ',')) o.robots.push_back(group(g));
        else o.robots.push_back(group(name));
    }
    if (o.guns.empty() || o.robots.empty() || o.levels.empty() || o.skill.empty()) throw std::runtime_error("nothing to fight with, or nobody to fight");
    return o;
}

std::string text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
// From --data if it is there, else the game's own.
std::string dataFile(const Options& o, const std::string& name) {
    if (!o.data.empty() && std::filesystem::exists(o.data + "/" + name)) return text(o.data + "/" + name);
    return text(std::string(WL_DATA_DIR "/") + name);
}

void load(const Options& o, Data& d) {
    std::string error;
    if (!o.data.empty() && !std::filesystem::is_directory(o.data)) throw std::runtime_error("there is no folder " + o.data);
    for (const char* part : {"movement", "weapons", "robots"})
        if (!parseTuning(d.tuning, part, dataFile(o, std::string(part) + ".json"), &error)) throw std::runtime_error(std::string(part) + ".json: " + error);
    if (!parseGunMods(d.mods, dataFile(o, "gun_mods.json"), &error)) throw std::runtime_error("gun_mods.json: " + error);
    if (!parseGunLevels(d.levels, dataFile(o, "gun_levels.json"), &error)) throw std::runtime_error("gun_levels.json: " + error);
}

struct Row {
    Setup setup;
    std::vector<Result> all;
};

float part(std::vector<float> v, float share) { // v sorted or not; its median for 0.5
    if (v.empty()) return 0.0f;
    std::sort(v.begin(), v.end());
    const float at = share * static_cast<float>(v.size() - 1);
    const auto i = static_cast<size_t>(at);
    return i + 1 < v.size() ? math::lerp(v[i], v[i + 1], at - static_cast<float>(i)) : v[i];
}

struct Sums {
    int fights = 0, won = 0, died = 0, dry = 0, late = 0;
    float median = 0, p90 = 0, rounds = 0, magazines = 0, hurt = 0, bandages = 0, reloading = 0, hits = 0, weak = 0, plates = 0, parts = 0, metres = 0, covered = 0, rolls = 0, left = 0, lasts = 0;
    explicit Sums(const std::vector<Result>& all) {
        std::vector<float> times, ends;
        float seconds = 0, bullets = 0, on = 0;
        for (const Result& r : all) {
            ++fights;
            won += r.end == End::Won, died += r.end == End::Died, dry += r.end == End::Dry, late += r.end == End::Time;
            if (r.end == End::Won) times.push_back(r.seconds);
            ends.push_back(r.seconds);
            rounds += static_cast<float>(r.shots), magazines += r.magazines, hurt += r.hurt, bandages += static_cast<float>(r.bandages), rolls += static_cast<float>(r.rolls), left += r.left;
            reloading += r.reloading, covered += r.covered, seconds += r.seconds, metres += r.metres * static_cast<float>(r.shots);
            bullets += static_cast<float>(r.bullets), on += static_cast<float>(r.hits), weak += static_cast<float>(r.weak), plates += static_cast<float>(r.plates), parts += static_cast<float>(r.parts);
        }
        const auto n = static_cast<float>(std::max(fights, 1));
        metres /= std::max(rounds, 1.0f);
        rounds /= n, magazines /= n, hurt /= n, bandages /= n, rolls /= n, left /= n;
        reloading /= std::max(seconds, 0.01f), covered /= std::max(seconds, 0.01f);
        hits = on / std::max(bullets, 1.0f);
        weak /= std::max(on, 1.0f), plates /= std::max(on, 1.0f), parts /= std::max(on, 1.0f);
        median = part(times, 0.5f), p90 = part(times, 0.9f), lasts = part(ends, 0.5f);
    }
    float share(int count) const { return static_cast<float>(count) / static_cast<float>(std::max(fights, 1)); }
};

// Plays them all. The order does not matter: every fight has its own world and its own dice.
void playAll(const Data& data, std::vector<Row>& rows, int seeds, int first, int threads) {
    // The physics runtime starts with the first body in any world and stops with the last. Without one world
    // that stays, it would do so again and again under the others' hands (see market_sim.cpp).
    World holder;
    PhysicsWorld kept{holder};
    const Entity e = holder.create(Transform{{0, -100, 0}});
    holder.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    holder.add<CollisionShape>(e, CollisionShape::box(vec3(1.0f)));
    kept.sync();

    const size_t each = static_cast<size_t>(seeds), count = rows.size() * each;
    for (Row& r : rows) r.all.resize(each);
    std::atomic<size_t> next = 0, done = 0;
    std::atomic<bool> failed = false;
    const auto work = [&] {
        for (size_t i; !failed && (i = next++) < count;) {
            Setup s = rows[i / each].setup;
            s.seed = static_cast<u32>(first) + static_cast<u32>(i % each);
            try {
                rows[i / each].all[i % each] = play(data, s);
            } catch (const std::exception& error) {
                if (!failed.exchange(true)) std::cerr << "a fight broke off: " << error.what() << "\n";
            }
            if (const size_t n = ++done; n % 200 == 0) std::cerr << n << " of " << count << " fights\r" << std::flush;
        }
    };
    if (count > 0) { // one alone first: what is worked out only once should not be so by several at a time
        Setup s = rows[0].setup;
        s.limit = 1.0f;
        (void)play(data, s);
    }
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
    if (failed) throw std::runtime_error("not all fights could be played");
}

double percent(float v) { return static_cast<double>(100.0f * v); }
double real(float v) { return static_cast<double>(v); }

// Guns down, robots across.
void matrix(const char* title, const std::vector<Row>& rows, const Options& o, int level, const Skill& skill, const std::function<std::string(const Sums&)>& cell) {
    std::printf("\n%s\n%-10s", title, "");
    size_t wide = 9;
    for (const auto& r : o.robots) wide = std::max(wide, nameOf(r).size() + 1);
    for (const auto& r : o.robots) std::printf("%*s", static_cast<int>(wide), nameOf(r).c_str());
    std::printf("\n");
    for (const int gun : o.guns) {
        std::printf("%-10s", weaponName(gun));
        for (const auto& robots : o.robots)
            for (const Row& row : rows)
                if (row.setup.gun == gun && row.setup.level == level && row.setup.robots == robots && std::string_view(row.setup.skill.name) == skill.name) {
                    std::printf("%*s", static_cast<int>(wide), cell(Sums(row.all)).c_str());
                    break;
                }
        std::printf("\n");
    }
}

template <typename... T>
std::string format(const char* f, T... v) {
    char text[128];
    std::snprintf(text, sizeof(text), f, v...);
    return text;
}

constexpr const char* kColumns = "way,skill,gun,level,robots,distance,vest,rounds_carried,fights,won,died,out_of_rounds,time_up,seconds_median,seconds_p90,seconds_any_end,rounds,magazines,"
                                 "hit_rate,weak_share,plate_share,part_share,metres,damage_taken,health_left,bandages,rolls,reloading_share,covered_share";
constexpr const char* kWays[] = {"fights", "still", "walks", "evades"};

void line(std::ostream& out, const Row& r) {
    const Sums s(r.all);
    const Setup& u = r.setup;
    out << kWays[static_cast<size_t>(u.way)] << ',' << u.skill.name << ',' << (u.way == Way::Fights ? weaponName(u.gun) : "-") << ',' << u.level << ',' << nameOf(u.robots) << ',' << u.distance << ',' << u.vest << ',' << u.rounds
        << format(",%d,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.1f,%.2f,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,", s.fights, real(s.share(s.won)), real(s.share(s.died)), real(s.share(s.dry)), real(s.share(s.late)), real(s.median), real(s.p90),
                  real(s.lasts), real(s.rounds), real(s.magazines), real(s.hits), real(s.weak), real(s.plates), real(s.parts), real(s.metres), real(s.hurt), real(s.left))
        << format("%.2f,%.2f,%.3f,%.3f\n", real(s.bandages), real(s.rolls), real(s.reloading), real(s.covered));
}

void files(const Options& o, const std::vector<Row>& rows) {
    if (!o.csv.empty()) {
        std::ofstream out(o.csv, std::ios::binary);
        if (!out) throw std::runtime_error("cannot write " + o.csv);
        out << kColumns << '\n';
        for (const Row& r : rows) line(out, r);
    }
    if (!o.fights.empty()) {
        std::ofstream out(o.fights, std::ios::binary);
        if (!out) throw std::runtime_error("cannot write " + o.fights);
        out << "way,skill,gun,level,robots,seed,end,seconds,opened,shots,bullets,hits,weak,plates,parts,hurt,left,bandages,rolls,reloading,covered,metres\n";
        static constexpr const char* kEnds[] = {"won", "died", "dry", "time"};
        for (const Row& r : rows)
            for (size_t i = 0; i < r.all.size(); ++i) {
                const Result& x = r.all[i];
                out << kWays[static_cast<size_t>(r.setup.way)] << ',' << r.setup.skill.name << ',' << weaponName(r.setup.gun) << ',' << r.setup.level << ',' << nameOf(r.setup.robots) << ',' << static_cast<size_t>(o.first) + i << ','
                    << kEnds[static_cast<size_t>(x.end)] << ',' << x.seconds << ',' << x.opened << ',' << x.shots << ',' << x.bullets << ',' << x.hits << ',' << x.weak << ',' << x.plates << ',' << x.parts << ',' << x.hurt << ',' << x.left << ','
                    << x.bandages << ',' << x.rolls << ',' << x.reloading << ',' << x.covered << ',' << x.metres << '\n';
            }
    }
}

void help() { std::cout << "Fights of a pretend player against the real robots. See the top of tools/fight_sim.cpp.\n"
                           "  --guns a,b|all  --robots a,b+c|all|groups  --levels 1,4  --skill slow,usual,good|all  --seeds N  --first N\n"
                           "  --distance M  --rounds N  --bandages N  --vest P  --health H  --limit S  --open 0|1  --incoming  --ambush  --sides\n"
                           "  --data DIR  --csv FILE  --fights FILE  --long  --threads N  --trace SEED\n"; }

int run(int argc, char** argv) {
    Options o = options(argc, argv);
    if (o.help) return help(), 0;
    if (o.threads == 0) o.threads = static_cast<int>(math::clamp(std::thread::hardware_concurrency(), 1u, 16u));
    spdlog::set_level(spdlog::level::err);
    Data data;
    load(o, data);
    LootData loot;
    std::string error;
    if (!loot.parseItems(text(WL_DATA_DIR "/items.json"), &error)) throw std::runtime_error("items.json: " + error);

    std::vector<Row> rows;
    const auto add = [&](const std::vector<RobotKind>& robots, int gun, int level, const Skill& skill, Way way) {
        Setup s;
        s.robots = robots, s.gun = gun, s.level = level, s.skill = skill, s.way = way;
        const Kind& first = kindOf(robots.front());
        s.distance = o.distance > 0.0f ? o.distance : first.distance;
        s.limit = first.limit;
        for (const RobotKind k : robots) s.limit = std::max(s.limit, kindOf(k).limit);
        if (o.limit > 0.0f) s.limit = o.limit;
        const ItemDef* takes = loot.ammoFor(weaponItem(gun));
        s.rounds = o.rounds > 0 ? o.rounds : 3 * (takes ? takes->stack : 60);
        s.bandages = o.bandages, s.vest = o.vest, s.health = o.health, s.ambush = o.ambush;
        rows.push_back({s, {}});
    };
    if (o.incoming)
        for (const auto& robots : o.robots) {
            add(robots, kBodkin, 1, skills()[1], Way::Still);
            add(robots, kBodkin, 1, skills()[1], Way::Walks);
            for (const Skill& s : o.skill) add(robots, kBodkin, 1, s, Way::Evades);
        }
    else
        for (const Skill& s : o.skill)
            for (const int level : o.levels)
                for (const auto& robots : o.robots)
                    for (const int gun : o.guns) add(robots, gun, level, s, Way::Fights);

    // The ways of the machines, once for each ground, in files that go away again.
    data.yard = Ground(false, o.open), data.wide = Ground(true, o.open);
    const auto began = std::chrono::steady_clock::now();
    const std::string start = (std::filesystem::temp_directory_path() / ("wrackline_fights_" + std::to_string(began.time_since_epoch().count()))).string();
    struct Files {
        Data& d;
        ~Files() { d.yardWays.remove(), d.wideWays.remove(); }
    } goAway{data};
    if (!Ways::make(data.yard, start + "_yard", data.yardWays) || !Ways::make(data.wide, start + "_wide", data.wideWays)) throw std::runtime_error("cannot work out the ways of the machines in " + start);

    if (o.sides) {
        for (const auto& robots : o.robots) {
            std::printf("%s: of what one sees of it, %%\n", nameOf(robots).c_str());
            for (const auto& [from, parts] : sides(data, robots.front())) {
                std::vector<std::pair<std::string, float>> all(parts.begin(), parts.end());
                std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
                std::printf("  %-13s %5.2f m2:", from.c_str(), real(parts.at("m2")));
                for (const auto& [name, share] : all)
                    if (name != "m2" && share >= 0.01f) std::printf(" %s %.0f", name.c_str(), percent(share));
                std::printf("\n");
            }
        }
        return 0;
    }
    if (o.trace) {
        Setup s = rows[o.incoming && o.chosen ? 2 : 0].setup; // with --incoming: he who stands still, or with --skill he who dodges
        s.seed = *o.trace, s.trace = true;
        std::printf("%s, level %d, skill %s, against %s, seed %u\n", weaponName(s.gun), s.level, s.skill.name, nameOf(s.robots).c_str(), s.seed);
        (void)play(data, s);
        return 0;
    }

    playAll(data, rows, o.seeds, o.first, o.threads);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    files(o, rows);

    if (o.incoming) {
        std::printf("He does not shoot and has no bandages in use; %.0f points of vest. `still` stands there, `walks`\ngoes from side to side at the aimed walk and minds no warning, the others move and dodge.\n", real(o.vest));
        std::printf("%-16s %-14s %7s %9s %9s %9s %12s\n", "robots", "he", "died", "median s", "p90 s", "damage", "damage a s");
        for (const Row& r : rows) {
            const Sums s(r.all);
            float seconds = 0.0f, hurt = 0.0f;
            std::vector<float> deaths;
            for (const Result& x : r.all) {
                seconds += x.seconds, hurt += x.hurt;
                if (x.end == End::Died) deaths.push_back(x.seconds);
            }
            std::printf("%-16s %-14s %6.0f%% %9.1f %9.1f %9.0f %12.1f\n", nameOf(r.setup.robots).c_str(), r.setup.way == Way::Evades ? r.setup.skill.name : kWays[static_cast<size_t>(r.setup.way)], percent(s.share(s.died)), real(part(deaths, 0.5f)), real(part(deaths, 0.9f)), real(s.hurt),
                        real(hurt / std::max(seconds, 0.1f)));
        }
    } else {
        for (const Skill& skill : o.skill)
            for (const int level : o.levels) {
                std::printf("\n=== skill %s, guns at level %d, %d fights each, %.0f points of vest, %d bandages ===\n", skill.name, level, o.seeds, real(o.vest), o.bandages);
                matrix("won, %", rows, o, level, skill, [](const Sums& s) { return format("%.0f", percent(s.share(s.won))); });
                matrix("seconds: median / 90 % of those he won", rows, o, level, skill, [](const Sums& s) { return s.won ? format("%.0f/%.0f", real(s.median), real(s.p90)) : std::string("-"); });
                matrix("rounds used (magazines)", rows, o, level, skill, [](const Sums& s) { return format("%.0f(%.1f)", real(s.rounds), real(s.magazines)); });
                matrix("hit rate / share of the hits on a weak point, %", rows, o, level, skill, [](const Sums& s) { return format("%.0f/%.0f", percent(s.hits), percent(s.weak)); });
                matrix("damage taken, before vest and bandages (bandages)", rows, o, level, skill, [](const Sums& s) { return format("%.0f(%.1f)", real(s.hurt), real(s.bandages)); });
                matrix("time spent reloading, %", rows, o, level, skill, [](const Sums& s) { return format("%.0f", percent(s.reloading)); });
            }
        if (o.table) {
            std::printf("\n%-6s %-10s %2s %-14s %5s %5s %5s %5s %7s %7s %7s %6s %5s %5s %5s %5s %6s %7s %5s %5s %5s %5s\n", "skill", "gun", "lv", "robots", "won%", "died%", "dry%", "time%", "median", "p90", "rounds", "mags", "hit%", "weak%", "plat%", "part%",
                        "metres", "damage", "left", "band", "load%", "hid%");
            for (const Row& r : rows) {
                const Sums s(r.all);
                std::printf("%-6s %-10s %2d %-14s %5.0f %5.0f %5.0f %5.0f %7.1f %7.1f %7.0f %6.1f %5.0f %5.0f %5.0f %5.0f %6.0f %7.0f %5.0f %5.1f %5.0f %5.0f\n", r.setup.skill.name, weaponName(r.setup.gun), r.setup.level, nameOf(r.setup.robots).c_str(),
                            percent(s.share(s.won)), percent(s.share(s.died)), percent(s.share(s.dry)), percent(s.share(s.late)), real(s.median), real(s.p90), real(s.rounds), real(s.magazines), percent(s.hits), percent(s.weak), percent(s.plates),
                            percent(s.parts), real(s.metres), real(s.hurt), real(s.left), real(s.bandages), percent(s.reloading), percent(s.covered));
            }
        }
    }
    std::printf("\n%zu fights in %.0f s\n", rows.size() * static_cast<size_t>(o.seeds), took);
    return 0;
}

} // namespace
} // namespace wl

int main(int argc, char** argv) {
    try {
        return wl::run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 2;
    }
}
