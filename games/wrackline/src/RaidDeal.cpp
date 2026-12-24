#include "RaidDeal.h"
#include "Machine.h"
#include "Roster.h"
#include "SiteFile.h"
#include "Weather.h"
#include <Standard.h>
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>

namespace wl {

namespace {
// PLACEHOLDERS, to be turned once people have played with them:
constexpr float kBusy = 1.4f, kQuiet = 0.55f;    // times the danger that a site has of its own
constexpr float kLeast = 0.8f, kMost = 1.1f;     // the same of all the others, which make up for those
constexpr float kOff = 0.08f;                    // so far may the whole raid be from its usual danger
constexpr float kFromYou = 40.0f;                // m: nobody stands nearer than that when you set out
constexpr float kVisitorFromYou = 80.0f;         // m: and no visitor nearer than that
constexpr int kQuietSites = 2, kBusyCases = 2, kQuietCases = -2;   // cases more at the busy one; each quiet one has fewer
constexpr float kApart = 2.5f;                   // m between the rounds of two that drive and are too big to pass
constexpr float kShut = 0.6f;                    // how often a skip is out of order
constexpr double kFirst = 120.0, kLast = 1260.0; // s of a raid of 25 minutes: nothing begins before or after
constexpr double kGap = 150.0;                   // s between the beginnings of two happenings
constexpr double kNotice = 50.0;                 // s from the word to the thing
constexpr double kFair = 1500.0;                 // s of that raid

template <class T> void shuffle(std::vector<T>& all, Dice& dice) {
    for (size_t i = all.size(); i > 1; --i) std::swap(all[i - 1], all[static_cast<size_t>(dice.between(0, static_cast<int>(i) - 1))]);
}
template <class T> const T& oneOf(const std::vector<T>& all, Dice& dice) { return all[static_cast<size_t>(dice.between(0, static_cast<int>(all.size()) - 1))]; }
template <class T> bool holds(const std::vector<T>& all, const T& one) { return std::find(all.begin(), all.end(), one) != all.end(); }

float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }

std::optional<RobotKind> kindOf(const std::string& name) {
    for (int k = 0; k < 64; ++k)
        if (name == robotName(static_cast<RobotKind>(k))) return static_cast<RobotKind>(k);
    return {};
}
bool drives(RobotKind k) { return k != RobotKind::Lark; }

float distance(const vec2& a, const vec2& b, const vec2& p) {
    const vec2 d = b - a;
    const float l = glm::dot(d, d);
    return glm::length(a + d * (l > 0.0f ? math::saturate(glm::dot(p - a, d) / l) : 0.0f) - p);
}
// About how close two rounds come to each other: from the corners of each to the other.
float between(const std::vector<vec3>& a, const std::vector<vec3>& b) {
    float least = 1.0e9f;
    const auto from = [&](const std::vector<vec3>& x, const std::vector<vec3>& y) {
        for (const vec3& p : x)
            for (size_t i = 0; i < y.size(); ++i) {
                const vec3 &u = y[i], &v = y[(i + 1) % y.size()];
                if (std::abs(p.y - u.y) < 2.5f) least = std::min(least, distance({u.x, u.z}, {v.x, v.z}, {p.x, p.z}));
            }
    };
    from(a, b);
    from(b, a);
    return least;
}

std::string listed(const std::vector<std::string>& all) {
    std::string out;
    for (size_t i = 0; i < all.size(); ++i) out += (i == 0 ? "" : i + 1 == all.size() ? " and " : ", ") + all[i];
    return out;
}
} // namespace

const char* crowdName(Crowd c) { return c == Crowd::Busy ? "crowded" : c == Crowd::Quiet ? "quiet" : "as usual"; }

Crowd RaidDeal::crowdAt(const std::string& site) const {
    const auto found = crowds.find(site);
    return found == crowds.end() ? Crowd::Usual : found->second;
}

// --- As data ----------------------------------------------------------------------------------

namespace {
Json toSave(const ExitPlace& e) {
    Json j = {{"kind", static_cast<int>(e.kind)}, {"name", e.name}, {"at", wl::toSave(e.at)}, {"board", wl::toSave(e.board)}, {"half", {e.half.x, e.half.y}}, {"yaw", e.yaw}, {"shut", e.shut}};
    if (e.winch) j["winch"] = wl::toSave(*e.winch);
    return j;
}
bool fromSave(const Json& j, ExitPlace& out) {
    ExitPlace e;
    int kind = -1;
    if (!j.is_object() || !wl::fromSave(j, "kind", kind) || kind < 0 || kind > static_cast<int>(ExitKind::Hatch) || !wl::fromSave(j, "name", e.name) || !wl::fromSave(j, "at", e.at) || !wl::fromSave(j, "board", e.board) ||
        !wl::fromSave(j, "yaw", e.yaw) || !wl::fromSave(j, "shut", e.shut) || !j.contains("half") || !j["half"].is_array() || j["half"].size() != 2 || !j["half"][0].is_number() || !j["half"][1].is_number())
        return false;
    e.kind = static_cast<ExitKind>(kind);
    e.half = {j["half"][0].get<float>(), j["half"][1].get<float>()};
    if (j.contains("winch") && !wl::fromSave(j["winch"], e.winch.emplace())) return false;
    out = std::move(e);
    return true;
}
template <class T, class Read> bool readAll(const Json& j, const char* key, std::vector<T>& out, Read read) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() > 1000) return false;
    out.clear();
    for (const Json& e : *it)
        if (!read(e, out.emplace_back())) return false;
    return true;
}
} // namespace

Json RaidDeal::save() const {
    Json j = {{"seed", seed}, {"ground", ground}, {"crowds", Json::object()}, {"posts", Json::array()}, {"exits", Json::array()}, {"things", Json::array()}, {"happenings", Json::array()}, {"word", word}};
    for (const auto& [site, crowd] : crowds) j["crowds"][site] = static_cast<int>(crowd);
    for (const Post& p : posts) j["posts"].push_back(wl::toSave(p));
    for (const ExitPlace& e : exits) j["exits"].push_back(toSave(e));
    for (const RaidThing& t : things) j["things"].push_back({{"item", t.item}, {"count", t.count}, {"at", wl::toSave(t.at)}});
    for (const Happening& h : happenings) j["happenings"].push_back(h.save());
    return j;
}

bool RaidDeal::load(const Json& j, RaidDeal& out) {
    RaidDeal d;
    if (!j.is_object() || !wl::fromSave(j, "seed", d.seed) || !wl::fromSave(j, "ground", d.ground) || !j.contains("crowds") || !j["crowds"].is_object()) return false;
    for (const auto& [site, crowd] : j["crowds"].items()) {
        if (!crowd.is_number_integer() || crowd.get<int>() < 0 || crowd.get<int>() > static_cast<int>(Crowd::Busy)) return false;
        d.crowds[site] = static_cast<Crowd>(crowd.get<int>());
    }
    const bool ok = readAll(j, "posts", d.posts, [](const Json& e, Post& p) { return wl::fromSave(e, p); }) && readAll(j, "exits", d.exits, [](const Json& e, ExitPlace& p) { return fromSave(e, p); }) &&
                    readAll(j, "things", d.things, [](const Json& e, RaidThing& t) { return e.is_object() && wl::fromSave(e, "item", t.item) && wl::fromSave(e, "count", t.count) && wl::fromSave(e, "at", t.at); }) &&
                    readAll(j, "happenings", d.happenings, [](const Json& e, Happening& h) { return Happening::load(e, h); }) && readAll(j, "word", d.word, [](const Json& e, std::string& s) {
                        if (!e.is_string()) return false;
                        s = e.get<std::string>();
                        return true;
                    });
    if (!ok || d.posts.empty() || d.exits.empty()) return false;
    out = std::move(d);
    return true;
}

// --- What there is to pick from ---------------------------------------------------------------

float DealPool::weight(RobotKind k) const {
    const auto found = danger.find(k);
    return found == danger.end() ? 1.0f : found->second;
}

float DealPool::weight(const std::vector<Post>& posts) const {
    float all = 0.0f;
    for (const Post& p : posts) all += weight(p.kind);
    return all;
}

std::optional<DealPool> DealPool::load(const RaidLand& land, std::string* error) {
    const auto text = assets::readText("data/deal_" + std::string(land.key()) + ".json");
    if (!text) return {};
    return read(land, *text, error);
}

std::optional<DealPool> DealPool::read(const RaidLand& land, const std::string& text, std::string* error) {
    DealPool pool;
    const auto wrong = [](const std::string& why) { throw std::runtime_error(why); };
    const auto triple = [&](const Json& j) {
        if (!j.is_array() || j.size() != 3) wrong("a place needs three numbers: " + j.dump());
        return vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
    };
    const std::vector<RaidLand::Low> sites = land.sites();
    const auto siteOf = [&](const std::string& key) -> const SitePlan& {
        for (const SitePlan& p : sitePlans())
            if (p.key == key) return p;
        wrong("there is no site \"" + key + "\"");
        return sitePlans().front();
    };
    const auto nameAt = [&](const SitePlan& p) { return std::string(p.key) == "flats" ? std::string() : land.siteAt(p.at); };
    const auto boundsOf = [&](const std::string& name) {
        for (const RaidLand::Low& l : sites)
            if (l.name == name) return l.bounds;
        const RaidLand::Sea all = land.sea();
        return Zone{all.middle - 0.5f * all.size, all.middle + 0.5f * all.size};
    };
    const auto onGround = [&](vec3 p) { // on the open flats a height is not asked for
        p.y = land.height(p.x, p.z);
        return p;
    };
    // A place of that site: its own coordinates, or on the open flats the map's middle for zero and any height.
    const auto place = [&](const SitePlan& p, const Json& j) { return std::string(p.key) == "flats" ? onGround(triple(j) + p.at) : triple(j) + p.at; };
    // It keeps to the ground around its round, and to its site, as in FlatsLand::field().
    const auto homeOf = [&](RobotKind k, const Spot& at, const std::vector<vec3>& route, const std::string& site) {
        const Zone all = boundsOf(site), in{all.min + vec2(1.0f), all.max - vec2(1.0f)};
        if (k == RobotKind::Lark) {
            const vec2 middle(at.position.x, at.position.z), half = glm::clamp(glm::min(middle - in.min, in.max - middle), vec2(13.0f), vec2(30.0f));
            return Zone{middle - half, middle + half};
        }
        Zone round{vec2(1.0e9f), vec2(-1.0e9f)};
        for (const vec3& p : route) round = {glm::min(round.min, vec2(p.x, p.z)), glm::max(round.max, vec2(p.x, p.z))};
        return Zone{glm::max(in.min, round.min - vec2(18.0f)), glm::min(in.max, round.max + vec2(18.0f))};
    };
    const auto kindFrom = [&](const Json& j) {
        const std::string name = j.get<std::string>();
        const auto k = kindOf(name);
        if (!k) wrong("there is no machine \"" + name + "\"");
        return *k;
    };
    try {
        const Json j = Json::parse(text, nullptr, true, true);
        for (const auto& [name, w] : j.at("danger").items()) pool.danger[kindFrom(name)] = w.get<float>();
        if (const auto v = j.find("visitors"); v != j.end()) {
            pool.visitorsFrom = v->at("from").get<int>();
            for (const Json& group : v->at("one of each")) {
                std::vector<RobotKind>& kinds = pool.visitors.emplace_back();
                for (const Json& k : group)
                    if (!Automaton::is(kinds.emplace_back(kindFrom(k)))) wrong("a " + k.get<std::string>() + " is no visitor");
                if (kinds.empty()) wrong("a group of visitors is empty");
            }
        }
        std::vector<std::string> stays;
        for (const Json& s : j.value("stays", Json::array())) stays.push_back(s.get<std::string>());
        for (const Json& s : j.value("never busy", Json::array())) pool.neverBusy.push_back(nameAt(siteOf(s.get<std::string>())));
        for (const Json& s : j.at("shuffled")) pool.shuffled.push_back(s.get<std::string>());
        pool.hatches = j.value("hatches", pool.hatches);

        std::set<std::string> ids;
        for (const Post& p : land.field().posts) {
            pool.rounds.push_back({land.siteAt(p.at.position), p, holds(stays, p.id)});
            ids.insert(p.id);
        }
        for (const auto& [key, list] : j.at("rounds").items()) {
            const SitePlan& site = siteOf(key);
            for (const Json& e : list) {
                Round r;
                r.site = nameAt(site);
                r.post.id = e.at("id").get<std::string>();
                r.post.kind = kindFrom(e.at("kind"));
                if (!ids.insert(r.post.id).second) wrong("\"" + r.post.id + "\" is there twice");
                if (r.post.kind == RobotKind::Lark) r.post.at.position = triple(e.at("at")) + site.at;
                else
                    for (const Json& p : e.at("route")) r.post.route.push_back(place(site, p));
                if (!r.post.route.empty()) r.post.at.position = r.post.route.front();
                r.post.home = homeOf(r.post.kind, r.post.at, r.post.route, r.site);
                pool.rounds.push_back(std::move(r));
            }
        }
        pool.things = land.things();
        for (const auto& [key, list] : j.at("places").items())
            for (const Json& p : list) pool.places.push_back({nameAt(siteOf(key)), place(siteOf(key), p)});

        pool.exits = land.map().exits;
        for (const Json& e : j.at("ways out")) {
            const SitePlan& site = siteOf(e.at("site").get<std::string>());
            ExitPlace p;
            const std::string kind = e.at("kind").get<std::string>();
            if (kind != "Hatch" && kind != "Boat") wrong("only a hatch or a boat can be added, not a \"" + kind + "\"");
            p.kind = kind == "Hatch" ? ExitKind::Hatch : ExitKind::Boat;
            p.name = e.at("name").get<std::string>();
            p.at = place(site, e.at("at"));
            p.yaw = math::radians(e.value("yaw", 0.0f));
            p.board = p.kind == ExitKind::Boat ? onGround(p.at + vec3(4.6f, 0.0f, 0.0f)) : p.at;
            pool.exits.push_back(std::move(p));
        }
        const auto isExit = [&](const std::string& name) { return std::any_of(pool.exits.begin(), pool.exits.end(), [&](const ExitPlace& e) { return e.name == name; }); };
        for (const auto& [name, list] : j.at("keys").items()) {
            if (!isExit(name)) wrong("there is no way out \"" + name + "\"");
            for (const Json& p : list.at("at")) pool.keys[name].push_back(place(siteOf(list.at("site").get<std::string>()), p));
        }
        for (const Json& group : j.at("boats")) {
            std::vector<std::string> names;
            for (const Json& n : group) {
                if (!isExit(n.get<std::string>())) wrong("there is no way out \"" + n.get<std::string>() + "\"");
                names.push_back(n.get<std::string>());
            }
            pool.boats.push_back(std::move(names));
        }

        const auto wayFrom = [&](const Json& list) {
            std::vector<vec3> way;
            for (const Json& p : list) way.push_back(onGround(triple(p)));
            if (way.size() < 2) wrong("a way needs two places");
            return way;
        };
        for (const Json& e : j.at("roads")) {
            Road r{nameAt(siteOf(e.at("from").get<std::string>())), nameAt(siteOf(e.at("to").get<std::string>())), wayFrom(e.at("way")), {}};
            for (const Json& k : e.at("file")) {
                Post p;
                p.kind = kindFrom(k);
                p.id = "convoy " + std::to_string(r.file.size() + 1);
                r.file.push_back(std::move(p));
            }
            pool.roads.push_back(std::move(r));
        }
        for (const Json& e : j.at("falls")) pool.falls.push_back({e.at("near").get<std::string>().empty() ? "" : nameAt(siteOf(e["near"].get<std::string>())), onGround(triple(e.at("at"))), math::radians(e.value("yaw", 0.0f)), e.at("rope").get<float>()});
        for (const Json& e : j.at("flights")) pool.flights.push_back({nameAt(siteOf(e.at("to").get<std::string>())), wayFrom(e.at("way"))});
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return {};
    }
    return pool;
}

// --- Dealing ----------------------------------------------------------------------------------

namespace {
struct Dealer {
    const RaidLand& land;
    const DealPool& pool;
    const DealAsk& ask;
    RaidDeal d;
    std::vector<std::string> seen{}; // visitors

    // One bag for so many raids: each comes out once before any comes again, and never twice in a row.
    template <class T> T fromBag(const std::string& what, std::vector<T> all) const {
        const int n = static_cast<int>(all.size()), raid = std::max(ask.number - 1, 0), bag = raid / n;
        const auto fill = [&](int which) {
            std::vector<T> out = all;
            Dice dice(ask.game, what + "/" + std::to_string(which));
            shuffle(out, dice);
            return out;
        };
        std::vector<T> now = fill(bag);
        for (int b = 1; b <= bag; ++b) { // the one before may have been changed for the same reason
            std::vector<T> before = fill(b - 1);
            if (b > 1 && n > 1 && fill(b - 2).back() == before.front()) std::swap(before.front(), before[1]);
            if (b == bag && n > 1 && before.back() == now.front()) std::swap(now.front(), now[1]);
        }
        return now[static_cast<size_t>(raid % n)];
    }

    void crowds() {
        std::vector<std::string> can, all;
        for (const RaidLand::Low& s : land.sites()) {
            d.crowds[s.name] = Crowd::Usual;
            all.push_back(s.name);
            if (!holds(pool.neverBusy, s.name)) can.push_back(s.name);
        }
        if (ask.number <= 1 || can.empty()) return; // the first raid is a plain one
        const std::string busy = fromBag("busy", can);
        d.crowds[busy] = Crowd::Busy;
        std::erase(all, busy);
        Dice dice(ask.seed, "quiet");
        shuffle(all, dice);
        for (int i = 0; i < kQuietSites && i < static_cast<int>(all.size()); ++i) d.crowds[all[static_cast<size_t>(i)]] = Crowd::Quiet;
    }

    void machines() {
        struct Site {
            std::vector<const DealPool::Round*> maybe, taken;
            float usual = 0.0f, has = 0.0f, stays = 0.0f;
        };
        std::map<std::string, Site> sites;
        std::set<std::string> own;
        for (const Post& p : land.field().posts) own.insert(p.id);
        float usual = 0.0f;
        for (const DealPool::Round& r : pool.rounds) {
            Site& s = sites[r.site];
            const float w = pool.weight(r.post.kind);
            if (r.stays) s.taken.push_back(&r), s.stays += w;
            else {
                s.maybe.push_back(&r);
                if (own.count(r.post.id)) s.usual += w, usual += w;
            }
        }
        // What the busy one has more and the quiet ones less, the others make up for.
        float fixed = 0.0f, rest = 0.0f;
        const auto share = [&](const std::string& site) { return d.crowdAt(site) == Crowd::Busy ? kBusy : d.crowdAt(site) == Crowd::Quiet ? kQuiet : 0.0f; };
        for (const auto& [name, s] : sites) (share(name) > 0.0f ? fixed : rest) += s.usual * (share(name) > 0.0f ? share(name) : 1.0f);
        const float others = std::clamp(rest > 0.0f ? (usual - fixed) / rest : 1.0f, kLeast, kMost);

        const auto fits = [&](const Site& s, const DealPool::Round& r) {
            return r.post.route.empty() || r.post.kind == RobotKind::Picker || std::none_of(s.taken.begin(), s.taken.end(), [&](const DealPool::Round* o) {
                       if (own.count(o->post.id) && own.count(r.post.id)) return false; // whoever made the site has seen to it
                       return drives(o->post.kind) && o->post.kind != RobotKind::Picker && between(o->post.route, r.post.route) < kApart;
                   });
        };
        float all = 0.0f;
        for (auto& [name, s] : sites) {
            Dice dice(ask.seed, "machines/" + name);
            shuffle(s.maybe, dice);
            const float want = s.usual * (share(name) > 0.0f ? share(name) : others);
            for (auto r = s.maybe.begin(); r != s.maybe.end();) {
                const float w = pool.weight((*r)->post.kind);
                if (s.has + 0.5f * w > want || !fits(s, **r)) {
                    ++r;
                    continue;
                }
                s.has += w;
                s.taken.push_back(*r);
                r = s.maybe.erase(r);
            }
            all += s.has;
        }
        // Visitors: they count for what they are, so the others make room for them.
        std::map<const DealPool::Round*, RobotKind> visits;
        const auto away = [&](const Post& p) {
            const auto far = [&](const vec3& at) { return glm::length(at - land.start().position) > kVisitorFromYou; };
            return far(p.at.position) && std::all_of(p.route.begin(), p.route.end(), far);
        };
        if (ask.number >= pool.visitorsFrom)
            for (size_t g = 0; g < pool.visitors.size(); ++g) {
                const RobotKind who = fromBag("visitor " + std::to_string(g), pool.visitors[g]);
                std::vector<const DealPool::Round*> posts;
                for (const auto& [name, s] : sites)
                    for (const DealPool::Round* r : s.taken)
                        if (!r->stays && !visits.count(r) && suits(who, r->post.kind) && away(r->post)) posts.push_back(r);
                if (posts.empty()) continue;
                Dice dice(ask.seed, "visitor " + std::to_string(g));
                const DealPool::Round* post = oneOf(posts, dice);
                visits[post] = who;
                all += pool.weight(who) - pool.weight(post->post.kind);
                seen.push_back(robotName(who));
            }
        // The sum of it all is about the same in every raid. What is over or missing is taken from the usual sites.
        Dice dice(ask.seed, "machines");
        for (int tries = 0; tries < 60 && std::abs(all - usual) > kOff * usual; ++tries) {
            std::vector<Site*> from;
            for (auto& [name, s] : sites)
                if (d.crowdAt(name) == Crowd::Usual) from.push_back(&s);
            if (from.empty()) break;
            Site& s = *oneOf(from, dice);
            if (all > usual) {
                if (s.taken.size() < 3) continue;
                const size_t i = static_cast<size_t>(dice.between(0, static_cast<int>(s.taken.size()) - 1));
                if (s.taken[i]->stays || visits.count(s.taken[i]) || pool.weight(s.taken[i]->post.kind) > 2.0f * (all - usual)) continue;
                all -= pool.weight(s.taken[i]->post.kind);
                s.maybe.push_back(s.taken[i]);
                s.taken.erase(s.taken.begin() + static_cast<ptrdiff_t>(i));
            } else {
                if (s.maybe.empty()) continue;
                const size_t i = static_cast<size_t>(dice.between(0, static_cast<int>(s.maybe.size()) - 1));
                if (!fits(s, *s.maybe[i]) || pool.weight(s.maybe[i]->post.kind) > 2.0f * (usual - all)) continue;
                all += pool.weight(s.maybe[i]->post.kind);
                s.taken.push_back(s.maybe[i]);
                s.maybe.erase(s.maybe.begin() + static_cast<ptrdiff_t>(i));
            }
        }
        for (auto& [name, s] : sites) {
            std::sort(s.taken.begin(), s.taken.end(), [](const auto* a, const auto* b) { return a->post.id < b->post.id; });
            for (const DealPool::Round* r : s.taken) {
                Post p = r->post;
                if (const auto v = visits.find(r); v != visits.end()) p.kind = v->second;
                if (p.route.size() > 1 && !r->stays) { // the same round from another corner, or the other way round
                    Dice turn(ask.seed, "round/" + p.id);
                    if (turn.between(0, 1) == 1) std::reverse(p.route.begin(), p.route.end());
                    std::rotate(p.route.begin(), p.route.begin() + turn.between(0, static_cast<int>(p.route.size()) - 1), p.route.end());
                    for (size_t k = 0; k < p.route.size() && glm::length(p.route.front() - land.start().position) < kFromYou; ++k) std::rotate(p.route.begin(), p.route.begin() + 1, p.route.end());
                    p.at = {p.route.front(), yawTo(p.route[1] - p.route[0])};
                }
                d.posts.push_back(std::move(p));
            }
        }
    }

    void waysOut() {
        Dice dice(ask.seed, "ways out");
        std::set<std::string> gone; // that are not there today
        for (const auto& group : pool.boats) {
            const std::string& stays = oneOf(group, dice);
            for (const std::string& name : group)
                if (name != stays) gone.insert(name);
        }
        std::vector<std::string> hatches, skips;
        for (const ExitPlace& e : pool.exits) {
            if (e.kind == ExitKind::Hatch) hatches.push_back(e.name);
            if (e.kind == ExitKind::Skip) skips.push_back(e.name);
        }
        shuffle(hatches, dice);
        for (size_t i = static_cast<size_t>(std::max(pool.hatches, 0)); i < hatches.size(); ++i) gone.insert(hatches[i]);
        const bool shuts = dice.share() < kShut && ask.number > 1 && skips.size() > 1;
        const std::string shut = skips.empty() ? "" : oneOf(skips, dice);
        for (const ExitPlace& e : pool.exits) {
            if (gone.count(e.name)) continue;
            d.exits.push_back(e);
            d.exits.back().shut = shuts && e.name == shut;
        }
    }

    void things() {
        std::map<std::string, std::vector<vec3>> free;
        for (const DealPool::Spot3& p : pool.places) free[p.site].push_back(p.at);
        std::vector<RaidThing> move;
        for (const RaidThing& t : pool.things) {
            if (t.item == kHatchKey && !pool.keys.empty()) continue;
            if (holds(pool.shuffled, t.item)) {
                move.push_back(t);
                free[land.siteAt(t.at)].push_back(t.at);
            } else d.things.push_back(t);
        }
        for (auto& [site, places] : free) {
            Dice dice(ask.seed, "things/" + site);
            shuffle(places, dice);
        }
        for (RaidThing& t : move) {
            std::vector<vec3>& places = free[land.siteAt(t.at)];
            t.at = places.back();
            places.pop_back();
            d.things.push_back(std::move(t));
        }
        for (const ExitPlace& e : d.exits)
            if (const auto key = pool.keys.find(e.name); e.kind == ExitKind::Hatch && key != pool.keys.end() && !key->second.empty()) {
                Dice dice(ask.seed, "key/" + e.name);
                d.things.push_back({kHatchKey, 1, oneOf(key->second, dice)});
            }
    }

    void happen() {
        const double k = ask.length / kFair;
        Dice dice(ask.seed, "happenings");
        std::vector<HapKind> what;
        const bool first = ask.number <= 1;
        const HapKind main = fromBag<HapKind>("happens", {HapKind::Convoy, HapKind::Load, HapKind::Flight, HapKind::TestCar});
        what.push_back(first ? HapKind::Load : main);
        if (!first) {
            if (dice.share() < 0.7f) {
                // Not what the day is like anyway.
                const WeatherKind day = weatherOf(static_cast<u32>(ask.number));
                const bool squall = dice.share() < 0.55f;
                what.push_back(day == WeatherKind::Squall ? HapKind::FogBank : day == WeatherKind::SeaMist || squall ? HapKind::Squall : HapKind::FogBank);
            }
            std::vector<HapKind> more{HapKind::Convoy, HapKind::Load, HapKind::Flight, HapKind::TestCar};
            std::erase(more, main);
            if (dice.share() < (what.size() < 2 ? 1.0f : 0.5f)) what.push_back(oneOf(more, dice));
        }
        std::vector<double> begins;
        for (const HapKind kind : what) {
            // Between which seconds it can begin: a convoy needs dry roads, a skip only runs at low water.
            double lo = kFirst + 60.0, hi = kLast;
            if (kind == HapKind::Convoy) lo = 260.0, hi = 560.0;
            if (kind == HapKind::TestCar) lo = 300.0, hi = 1050.0;
            if (kind == HapKind::Load) lo = 220.0, hi = 760.0;
            if (kind == HapKind::Flight) lo = 300.0;
            double at = -1.0;
            for (int tries = 0; tries < 24 && at < 0.0; ++tries) {
                const double t = std::round(lo + (hi - lo) * static_cast<double>(dice.share()));
                if (std::all_of(begins.begin(), begins.end(), [&](double o) { return std::abs(o - t) >= kGap; })) at = t;
            }
            if (at < 0.0) continue; // no room for it
            Happening h;
            h.kind = kind;
            double lasts = 0.0;
            switch (kind) {
            case HapKind::Squall: lasts = dice.between(110, 170); break;
            case HapKind::FogBank: lasts = dice.between(100, 150); break;
            case HapKind::TestCar: {
                std::vector<std::string> run;
                for (const ExitPlace& e : d.exits)
                    if (e.kind == ExitKind::Skip && !e.shut) run.push_back(e.name);
                if (run.empty()) continue;
                h.site = oneOf(run, dice);
                lasts = 45.0;
                break;
            }
            case HapKind::Load: {
                if (pool.falls.empty()) continue;
                const DealPool::Fall& f = oneOf(pool.falls, dice);
                h.site = f.near;
                h.way = {f.at, vec3(f.at.x, f.rope, f.at.z)};
                h.yaw = f.yaw;
                lasts = 180.0;
                break;
            }
            case HapKind::Convoy: {
                if (pool.roads.empty()) continue;
                const DealPool::Road& r = oneOf(pool.roads, dice);
                h.site = r.from, h.goal = r.to, h.way = r.way, h.file = r.file;
                if (dice.between(0, 1) == 1) std::reverse(h.way.begin(), h.way.end()), std::swap(h.site, h.goal);
                vec3 ahead;
                for (size_t i = 0; i < h.file.size(); ++i) { // one behind the other, the last at the beginning of the way
                    const vec3 p = alongWay(h.way, 11.0f * static_cast<float>(h.file.size() - 1 - i), &ahead);
                    h.file[i].at = {p, yawTo(ahead)};
                    h.file[i].home = {vec2(p.x, p.z) - vec2(24.0f), vec2(p.x, p.z) + vec2(24.0f)};
                    h.file[i].route = {p, p + ahead};
                }
                lasts = static_cast<double>(wayLength(h.way) / 1.9f + 25.0f);
                break;
            }
            case HapKind::Flight: {
                if (pool.flights.empty()) continue;
                const DealPool::Flight& f = oneOf(pool.flights, dice);
                h.goal = f.to, h.way = f.way;
                vec3 ahead;
                const vec3 at0 = alongWay(h.way, 0.0f, &ahead);
                for (int i = 0; i < 3; ++i) {
                    Post p;
                    p.id = "flight " + std::to_string(i + 1);
                    p.kind = RobotKind::Lark;
                    const vec3 at1 = at0 + glm::cross(ahead, math::kUp) * (20.0f * static_cast<float>(i - 1));
                    p.at = {at1 + vec3(0.0f, 11.0f, 0.0f), yawTo(ahead)};
                    p.home = {vec2(at1.x, at1.z) - vec2(40.0f), vec2(at1.x, at1.z) + vec2(40.0f)};
                    h.file.push_back(std::move(p));
                }
                lasts = static_cast<double>(wayLength(h.way) / 6.0f + 15.0f);
                break;
            }
            }
            begins.push_back(at);
            // The clock of a raid is stretched on another tide; how long a thing takes is not.
            h.from = std::round(at * k);
            h.told = std::max(h.from - kNotice, 5.0);
            h.to = h.from + lasts;
            d.happenings.push_back(std::move(h));
        }
        std::sort(d.happenings.begin(), d.happenings.end(), [](const Happening& a, const Happening& b) { return a.from < b.from; });
    }

    void word() {
        std::vector<std::string> busy, quiet, shut, hatches;
        for (const auto& [site, c] : d.crowds) {
            if (c == Crowd::Busy) busy.push_back(site);
            if (c == Crowd::Quiet) quiet.push_back(site);
        }
        for (const ExitPlace& e : d.exits) {
            if (e.shut) shut.push_back(e.name);
            if (e.kind == ExitKind::Hatch) hatches.push_back(e.name);
        }
        if (!busy.empty()) d.word.push_back(listed(busy) + ": more machines than usual, and more to find");
        if (!quiet.empty()) d.word.push_back("Quiet: " + listed(quiet));
        if (!seen.empty()) d.word.push_back("Seen out there: " + listed(seen));
        if (!shut.empty()) d.word.push_back(listed(shut) + " is out of order");
        if (!hatches.empty()) d.word.push_back("Hatches that open: " + listed(hatches));
    }
};
} // namespace

RaidDeal dealRaid(const RaidLand& land, const DealPool& pool, const DealAsk& ask) {
    Dealer dealer{land, pool, ask, {}};
    dealer.d.seed = ask.seed;
    dealer.d.ground = land.key();
    dealer.crowds();
    dealer.machines();
    dealer.waysOut();
    dealer.things();
    dealer.happen();
    dealer.word();
    return std::move(dealer.d);
}

// --- The ground of that raid ------------------------------------------------------------------

namespace {
class DealtLand : public RaidLand {
public:
    DealtLand(LandRef land, RaidDeal deal) : m_land(std::move(land)), m_deal(std::move(deal)) {}
    const char* key() const override { return m_land->key(); }
    const char* about() const override { return m_land->about(); }
    Spot start() const override { return m_land->start(); }
    RaidMap map() const override {
        RaidMap m = m_land->map();
        m.exits = m_deal.exits;
        return m;
    }
    Field field() const override {
        Field f = m_land->field();
        f.posts = m_deal.posts;
        return f;
    }
    std::vector<Loot::Site> lootSites() const override {
        std::vector<Loot::Site> all = m_land->lootSites();
        for (Loot::Site& s : all) {
            const Crowd c = m_deal.crowdAt(m_land->siteAt(s.origin));
            if (c == Crowd::Usual) continue;
            s.more = c == Crowd::Busy ? kBusyCases : kQuietCases;
            if (c == Crowd::Busy)
                for (Loot::Site::Place& p : s.places)
                    if (p.supply) p.tier = std::min(p.tier + 1, 4);
        }
        return all;
    }
    std::vector<RaidThing> things() const override { return m_deal.things; }
    float height(float x, float z) const override { return m_land->height(x, z); }
    std::string siteAt(const vec3& p) const override { return m_land->siteAt(p); }
    std::vector<Low> sites() const override { return m_land->sites(); }
    std::optional<vec3> middle(const std::string& site) const override { return m_land->middle(site); }
    Sea sea() const override { return m_land->sea(); }
    std::string chart() const override { return m_land->chart(); }
    bool ownObstacles() const override { return m_land->ownObstacles(); }

private:
    LandRef m_land;
    RaidDeal m_deal;
};
} // namespace

LandRef dealtLand(LandRef land, const RaidDeal& deal) { return std::make_shared<DealtLand>(std::move(land), deal); }

} // namespace wl
