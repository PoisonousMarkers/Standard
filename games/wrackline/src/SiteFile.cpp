#include "SiteFile.h"
#include "TideGround.h"
#include <algorithm>
#include <stdexcept>

namespace wl {

namespace {

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

vec3 triple(const Json& j) {
    if (!j.is_array() || j.size() != 3) wrong("a place needs three numbers");
    const vec3 v{j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
    if (glm::any(glm::greaterThan(glm::abs(v), vec3(2000.0f)))) wrong("a place is off the map");
    return v;
}
float yawOf(const Json& j) { return math::radians(j.value("yaw", 0.0f)); }

SiteFile::Solid solidFrom(const std::string& kind) {
    using S = SiteFile::Solid;
    for (const auto& [name, s] : {std::pair<const char*, S>{"ground", S::Ground}, {"concrete", S::Concrete}, {"roof", S::Roof}, {"walk", S::Walk}, {"hull", S::Hull}, {"small", S::Small}, {"ramp", S::Ramp}, {"thin", S::Thin}})
        if (kind == name) return s;
    wrong("there is no kind \"" + kind + "\"");
}
RobotKind robotFrom(const std::string& kind) {
    for (const auto& [name, k] : {std::pair<const char*, RobotKind>{"Drover", RobotKind::Drover}, {"Picker", RobotKind::Picker}, {"Lark", RobotKind::Lark}, {"Locker", RobotKind::Locker}, {"Bulwark", RobotKind::Bulwark}, {"Gantry", RobotKind::Gantry}, {"Skua", RobotKind::Skua}, {"Rookery", RobotKind::Rookery}, {"Lurcher", RobotKind::Lurcher}, {"Mantlet", RobotKind::Mantlet}, {"Bailiff", RobotKind::Bailiff}, {"Heron", RobotKind::Heron}, {"Gannet", RobotKind::Gannet}, {"Urchin", RobotKind::Urchin}, {"Conger", RobotKind::Conger}})
        if (kind == name) return k;
    wrong("there is no machine \"" + kind + "\"");
}
ExitKind exitFrom(const std::string& kind) {
    for (const auto& [name, k] : {std::pair<const char*, ExitKind>{"Gate", ExitKind::Gate}, {"Skip", ExitKind::Skip}, {"Boat", ExitKind::Boat}, {"Bell buoy", ExitKind::Boat}, {"Hatch", ExitKind::Hatch}, {"Breach", ExitKind::Breach}, {"Hoist", ExitKind::Hoist}})
        if (kind == name) return k;
    wrong("there is no way out \"" + kind + "\"");
}

} // namespace

const std::vector<SitePlan>& sitePlans(bool uplands) {
    static const std::vector<SitePlan> hills{
        {"rolling-mill", "cable_halls", {-105, 4, -60}}, {"field-lab", "pumphouse", {105, 4, -60}},
        {"sawmill", "keelyard", {-130, 4, 95}}, {"nursery", "ponds", {130, 4, 95}},
        {"lookout", "causeway", {0, 4, -155}}, {"uplands", "", {0, 0, 0}}};
    if (uplands) return hills;
    static const std::vector<SitePlan> all{{"causeway", "causeway", mapPoint(450, 75, 5)},    {"marigold", "lightship", mapPoint(690, 215, 3)},
                                           {"pumphouse", "pumphouse", mapPoint(215, 290, 0)}, {"ponds", "ponds", mapPoint(520, 385, -2)},
                                           {"cable-halls", "cable_halls", mapPoint(280, 520, -4)}, {"keelyard", "keelyard", mapPoint(660, 590, -6)},
                                           {"outfall", "outfall", mapPoint(430, 775, -8)},    {"flats", "", mapPoint(450, 450, 0)}};
    return all;
}

std::optional<float> SiteFile::ground(float x, float z) const {
    if (!ownGround || !groundBounds.contains({x, 0.0f, z})) return {};
    std::optional<float> best;
    for (const Box& b : solids)
        if (b.kind == Solid::Ground && x >= b.lo.x && x <= b.hi.x && z >= b.lo.z && z <= b.hi.z) best = std::max(best.value_or(b.hi.y), b.hi.y);
    // A trench ramp covers the trench bottom. Raised catwalks and collapsed roofs are not ground.
    if (!best || *best >= at.y) return best;
    for (const Ramp& r : ramps) {
        if (std::max(r.from, r.to) > at.y) continue;
        const int along = r.alongX ? 0 : 2, across = 2 - along;
        const vec3 p{x, 0.0f, z};
        // The next strip owns the far side seam. Both ends of the slope belong to the ramp.
        if (p[across] < r.lo[across] || p[across] >= r.hi[across] || p[along] < r.lo[along] || p[along] > r.hi[along]) continue;
        const float t = (p[along] - r.lo[along]) / (r.hi[along] - r.lo[along]);
        *best = std::max(*best, math::lerp(r.from, r.to, t));
    }
    return best;
}

const SiteFile::Room* SiteFile::roomAt(const vec3& p) const {
    for (const Room& r : rooms)
        if (glm::all(glm::greaterThanEqual(p, r.lo)) && glm::all(glm::lessThanEqual(p, r.hi))) return &r;
    return nullptr;
}

std::optional<SiteFile> readSite(const SitePlan& plan, const std::string& text, const std::vector<Container>& kinds, std::string* error, std::vector<std::string>* complaints) {
    SiteFile s;
    s.key = plan.key;
    s.at = plan.at;
    const vec3 o = plan.at;
    const auto place = [&](const Json& j) { return triple(j) + o; };
    try {
        const Json j = Json::parse(text, nullptr, true, true);
        s.name = j.at("name").get<std::string>();
        // The plan's heights are the map's: a file that thinks otherwise was made for another map.
        if (const float ground = j.at("ground").get<float>(); std::abs(ground - o.y) > 0.01f) wrong("its ground is not at the plan's height");
        const Json& b = j.at("bounds");
        if (!b.is_array() || b.size() != 4) wrong("\"bounds\" needs x0, x1, z0, z1");
        s.bounds = {{b[0].get<float>() + o.x, b[2].get<float>() + o.z}, {b[1].get<float>() + o.x, b[3].get<float>() + o.z}};
        if (s.bounds.min.x >= s.bounds.max.x || s.bounds.min.y >= s.bounds.max.y) wrong("\"bounds\" are the wrong way round");
        s.ownGround = j.value("own_ground", false);
        s.groundBounds = s.bounds;
        s.holdsPlaces = j.value("holds_places", false);
        if (!j.at("solids").is_array()) wrong("\"solids\" is not a list");

        const auto each = [&](const char* list, const std::function<void(const Json&)>& take) {
            const auto found = j.find(list);
            if (found == j.end() || found->is_null()) return;
            if (!found->is_array()) wrong("\"" + std::string(list) + "\" is not a list");
            size_t i = 0;
            for (const Json& e : *found) {
                try {
                    take(e);
                } catch (const std::exception& x) {
                    if (complaints) complaints->push_back(std::string(list) + "[" + std::to_string(i) + "] left out: " + x.what());
                }
                ++i;
            }
        };
        const auto corners = [&](const Json& e, vec3& lo, vec3& hi) {
            lo = place(e.at("lo")), hi = place(e.at("hi"));
            if (lo.x >= hi.x || lo.y >= hi.y || lo.z >= hi.z) wrong("\"lo\" is not below \"hi\"");
        };
        each("solids", [&](const Json& e) {
            SiteFile::Box b2;
            b2.kind = solidFrom(e.at("kind").get<std::string>());
            corners(e, b2.lo, b2.hi);
            if (b2.kind == SiteFile::Solid::Ground) {
                s.groundBounds.min = glm::min(s.groundBounds.min, vec2(b2.lo.x, b2.lo.z));
                s.groundBounds.max = glm::max(s.groundBounds.max, vec2(b2.hi.x, b2.hi.z));
            }
            s.solids.push_back(b2);
        });
        each("ramps", [&](const Json& e) {
            SiteFile::Ramp r;
            corners(e, r.lo, r.hi);
            const std::string axis = e.at("axis").get<std::string>();
            if (axis != "x" && axis != "z") wrong("\"axis\" is x or z");
            r.alongX = axis == "x";
            r.from = e.at("from").get<float>() + o.y;
            r.to = e.at("to").get<float>() + o.y;
            if (std::min(r.from, r.to) < r.lo.y) wrong("its top is below its underside");
            s.ramps.push_back(r);
        });
        each("turned", [&](const Json& e) {
            SiteFile::Turned t;
            t.kind = solidFrom(e.at("kind").get<std::string>());
            t.at = place(e.at("at"));
            t.size = triple(e.at("size"));
            if (glm::any(glm::lessThanEqual(t.size, vec3(0.0f)))) wrong("it has no size");
            t.yaw = yawOf(e);
            s.turned.push_back(t);
        });
        each("models", [&](const Json& e) { s.models.push_back(e.get<std::string>()); });
        each("props", [&](const Json& e) { s.props.push_back({e.at("model").get<std::string>(), {place(e.at("at")), yawOf(e)}}); });
        each("lamps", [&](const Json& e) {
            SiteFile::Lamp l;
            l.at = place(e.at("at"));
            if (e.contains("color")) l.color = triple(e["color"]);
            l.intensity = std::max(e.value("intensity", l.intensity), 0.0f);
            l.radius = math::clamp(e.value("radius", l.radius), 0.5f, 60.0f);
            l.down = e.value("down", false);
            s.lamps.push_back(l);
        });
        each("rooms", [&](const Json& e) {
            SiteFile::Room r;
            r.name = e.value("name", std::string());
            r.mood = e.value("mood", std::string("dark"));
            corners(e, r.lo, r.hi);
            s.rooms.push_back(std::move(r));
        });
        each("posts", [&](const Json& e) {
            SiteFile::Machine m;
            m.id = e.at("id").get<std::string>();
            m.kind = robotFrom(e.at("kind").get<std::string>());
            m.at = {place(e.at("at")), yawOf(e)};
            if (e.contains("route"))
                for (const Json& p : e["route"]) m.route.push_back(place(p));
            if (m.route.empty() && m.kind != RobotKind::Lark) m.route.push_back(m.at.position);
            // A saved raid knows them by these.
            if (std::any_of(s.machines.begin(), s.machines.end(), [&](const SiteFile::Machine& o2) { return o2.id == m.id; })) wrong("\"" + m.id + "\" is there twice");
            s.machines.push_back(std::move(m));
        });
        each("loot", [&](const Json& e) {
            const std::string piece = e.at("piece").get<std::string>();
            const Container* kind = findContainer(kinds, piece);
            if (!kind) wrong("there is no \"" + piece + "\" in containers.json");
            s.loot.push_back({piece, e.value("label", std::string()), {place(e.at("at")), yawOf(e)}, std::clamp(e.value("tier", 1), 1, 4), e.value("supply", false), kind->size, kind->mount});
        });
        each("things", [&](const Json& e) { s.things.push_back({e.at("item").get<std::string>(), std::max(e.value("count", 1), 1), place(e.at("at"))}); });
        each("exits", [&](const Json& e) {
            ExitPlace p;
            p.kind = exitFrom(e.at("kind").get<std::string>());
            p.name = e.at("name").get<std::string>();
            p.at = place(e.at("at"));
            p.board = e.contains("board") ? place(e["board"]) : p.at;
            p.yaw = yawOf(e);
            if (e.contains("winch")) p.winch = place(e["winch"]);
            if (p.kind == ExitKind::Gate) { // under the arch, which is 4 m wide inside and 1 m deep
                p.half = {2.0f, 1.0f};
                if (std::abs(std::sin(p.yaw)) > 0.7f) std::swap(p.half.x, p.half.y);
            }
            s.exits.push_back(std::move(p));
        });
        each("shots", [&](const Json& e) {
            s.shots.push_back({e.at("name").get<std::string>(), place(e.at("eye")), place(e.at("look")), math::clamp(e.value("fov", 60.0f), 5.0f, 120.0f), std::max(e.value("minute", 8.0f), 0.0f)});
        });
        if (j.contains("start") && j["start"].is_object()) s.start = Spot{place(j["start"].at("at")), yawOf(j["start"])};
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return {};
    }
    return s;
}

std::vector<SiteFile> loadSites(bool uplands) {
    std::vector<SiteFile> all;
    std::vector<std::string> ids;
    std::vector<Container> kinds;
    if (std::string error; !loadContainers(kinds, &error)) SD_ERROR("{}: the Flats have nothing to search", error);
    for (const SitePlan& plan : sitePlans(uplands)) {
        const std::string file = "sites/" + std::string(plan.key) + ".json";
        const std::optional<std::string> text = assets::readText(file);
        if (!text) {
            SD_WARN("{} is not there: the Flats go without it", file);
            continue;
        }
        std::string error;
        std::vector<std::string> complaints;
        std::optional<SiteFile> s = readSite(plan, *text, kinds, &error, &complaints);
        if (!s) SD_WARN("{} can't be used: {}", file, error);
        for (const std::string& c : complaints) SD_WARN("{}: {}", file, c);
        if (!s) continue;
        std::erase_if(s->machines, [&](const SiteFile::Machine& m) {
            const bool twice = std::find(ids.begin(), ids.end(), m.id) != ids.end();
            if (twice) SD_WARN("{}: another site has a machine \"{}\" too, this one is left out", file, m.id);
            else ids.push_back(m.id);
            return twice;
        });
        all.push_back(std::move(*s));
    }
    return all;
}

} // namespace wl
