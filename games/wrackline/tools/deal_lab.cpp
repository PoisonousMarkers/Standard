// Looks at what the raids of the Long Flats are dealt from (assets/data/deal_flats.json), without a screen.
//   wrackline_deal_lab --check                 every added round, key, thing, way out and road against the machines' ways
//   wrackline_deal_lab --deals N [--seed S]    deals N raids of one game and reports how fair and how different they are
//   wrackline_deal_lab --show N [--seed S]     one line each for the raids 1 to N
//   wrackline_deal_lab --grid FILE [--step M]  where which machine can stand, as text: site x z y mask (1 Drover, 2 Bulwark, 4 Picker), its own coordinates
//   wrackline_deal_lab --way x z x z ...       a road between places of the map's middle, for a Drover, as numbers for the file
// The same options give the same report.
#include "FlatsLand.h"
#include "RaidDeal.h"
#include "RaidGame.h"
#include "assets/Assets.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace wl {
namespace {

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

LootData shipped() {
    const auto text = [](const char* file) {
        std::ostringstream out;
        out << std::ifstream(std::string(WL_DATA_DIR) + "/" + file).rdbuf();
        return out.str();
    };
    LootData d;
    std::string error;
    if (!d.parseContainers(text("containers.json"), &error) || !d.parseItems(text("items.json"), &error) || !d.parseLoot(text("loot.json"), &error)) std::printf("%s\n", error.c_str());
    return d;
}

struct Lab {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    RaidRules rules;
    LootData data;
    std::shared_ptr<const FlatsLand> land;
    RaidGame game;
    int wrong = 0;
    explicit Lab(std::shared_ptr<const FlatsLand> l) : data(shipped()), land(l), game(world, physics, nav, tuning, rules, data, art, l) {}

    const Navigation& mesh(RobotKind k) { return *game.sim().context().navFor(k); }
    void bad(const std::string& what) {
        ++wrong;
        std::printf("  WRONG %s\n", what.c_str());
    }
    std::string text(const vec3& p) const {
        char out[96];
        std::snprintf(out, sizeof out, "%.1f %.1f %.1f", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
        return out;
    }
    bool reachable(const Navigation& n, const vec3& p, float near) const {
        const auto from = nav.nearestPoint(land->start().position, vec3(2.0f, 1.0f, 2.0f)), to = n.nearestPoint(p, vec3(near, 0.8f, near));
        if (!from || !to) return false;
        const auto start = n.nearestPoint(*from, vec3(3.0f, 1.0f, 3.0f));
        return start && !n.findPath(*start, *to).empty();
    }

    void check(const DealPool& pool) {
        std::map<std::string, float> own, all;
        std::set<std::string> ids;
        for (const Post& p : land->field().posts) ids.insert(p.id);
        for (const DealPool::Round& r : pool.rounds) {
            const Post& p = r.post;
            all[r.site] += pool.weight(p.kind);
            if (ids.count(p.id)) {
                own[r.site] += pool.weight(p.kind);
                continue;
            }
            const float start = flat(p.at.position, land->start().position);
            if (start < 40.0f && p.kind != RobotKind::Lark) bad(p.id + " stands " + std::to_string(start) + " m from where you set out");
            if (r.site != land->siteAt(p.at.position)) bad(p.id + " is not in its site but in \"" + land->siteAt(p.at.position) + "\"");
            for (const vec3& q : p.route)
                if (!p.home.contains(q)) bad(p.id + " goes out of its home at " + text(q));
            if (p.kind == RobotKind::Lark) continue;
            const Navigation& n = mesh(p.kind);
            float round = 0.0f;
            for (size_t i = 0; i < p.route.size(); ++i) {
                const vec3 &a = p.route[i], &b = p.route[(i + 1) % p.route.size()];
                const auto at = n.nearestPoint(a, vec3(0.6f, 0.6f, 0.6f)), to = n.nearestPoint(b, vec3(0.6f, 0.6f, 0.6f));
                if (!at) {
                    const auto close = n.nearestPoint(a, vec3(5.0f, 1.5f, 5.0f));
                    bad(p.id + " can't stand at corner " + std::to_string(i) + ", " + text(a) + (close ? ", nearest is " + text(*close - (a - vec3(0.0f))) + " further" : ", nothing near"));
                    continue;
                }
                if (!to || p.route.size() < 2) continue;
                const std::vector<vec3> path = n.findPath(*at, *to);
                float length = 0.0f;
                for (size_t k = 1; k < path.size(); ++k) length += glm::length(path[k] - path[k - 1]);
                if (path.empty()) bad(p.id + " finds no way from corner " + std::to_string(i));
                else if (length > 2.0f * flat(*at, *to) + 10.0f) bad(p.id + " takes " + std::to_string(length) + " m from corner " + std::to_string(i) + ", straight it is " + std::to_string(flat(*at, *to)));
                round += length;
            }
            if (!reachable(mesh(p.kind), p.at.position, 0.8f)) std::printf("  note  %s keeps to a place of its own\n", p.id.c_str());
            std::printf("  %-28s %-8s round of %.0f m\n", p.id.c_str(), robotName(p.kind), static_cast<double>(round));
        }
        for (const auto& [site, w] : all) std::printf("  %-20s danger %4.0f of its own, %4.0f to pick from\n", site.c_str(), static_cast<double>(own[site]), static_cast<double>(w));
        const Navigation& small = mesh(RobotKind::Picker);
        const auto lies = [&](const std::string& what, const vec3& p) {
            // A thing may lie on a table: some floor beside it, under it or a little over it has to be there.
            bool there = false;
            for (float down = -0.3f; down <= 1.5f && !there; down += 0.3f) there = reachable(small, p - vec3(0.0f, down, 0.0f), 1.4f);
            // Up a ladder or over a sill no machine goes, but you do: it is enough that the site's own things lie there.
            for (const RaidThing& t : land->things()) there |= glm::length(t.at - p) < 4.0f && std::abs(t.at.y - p.y) < 1.3f;
            if (!there) bad(what + " at " + text(p) + " can't be got to");
            const RayHit under = physics.raycast(Ray{p + vec3(0.0f, 0.35f, 0.0f), {0, -1, 0}}, 3.0f, kLayerWorld);
            if (!under) bad(what + " at " + text(p) + " lies on nothing");
            else if (p.y - under.point.y > 0.25f || p.y - under.point.y < -0.1f) bad(what + " at " + text(p) + " is " + std::to_string(p.y - under.point.y) + " m over what is under it");
        };
        for (const DealPool::Spot3& p : pool.places) lies("a thing", p.at);
        for (const auto& [name, places] : pool.keys)
            for (const vec3& p : places) lies("the key of " + name, p);
        for (const ExitPlace& e : pool.exits) {
            if (!reachable(small, e.board, 1.5f)) bad(e.name + " at " + text(e.board) + " can't be got to");
            for (const ExitPlace& o : pool.exits)
                if (&o < &e && flat(o.at, e.at) < 45.0f) bad(e.name + " is close to " + o.name);
        }
        for (const DealPool::Road& r : pool.roads) {
            for (size_t i = 0; i < r.way.size(); ++i) {
                if (!mesh(RobotKind::Bulwark).nearestPoint(r.way[i], vec3(1.0f, 1.0f, 1.0f))) bad("a Bulwark can't stand on the road from " + r.from + " to " + r.to + " at " + text(r.way[i]));
                const auto round = [&] { // m of the way there; a ray alone stops at seams of the mesh, too
                    const std::vector<vec3> path = nav.findPath(r.way[i - 1], r.way[i]);
                    return path.empty() ? 1.0e9f : wayLength(path);
                };
                if (i > 0 && nav.raycast(r.way[i - 1], r.way[i]) && round() > 1.02f * flat(r.way[i - 1], r.way[i]) + 0.1f) bad("the road from " + r.from + " to " + r.to + " is not straight before " + text(r.way[i]));
            }
            std::printf("  road %s - %s: %.0f m, %.0f s, %zu machines\n", r.from.c_str(), r.to.c_str(), static_cast<double>(wayLength(r.way)), static_cast<double>(wayLength(r.way)) / 1.9, r.file.size());
        }
        for (const DealPool::Fall& f : pool.falls)
            if (!reachable(small, f.at, 1.0f)) bad("a load at " + text(f.at) + " can't be got to");
        std::printf("%d wrong\n", wrong);
    }

    void show(const RaidDeal& d, const DealPool& pool, int number) {
        std::string busy, quiet, shut, exits, what;
        for (const auto& [s, c] : d.crowds) (c == Crowd::Busy ? busy : c == Crowd::Quiet ? quiet : shut) += c == Crowd::Usual ? "" : s + "; ";
        for (const ExitPlace& e : d.exits) exits += e.kind == ExitKind::Skip && !e.shut ? "" : e.name + (e.shut ? " (shut)" : "") + ", ";
        for (const Happening& h : d.happenings) what += std::string(hapName(h.kind)) + " " + clockText(h.from) + (h.site.empty() ? "" : " " + h.site) + (h.goal.empty() ? "" : " > " + h.goal) + "; ";
        std::printf("%3d  busy %s quiet %s| %zu machines, danger %.0f | %s| %s\n", number, busy.c_str(), quiet.c_str(), d.posts.size(), static_cast<double>(pool.weight(d.posts)), exits.c_str(), what.c_str());
    }

    void deals(const DealPool& pool, int count, u32 seed, bool each) {
        const float usual = pool.weight(land->field().posts);
        float least = 1.0e9f, most = 0.0f;
        std::map<std::string, int> seen, busy, boats, events;
        std::map<std::string, std::pair<float, int>> bySite;
        double same = 0.0;
        std::set<std::string> before;
        for (int n = 1; n <= count; ++n) {
            const RaidDeal d = dealRaid(*land, pool, {static_cast<u32>(Dice(seed, "raid " + std::to_string(n)).next()), seed, n, 1500.0});
            if (each) show(d, pool, n);
            const float w = pool.weight(d.posts);
            least = std::min(least, w), most = std::max(most, w);
            std::set<std::string> now;
            for (const Post& p : d.posts) ++seen[p.id], now.insert(p.id), bySite[land->siteAt(p.at.position)].first += pool.weight(p.kind);
            int both = 0;
            for (const std::string& id : now) both += static_cast<int>(before.count(id));
            if (n > 1) same += static_cast<double>(both) / static_cast<double>(now.size());
            before = std::move(now);
            for (const auto& [s, c] : d.crowds) busy[s] += c == Crowd::Busy;
            for (const ExitPlace& e : d.exits) boats[e.name + (e.shut ? " shut" : "")]++;
            for (const Happening& h : d.happenings) ++events[hapName(h.kind)];
        }
        std::printf("danger %.0f as written, %.0f to %.0f dealt; %.0f%% of the rounds are those of the raid before\n", static_cast<double>(usual), static_cast<double>(least), static_cast<double>(most), 100.0 * same / std::max(count - 1, 1));
        const auto print = [&](const char* head, const std::map<std::string, int>& all) {
            std::printf("%s:", head);
            for (const auto& [name, n] : all) std::printf(" %s %d%%,", name.c_str(), static_cast<int>(100.0 * n / count + 0.5));
            std::printf("\n");
        };
        print("rounds", seen), print("busy", busy), print("ways out", boats), print("happenings", events);
        for (const auto& [s, w] : bySite) std::printf("  %s: danger %.1f a raid\n", s.c_str(), static_cast<double>(w.first) / count);
    }

    void grid(const std::string& file, float step) {
        std::ofstream out(file);
        for (const SitePlan& p : sitePlans()) {
            if (std::string(p.key) == "flats") continue;
            const SiteFile& s = *land->site(p.key);
            for (float x = s.bounds.min.x; x <= s.bounds.max.x; x += step)
                for (float z = s.bounds.min.y; z <= s.bounds.max.y; z += step) {
                    float before = -100.0f;
                    for (float y = p.at.y - 5.0f; y < p.at.y + 9.0f; y += 0.4f) {
                        int mask = 0;
                        float at = y;
                        const vec3 near(0.3f * step, 0.25f, 0.3f * step);
                        for (const auto& [kind, bit] : {std::pair(RobotKind::Drover, 1), std::pair(RobotKind::Bulwark, 2), std::pair(RobotKind::Picker, 4)})
                            if (const auto q = mesh(kind).nearestPoint({x, y, z}, near)) mask |= bit, at = q->y;
                        if (!mask || at - before < 0.5f) continue;
                        before = at;
                        out << p.key << ' ' << x - p.at.x << ' ' << z - p.at.z << ' ' << at - p.at.y << ' ' << mask << '\n';
                    }
                }
        }
    }

    void way(const std::vector<float>& places) {
        const Navigation& n = mesh(RobotKind::Bulwark);
        std::vector<vec3> all;
        for (size_t i = 0; i + 3 < places.size(); i += 2) {
            const auto on = [&](size_t k) { return n.nearestPoint({places[k], land->height(places[k], places[k + 1]), places[k + 1]}, vec3(6.0f, 3.0f, 6.0f)); };
            const auto a = on(i), b = on(i + 2);
            const std::vector<vec3> path = a && b ? n.findPath(*a, *b) : std::vector<vec3>{};
            if (path.empty()) std::printf("no way from %g %g\n", static_cast<double>(places[i]), static_cast<double>(places[i + 1]));
            all.insert(all.end(), path.begin() + (all.empty() || path.empty() ? 0 : 1), path.end());
        }
        float lowest = 100.0f;
        for (const vec3& p : all) std::printf("[%.1f, 0, %.1f], ", static_cast<double>(p.x), static_cast<double>(p.z)), lowest = std::min(lowest, p.y);
        std::printf("\n%.0f m, lowest %.1f\n", static_cast<double>(wayLength(all)), static_cast<double>(lowest));
    }
};

} // namespace
} // namespace wl

int main(int argc, char** argv) {
    using namespace wl;
    std::string mode, file;
    int count = 0;
    u32 seed = 1;
    float step = 1.0f;
    std::vector<float> places;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--check") mode = a;
        else if (a == "--deals" || a == "--show") mode = a, count = std::atoi(next());
        else if (a == "--grid") mode = a, file = next();
        else if (a == "--seed") seed = static_cast<u32>(std::strtoul(next(), nullptr, 10));
        else if (a == "--step") step = static_cast<float>(std::atof(next()));
        else if (a == "--way") {
            mode = a;
            while (i + 1 < argc) places.push_back(static_cast<float>(std::atof(argv[++i])));
        }
    }
    if (mode.empty()) {
        std::printf("--check | --deals N | --show N | --grid FILE | --way x z x z ...   [--seed S] [--step M]\n");
        return 2;
    }
    assets::setRoot(std::string(WL_DATA_DIR) + "/../");
    Lab lab(FlatsLand::load());
    if (mode == "--grid") return lab.grid(file, step), 0;
    if (mode == "--way") return lab.way(places), 0;
    std::string error;
    const auto pool = DealPool::load(*lab.land, &error);
    if (!pool) {
        std::printf("deal_flats.json: %s\n", error.empty() ? "it is not there" : error.c_str());
        return 1;
    }
    if (mode == "--check") lab.check(*pool);
    else lab.deals(*pool, count, seed, mode == "--show");
    return lab.wrong ? 1 : 0;
}
