// Prints kill times for every gun, every level, every gun mod and every combination, from the data files:
//   wrackline_mod_table <data folder> [--design-scupper] [--csv]
// --design-scupper: the Scupper with 6 rounds and one reload of 2.4 s, as in the design, not 5 loaded one by one.
#include "KillTimes.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace wl;

namespace {

constexpr size_t kScenarios = kKillTargetCount * (1 + kKillDistances.size()); // table method, then each distance

std::string format(const char* f, ...) {
    char b[256];
    va_list args;
    va_start(args, f);
    std::vsnprintf(b, sizeof(b), f, args);
    va_end(args);
    return b;
}
std::string time(const KillTime& k) { return k.killed ? format("%.2f", static_cast<double>(k.seconds)) : ">60"; }

struct Row {
    GunBuild build;
    std::array<KillTime, kScenarios> kills;
};
size_t scenario(size_t target, size_t way) { return way * kKillTargetCount + target; }

std::vector<Row> work(const Tuning& t, const GunModCatalog& c, int gun) {
    const auto targets = killTargets(t.robots);
    std::vector<Row> rows;
    for (GunBuild& b : gunBuilds(t, c, gun)) {
        Row r{std::move(b), {}};
        for (size_t i = 0; i < targets.size(); ++i) {
            r.kills[scenario(i, 0)] = tableKill(t, gun, r.build.numbers, targets[i]);
            for (size_t d = 0; d < kKillDistances.size(); ++d) r.kills[scenario(i, d + 1)] = aimedKill(t, gun, r.build.numbers, targets[i], kKillDistances[d]);
        }
        rows.push_back(std::move(r));
    }
    return rows;
}

std::string weaponRounds(const Tuning& t) { // as the game has it
    const WeaponTuning& s = t.weapons[kScupper];
    return format(", %d rounds, %.2f s %s", s.magazine, static_cast<double>(s.reload), s.shellByShell ? "for each" : "for all");
}

std::string line(std::vector<std::string> cells) {
    std::string out = "|";
    for (const std::string& c : cells) out += " " + c + " |";
    return out + "\n";
}

void singles(const std::vector<Row>& rows, const std::vector<KillTarget>& targets) {
    std::vector<std::string> head{"Part"}, rule{"---"};
    for (const KillTarget& t : targets) head.push_back(t.name), rule.push_back("---");
    std::printf("Every pellet hits, 5 m (the design's way): shots, and seconds from the first to the last.\n\n%s%s", line(head).c_str(), line(rule).c_str());
    for (const Row& r : rows) {
        if (r.build.mods.size() > 1) continue;
        std::vector<std::string> cells{r.build.name()};
        for (size_t i = 0; i < targets.size(); ++i) cells.push_back(std::to_string(r.kills[scenario(i, 0)].shots) + ", " + time(r.kills[scenario(i, 0)]) + " s");
        std::printf("%s", line(cells).c_str());
    }
    std::printf("\nAimed, with the spread: seconds from raising the gun, at 10 / 25 / 50 / 80 m.\n\n%s%s", line(head).c_str(), line(rule).c_str());
    for (const Row& r : rows) {
        if (r.build.mods.size() > 1) continue;
        std::vector<std::string> cells{r.build.name()};
        for (size_t i = 0; i < targets.size(); ++i) {
            std::string all;
            for (size_t d = 0; d < kKillDistances.size(); ++d) all += (d ? " / " : "") + time(r.kills[scenario(i, d + 1)]);
            cells.push_back(all);
        }
        std::printf("%s", line(cells).c_str());
    }
}

void combinations(const std::vector<Row>& rows) {
    std::printf("\n**Worse than another in every number that has a better and a worse** (same aimed view):\n\n");
    int found = 0;
    for (const Row& b : rows)
        for (const Row& a : rows)
            if (dominates(a.build.numbers, b.build.numbers)) {
                std::printf("- %s: %s is better\n", b.build.name().c_str(), a.build.name().c_str());
                ++found;
                break;
            }
    if (!found) std::printf("- none\n");

    std::array<float, kScenarios> best, worst;
    for (size_t s = 0; s < kScenarios; ++s) {
        best[s] = kKillTimeCap, worst[s] = 0.0f;
        for (const Row& r : rows) best[s] = std::min(best[s], r.kills[s].seconds), worst[s] = std::max(worst[s], r.kills[s].seconds);
    }
    // Cases where every gun does the same say nothing.
    size_t telling = 0;
    for (size_t s = 0; s < kScenarios; ++s) telling += worst[s] > best[s] * 1.02f + 1.0e-3f;
    struct Score { const Row* row; size_t best = 0, worst = 0; float mean = 0.0f; };
    std::vector<Score> scores;
    for (const Row& r : rows) {
        Score k{&r};
        for (size_t s = 0; s < kScenarios; ++s) {
            if (worst[s] <= best[s] * 1.02f + 1.0e-3f) continue;
            k.best += r.kills[s].seconds <= best[s] * 1.02f + 1.0e-3f;
            k.worst += r.kills[s].seconds >= worst[s] * 0.98f - 1.0e-3f;
        }
        for (size_t s = kKillTargetCount; s < kScenarios; ++s) k.mean += std::log(r.kills[s].seconds / rows[0].kills[s].seconds) / static_cast<float>(kScenarios - kKillTargetCount);
        k.mean = std::exp(k.mean);
        scores.push_back(k);
    }
    for (const bool top : {true, false}) {
        std::printf("\n**%s of the %zu cases that differ, within 2%%**:\n\n", top ? "Quickest in most" : "Slowest in most", telling);
        std::stable_sort(scores.begin(), scores.end(), [&](const Score& a, const Score& b) { return top ? a.best > b.best : a.worst > b.worst; });
        for (size_t i = 0; i < std::min<size_t>(4, scores.size()); ++i)
            std::printf("- %s: %zu%s\n", scores[i].row->build.name().c_str(), top ? scores[i].best : scores[i].worst, (top ? scores[i].best : scores[i].worst) == telling ? ", all of them" : "");
    }
    std::stable_sort(scores.begin(), scores.end(), [](const Score& a, const Score& b) { return a.mean < b.mean; });
    std::printf("\n**Aimed kill times against the standard gun, averaged over all distances and targets**: quickest and slowest five:\n\n");
    for (size_t i = 0; i < scores.size(); ++i) {
        if (i >= 5 && i + 5 < scores.size()) continue;
        std::printf("- %+.0f%%  %s\n", static_cast<double>((scores[i].mean - 1.0f) * 100.0f), scores[i].row->build.name().c_str());
    }
}

// Each mod against the standard part, with everything else that can be on the gun.
void showing(const std::vector<Row>& rows, const GunModCatalog& c, int gun) {
    std::printf("\n**What each part does to kill times**, against the standard part, over every way to fit the other slots:\n\n%s%s", line({"Part", "Quicker", "Slower", "No difference", "Never in a kill time"}).c_str(), line({"---", "---", "---", "---", "---"}).c_str());
    for (const GunMod& m : c.mods) {
        if (m.gun != gun) continue;
        int quicker = 0, slower = 0, same = 0;
        for (const Row& with : rows) {
            if (std::find(with.build.mods.begin(), with.build.mods.end(), &m) == with.build.mods.end()) continue;
            std::vector<const GunMod*> others;
            for (const GunMod* o : with.build.mods)
                if (o != &m) others.push_back(o);
            const auto without = std::find_if(rows.begin(), rows.end(), [&](const Row& r) { return r.build.mods == others; });
            for (size_t s = 0; s < kScenarios; ++s) {
                const float d = with.kills[s].seconds - without->kills[s].seconds;
                (d < -5.0e-3f ? quicker : d > 5.0e-3f ? slower : same)++;
            }
        }
        const std::string note = quicker == 0 && slower == 0 ? "neither its gain nor its cost" : quicker == 0 ? "its gain" : slower == 0 ? "its cost" : "";
        std::printf("%s", line({m.name + " (" + slotName(m.slot) + ")", std::to_string(quicker), std::to_string(slower), std::to_string(same), note}).c_str());
    }
}

// The gun with its own parts at each of its levels.
void levels(const Tuning& t, const GunLevels& all, const GunModCatalog& c, int gun, const std::vector<KillTarget>& targets) {
    GunLoadout loadout(t);
    loadout.setCatalog(c);
    loadout.setLevels(all);
    std::vector<std::string> head{"Level"}, rule{"---"};
    for (const KillTarget& k : targets) head.push_back(k.name), rule.push_back("---");
    head.push_back("What it changes"), rule.push_back("---");
    std::printf("\nIts levels, aimed, at 10 / 25 / 50 / 80 m.\n\n%s%s", line(head).c_str(), line(rule).c_str());
    for (int l = 1; l <= kMostLevel; ++l) {
        const GunNumbers before = loadout.numbers(gun);
        loadout.setLevel(gun, l);
        const GunNumbers now = loadout.numbers(gun);
        std::vector<std::string> cells{levelName(l)};
        for (const KillTarget& k : targets) {
            std::string times;
            for (size_t d = 0; d < kKillDistances.size(); ++d) times += (d ? " / " : "") + time(aimedKill(t, gun, now, k, kKillDistances[d]));
            cells.push_back(times);
        }
        std::string what;
        for (const SheetChange& change : compare(before, now)) what += (what.empty() ? "" : ", ") + change.text();
        cells.push_back(what);
        std::printf("%s", line(cells).c_str());
    }
}

void csv(const std::vector<Row>& rows, const std::vector<KillTarget>& targets, int gun, bool head) {
    if (head) {
        std::printf("gun,parts");
        for (const SheetRow& r : gunSheet(rows[0].build.numbers)) std::printf(",%s", (r.name == "Loading a round" ? std::string("Reload") : r.name).c_str());
        for (const KillTarget& t : targets) std::printf(",\"%s: shots at 5 m\",\"%s: s at 5 m\"", t.name.c_str(), t.name.c_str());
        for (const float d : kKillDistances)
            for (const KillTarget& t : targets) std::printf(",\"%s: s aimed at %g m\"", t.name.c_str(), static_cast<double>(d));
        std::printf("\n");
    }
    for (const Row& r : rows) {
        std::printf("%s,\"%s\"", weaponName(gun), r.build.name().c_str());
        for (const SheetRow& s : gunSheet(r.build.numbers)) std::printf(",%.4g", static_cast<double>(s.value));
        for (size_t i = 0; i < targets.size(); ++i) std::printf(",%d,%s", r.kills[scenario(i, 0)].shots, time(r.kills[scenario(i, 0)]).c_str());
        for (size_t d = 0; d < kKillDistances.size(); ++d)
            for (size_t i = 0; i < targets.size(); ++i) std::printf(",%s", time(r.kills[scenario(i, d + 1)]).c_str());
        std::printf("\n");
    }
}

} // namespace

int main(int argc, char** argv) {
    bool designScupper = false, asCsv = false;
    std::string folder;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--design-scupper")) designScupper = true;
        else if (!std::strcmp(argv[i], "--csv")) asCsv = true;
        else folder = argv[i];
    }
    const auto read = [&](const char* file) {
        std::ifstream in(folder + "/" + file + ".json");
        std::stringstream text;
        text << in.rdbuf();
        if (!in.good() || text.str().empty()) {
            std::fprintf(stderr, "can't read %s/%s.json\nusage: wrackline_mod_table <data folder> [--design-scupper] [--csv]\n", folder.c_str(), file);
            std::exit(1);
        }
        return text.str();
    };
    Tuning t;
    GunModCatalog c;
    std::string error;
    for (const char* file : {"movement", "weapons", "robots"})
        if (!parseTuning(t, file, read(file), &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    if (!parseGunMods(c, read("gun_mods"), &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    GunLevels l;
    if (!parseGunLevels(l, read("gun_levels"), &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    if (designScupper) {
        WeaponTuning& s = t.weapons[kScupper];
        s.magazine = 6;
        s.reload = s.reloadEmpty = 2.4f;
        s.shellByShell = false;
    }
    const auto targets = killTargets(t.robots);
    if (!asCsv) {
        std::printf("Worked out by `wrackline_mod_table` with the game's own guns and the numbers in its data files; nobody has played this.\n\n"
                    "The aimed times count each bullet as its damage times its chance to hit a disc, by the game's spread: ");
        for (size_t i = 0; i < targets.size(); ++i) std::printf("%s%s %.2f m", i ? ", " : "", targets[i].name.c_str(), static_cast<double>(targets[i].radius));
        std::printf(" (radius). The shooter stands still, aims at the middle, fires at the quickest pace (all out or waiting for the spread) and reloads. "
                    "**Left out:** recoil, bullet drop, moving targets, louvres shutting, swapping guns, hip fire. So recoil, swap time, hip spread, aimed view, noise and weight never show here. "
                    ">60: not within a minute, counted as 60 s in averages.\n\n");
    }
    for (int g = 0; g < kWeaponCount; ++g) {
        if (designScupper && !asCsv && g != kScupper) continue; // the others are the same
        const std::vector<Row> rows = work(t, c, g);
        if (asCsv) {
            csv(rows, targets, g, g == 0);
            continue;
        }
        std::printf("## %s%s\n\n", weaponName(g), designScupper ? ", 6 rounds and one 2.4 s reload" : g == kScupper ? weaponRounds(t).c_str() : "");
        singles(rows, targets);
        levels(t, l, c, g, targets);
        if (rows.size() > 1) { // a gun without parts has nothing to combine
            combinations(rows);
            showing(rows, c, g);
        }
        std::printf("\n");
    }
    return 0;
}
