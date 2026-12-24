#include "Containers.h"
#include "Items.h" // Dice
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>

namespace wl {

namespace {

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

// A word that nobody reads is a typing mistake.
void only(const Json& j, const std::string& where, std::initializer_list<const char*> words) {
    if (!j.is_object()) wrong(where + " is not in { }");
    for (const auto& [key, value] : j.items())
        if (std::none_of(words.begin(), words.end(), [&](const char* w) { return key == w; })) wrong(where + " has \"" + key + "\", which means nothing here");
}

vec3 triple(const Json& j, const std::string& where) {
    if (!j.is_array() || j.size() != 3) wrong(where + " needs three numbers");
    vec3 v;
    for (int i = 0; i < 3; ++i) {
        if (!j[static_cast<size_t>(i)].is_number()) wrong(where + " needs three numbers");
        v[i] = j[static_cast<size_t>(i)].get<float>();
    }
    if (glm::any(glm::greaterThan(glm::abs(v), vec3(10.0f)))) wrong(where + " is more than 10 m");
    return v;
}
vec3 direction(const Json& j, const std::string& where) {
    const vec3 v = triple(j, where);
    if (glm::length(v) < 0.01f) wrong(where + " points nowhere");
    return glm::normalize(v);
}
// "when": a share of the opening time.
void span(const Json& j, const std::string& where, float& from, float& to) {
    if (!j.contains("when")) return;
    const Json& w = j["when"];
    if (!w.is_array() || w.size() != 2) wrong(where + ": \"when\" needs two numbers");
    from = w[0].get<float>();
    to = w[1].get<float>();
    if (from < 0.0f || to > 1.0f || from >= to) wrong(where + ": \"when\" goes from a smaller to a larger number, between 0 and 1");
}
// "on": the number of a part, or its name. "body" or none: the body.
int carrier(const Json& j, const std::string& where, const std::vector<Opening::Part>& parts) {
    const auto on = j.find("on");
    if (on == j.end()) return -1;
    if (on->is_string()) {
        const std::string name = on->get<std::string>();
        if (name == "body") return -1;
        const auto p = std::find_if(parts.begin(), parts.end(), [&](const Opening::Part& x) { return x.node == name; });
        if (p == parts.end()) wrong(where + " is on \"" + name + "\", and no part before it is called that");
        return static_cast<int>(p - parts.begin());
    }
    const int n = on->get<int>();
    if (n < -1 || n >= static_cast<int>(parts.size())) wrong(where + " is on part " + std::to_string(n) + ", which is not there before it");
    return n;
}

Opening::Part readPart(const Json& j, const std::string& kind, const std::vector<Opening::Part>& before) {
    Opening::Part p;
    if (!j.is_object() || !j.contains("node")) wrong(kind + " has a part without a \"node\"");
    p.node = j["node"].get<std::string>();
    const std::string where = kind + ", \"" + p.node + "\"";
    only(j, where, {"node", "on", "hinge", "axis", "degrees", "slide", "when", "also", "falls"});
    if (p.node.empty() || p.node == "body" || p.node == "lamp" || p.node.starts_with("seal") || p.node.find('.') != std::string::npos) wrong(where + " is no name for a part");
    if (std::any_of(before.begin(), before.end(), [&](const Opening::Part& o) { return o.node == p.node; })) wrong(where + " is there twice");
    p.on = carrier(j, where, before);
    if (j.contains("hinge")) p.hinge = triple(j["hinge"], where + ": \"hinge\"");
    if (j.contains("axis")) p.axis = direction(j["axis"], where + ": \"axis\"");
    if (j.contains("slide")) p.slide = triple(j["slide"], where + ": \"slide\"");
    p.angle = math::radians(j.value("degrees", 0.0f));
    if (std::abs(p.angle) > math::kPi) wrong(where + " turns by more than 180 degrees");
    if (p.angle != 0.0f && (!j.contains("hinge") || !j.contains("axis"))) wrong(where + " turns, so it needs a \"hinge\" and an \"axis\"");
    if (p.angle == 0.0f && p.slide == vec3(0.0f)) wrong(where + " doesn't move: it needs \"degrees\" or a \"slide\"");
    span(j, where, p.from, p.to);
    if (j.contains("also")) {
        only(j["also"], where + ": \"also\"", {"slide", "when"});
        p.also = triple(j["also"].at("slide"), where + ": \"slide\"");
        span(j["also"], where, p.alsoFrom, p.alsoTo);
    }
    if (j.contains("falls")) {
        const Json& f = j["falls"];
        only(f, where + ": \"falls\"", {"from", "slide", "degrees"});
        p.falls = f.value("from", 0.0f);
        if (p.falls <= 0.0f || p.falls >= 1.0f) wrong(where + ": \"falls\" needs a \"from\" between 0 and 1");
        if (f.contains("slide")) p.fall = triple(f["slide"], where + ": \"falls\", \"slide\"");
        p.tips = math::radians(f.value("degrees", 0.0f));
    }
    return p;
}

Opening::Grip readGrip(const Json& j, const std::string& where, const std::vector<Opening::Part>& parts) {
    only(j, where, {"at", "along", "off", "on", "hand", "when"});
    Opening::Grip g;
    g.at = triple(j.at("at"), where + ": \"at\"");
    if (j.contains("along")) g.along = direction(j["along"], where + ": \"along\"");
    if (j.contains("off")) g.off = direction(j["off"], where + ": \"off\"");
    g.on = carrier(j, where, parts);
    g.hand = j.value("hand", -1);
    if (g.hand < -1 || g.hand > 1) wrong(where + ": \"hand\" is 0 for the left, 1 for the right, or left out");
    span(j, where, g.from, g.to);
    return g;
}

Opening readOpening(const Json& j, const std::string& kind) {
    only(j, kind + ": \"opening\"", {"parts", "grips", "inside", "inside half", "more", "rim", "stand", "low"});
    Opening o;
    for (const Json& p : j.at("parts")) o.parts.push_back(readPart(p, kind, o.parts));
    if (o.parts.empty()) wrong(kind + " has no part that moves");
    for (const Json& g : j.at("grips")) o.grips.push_back(readGrip(g, kind + ", grip " + std::to_string(o.grips.size()), o.parts));
    if (o.grips.empty()) wrong(kind + " has no grip");
    o.inside = triple(j.at("inside"), kind + ": \"inside\"");
    o.insideHalf = triple(j.at("inside half"), kind + ": \"inside half\"");
    if (glm::any(glm::lessThanEqual(o.insideHalf, vec3(0.0f)))) wrong(kind + ": \"inside half\" has to be more than 0");
    if (j.contains("more"))
        for (const Json& m : j["more"]) {
            only(m, kind + ": \"more\"", {"inside", "inside half"});
            o.more.push_back({triple(m.at("inside"), kind + ": \"more\""), triple(m.at("inside half"), kind + ": \"more\"")});
            if (glm::any(glm::lessThanEqual(o.more.back().half, vec3(0.0f)))) wrong(kind + ": \"more\" has to have a size");
        }
    o.rim = triple(j.at("rim"), kind + ": \"rim\"");
    o.stand = j.value("stand", o.stand);
    if (o.stand <= 0.0f || o.stand > 3.0f) wrong(kind + ": \"stand\" lies between 0 and 3 m");
    o.low = j.value("low", o.low);
    if (o.low < -1 || o.low > 1) wrong(kind + ": \"low\" is 1, 0 or left out");
    return o;
}

Container readKind(const std::string& id, const Json& j) {
    only(j, id, {"name", "size", "mount", "round", "stacks", "sound", "lamp", "opening"});
    Container c;
    c.id = id;
    c.name = j.at("name").get<std::string>();
    if (c.name.empty()) wrong(id + " has no name");
    c.size = triple(j.at("size"), id + ": \"size\"");
    if (glm::any(glm::lessThanEqual(c.size, vec3(0.0f)))) wrong(id + ": \"size\" has to be more than 0");
    c.mount = j.value("mount", 0.0f);
    if (c.mount < 0.0f || c.mount > 3.0f) wrong(id + ": \"mount\" lies between 0 and 3 m");
    c.round = j.value("round", false);
    c.lamp = j.value("lamp", false);
    const Json& stacks = j.at("stacks");
    if (!stacks.is_array() || stacks.size() != 2) wrong(id + ": \"stacks\" needs the fewest and the most");
    c.stacksMin = stacks[0].get<int>();
    c.stacksMax = stacks[1].get<int>();
    if (c.stacksMin < 1 || c.stacksMax < c.stacksMin || c.stacksMax > 6) wrong(id + ": \"stacks\" goes from the fewest to the most, between 1 and 6");
    c.sound = j.at("sound").get<std::string>();
    if (c.sound.empty()) wrong(id + " has no \"sound\"");
    c.opening = readOpening(j.at("opening"), id);
    return c;
}

constexpr float kEdge = 0.08f; // m: what you aim at stays this far inside its edge

vec3 onFront(const Container& c, const vec3& p) {
    const vec3 h = c.half();
    const float x = std::max(h.x - kEdge, 0.0f), y = std::max(h.y - kEdge, 0.0f), mid = c.middle().y;
    return {math::clamp(p.x, -x, x), math::clamp(p.y, mid - y, mid + y), -h.z};
}

float smooth(float from, float to, float x) {
    const float s = math::saturate((x - from) / (to - from));
    return s * s * (3.0f - 2.0f * s);
}

} // namespace

bool Container::fromFront() const {
    return std::any_of(opening.parts.begin(), opening.parts.end(), [](const Opening::Part& p) { return !p.fastening() && ((p.angle != 0.0f && std::abs(p.axis.y) > 0.7f) || (p.angle == 0.0f && p.slide.z < 0.0f)); });
}

vec3 Container::nearest(const vec3& p) const { return onFront(*this, p); }

vec3 Container::aim(const vec3& eye, const vec3& way) const {
    const float ahead = -half().z - eye.z;
    // Beside or away from the front there is nothing it would hit: the nearest point then.
    if (std::abs(way.z) < 0.01f || ahead / way.z < 0.0f) return onFront(*this, eye);
    return onFront(*this, eye + way * (ahead / way.z));
}

const Container* findContainer(const std::vector<Container>& all, const std::string& id) {
    const auto it = std::find_if(all.begin(), all.end(), [&](const Container& c) { return c.id == id; });
    return it == all.end() ? nullptr : &*it;
}

bool parseContainers(const std::string& text, std::vector<Container>& out, std::string* error) {
    try {
        std::vector<Container> read;
        const Json j = Json::parse(text, nullptr, true, true); // comments allowed
        if (!j.is_object() || j.empty()) wrong("there are no containers");
        for (const auto& [id, kind] : j.items()) read.push_back(readKind(id, kind));
        out = std::move(read);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/containers.json: ") + e.what();
        return false;
    }
}

bool loadContainers(std::vector<Container>& out, std::string* error) {
    const auto text = assets::readText("data/containers.json");
    if (text) return parseContainers(*text, out, error);
    if (error) *error = "data/containers.json is missing";
    return false;
}

float tagGlint(const vec3& tag, const vec3& eye, const vec3& way) {
    const vec3 d = tag - eye;
    const float far = glm::length(d);
    if (far <= kTagFrom || far >= kTagTo) return 0.0f;
    const float straight = smooth(std::cos(math::radians(32.0f)), std::cos(math::radians(3.0f)), glm::dot(d / far, way));
    return kTagGlint * smooth(kTagFrom, 4.0f, far) * (1.0f - smooth(9.0f, kTagTo, far)) * (0.3f + 0.7f * straight);
}

// --- What is seen lying in one ------------------------------------------------------------------

namespace {
// How much of two upright boxes' footprints is on top of each other, in square metres.
float overlap(const Lying& a, const Lying& b) {
    if (std::abs(a.floor - b.floor) > 0.001f) return 0.0f; // on another shelf
    constexpr float kTouch = 0.005f;
    const float x = std::min(a.at.x + a.half.x, b.at.x + b.half.x) - std::max(a.at.x - a.half.x, b.at.x - b.half.x);
    const float z = std::min(a.at.z + a.half.z, b.at.z + b.half.z) - std::max(a.at.z - a.half.z, b.at.z - b.half.z);
    return x > kTouch && z > kTouch ? x * z : 0.0f;
}
// The height it comes to lie at, and how much of it is held up there.
std::pair<float, float> support(const Lying& l, const std::vector<Lying>& there, size_t count, float floor) {
    float y = floor;
    for (size_t i = 0; i < count; ++i)
        if (overlap(l, there[i]) > 0.0f) y = std::max(y, there[i].at.y + there[i].half.y);
    if (y <= floor) return {floor, 1.0f};
    float held = 0.0f;
    for (size_t i = 0; i < count; ++i)
        if (there[i].at.y + there[i].half.y > y - 0.01f) held += overlap(l, there[i]);
    return {y, math::saturate(held / (4.0f * l.half.x * l.half.z))};
}
vec3 boxRound(const quat& turn, const vec3& half) {
    const mat3 m = glm::mat3_cast(turn);
    return glm::abs(m[0]) * half.x + glm::abs(m[1]) * half.y + glm::abs(m[2]) * half.z;
}

struct Way { // how a thing can be put down
    quat turn;
    float cost;
    bool leans;
};
std::array<Way, 3> waysDown(const vec3& h) {
    // Tall on a small foot, it would fall over: that costs, unless it can lean on the back.
    const auto unsteady = [](float up, float a, float b) { return std::max(up / std::max(std::min(a, b), 0.001f) - 1.8f, 0.0f); };
    const float own = unsteady(h.y, h.x, h.z), side = unsteady(h.x, h.y, h.z), end = unsteady(h.z, h.x, h.y);
    const quat q(1, 0, 0, 0);
    return {{{q, 0.5f * std::min(own, 2.0f), own > 1.0f},
             {glm::angleAxis(0.5f * math::kPi, math::kForward), 0.12f + 0.5f * std::min(side, 2.0f), side > 1.0f},
             {glm::angleAxis(0.5f * math::kPi, math::kRight), 0.15f + 0.5f * std::min(end, 2.0f), end > 1.0f}}};
}
} // namespace

Lying layInside(const vec3& middle, const vec3& half, const vec3& thing, const std::vector<Lying>& there, u64 chance) {
    constexpr float kStep = 0.02f;
    Dice dice(chance);
    const vec3 lo = middle - half, hi = middle + half;
    const vec2 wish(math::lerp(lo.x, hi.x, 0.15f + 0.7f * dice.share()), math::lerp(lo.z, hi.z, 0.15f + 0.7f * dice.share()));
    const float skew = math::radians(13.0f) * (2.0f * dice.share() - 1.0f);
    const auto ways = waysDown(thing);
    Lying best;
    best.floor = lo.y;
    // Beside the others, smaller if it must be: a tower would fall over. Only on the last round it goes on top of them.
    for (const float scale : {1.0f, 0.85f, 0.7f, 0.58f, 0.48f, 0.4f, 0.32f, 0.25f}) {
        const bool last = scale == 0.25f;
        float least = 1.0e9f;
        for (const Way& w : ways)
            for (const float quarter : {0.0f, 0.5f * math::kPi}) {
                Lying l;
                l.floor = lo.y;
                l.scale = scale;
                l.turn = glm::angleAxis(quarter + (w.leans ? 0.25f * skew : skew), math::kUp) * w.turn;
                if (w.leans) l.turn = glm::angleAxis(math::radians(7.0f), math::kRight) * l.turn; // its top to the back
                l.half = boxRound(l.turn, thing * scale);
                const vec3 room = half - l.half;
                if (room.x < 0.0f || room.y < 0.0f || room.z < 0.0f) continue;
                const int nx = static_cast<int>(2.0f * room.x / kStep) + 1, nz = static_cast<int>(2.0f * room.z / kStep) + 1;
                for (int iz = 0; iz <= nz; ++iz)
                    for (int ix = 0; ix <= nx; ++ix) {
                        l.at = {middle.x - room.x + 2.0f * room.x * static_cast<float>(ix) / static_cast<float>(nx), 0.0f, middle.z - room.z + 2.0f * room.z * static_cast<float>(iz) / static_cast<float>(nz)};
                        const auto [y, held] = support(l, there, there.size(), lo.y);
                        if (!last && (y > lo.y || 2.0f * l.half.y > hi.y - lo.y + 0.001f)) continue;
                        const float cost = w.cost + 1.5f * (y - lo.y) / (2.0f * half.y) + 1.2f * (1.0f - held) + 0.25f * glm::length(vec2(l.at.x, l.at.z) - wish) / (half.x + half.z)
                                         + (w.leans ? 2.0f * (hi.z - l.half.z - l.at.z) / half.z : 0.0f);
                        if (cost >= least) continue;
                        least = cost;
                        best = l;
                        best.at.y = y + l.half.y;
                    }
            }
        if (least < 1.0e8f) return best;
    }
    // Bigger than four times the box: that small then.
    best.scale = std::min({half.x / thing.x, half.y / thing.y, half.z / thing.z}) * 0.95f;
    best.half = thing * best.scale;
    best.at = {middle.x, lo.y + best.half.y, middle.z};
    return best;
}

Lying layIn(const Opening& o, const vec3& thing, const std::vector<Lying>& there, u64 chance) {
    Lying best = layInside(o.inside, o.insideHalf, thing, there, chance);
    for (const Opening::Room& m : o.more) {
        if (best.scale >= 0.99f) break;
        const Lying l = layInside(m.middle, m.half, thing, there, chance);
        if (l.scale > best.scale) best = l;
    }
    return best;
}

void settle(std::vector<Lying>& things) {
    for (size_t i = 0; i < things.size(); ++i) things[i].at.y = support(things[i], things, i, things[i].floor).first + things[i].half.y;
}

} // namespace wl
