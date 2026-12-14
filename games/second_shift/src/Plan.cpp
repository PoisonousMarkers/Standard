#include "Plan.h"
#include <algorithm>
#include <cstdio>
#include <deque>
#include <sstream>

using namespace sd;

namespace shift {

const std::vector<RoomDef>& rooms() {
    static const std::vector<RoomDef> list = {
        {"dormitory", "Dormitory", 0, 0, "wall_plank", 0x2E3240, 0x22221F, false},
        {"lamp", "Lamp Room", 1, 0, "wall_plaster", 0x3A342A, 0x2A2620, false},
        {"study", "Study", 2, 0, "wall_plaster", 0x34302C, 0x26221E, false},
        {"kitchen", "Kitchen", 0, 1, "wall_plank", 0x34362E, 0x26231F, false},
        {"passage", "Passage", 1, 1, "wall_plank", 0x3B342C, 0x2B2622, false},
        {"parlour", "Parlour", 2, 1, "wall_plaster", 0x3A2E2E, 0x2A2220, false},
        {"pantry", "Pantry", 0, 2, "wall_plank", 0x2E3036, 0x22221F, false},
        {"hall", "Hall", 1, 2, "wall_plank", 0x3B342C, 0x2B2622, false},
        {"cloakroom", "Cloakroom", 2, 2, "wall_plank", 0x30343A, 0x24221F, false},
        {"porch", "Porch", 1, 3, "", 0x3A3630, 0x2A2B2E, true},
    };
    return list;
}

const RoomDef* findRoom(const std::string& id) {
    for (const RoomDef& r : rooms())
        if (id == r.id) return &r;
    return nullptr;
}

vec3 roomCenter(const RoomDef& r) {
    return {static_cast<float>(r.col - 1) * kCell, 0.0f, static_cast<float>(r.row - 2) * kCell};
}

std::string roomAt(vec3 p) {
    for (const RoomDef& r : rooms()) {
        vec3 c = roomCenter(r);
        float h = kCell * 0.5f;
        float zMax = r.outdoor ? 60.0f : c.z + h; // the porch runs out along the causeway
        float xh = r.outdoor ? 40.0f : h;
        if (p.x >= c.x - xh && p.x < c.x + xh && p.z >= c.z - h && p.z < zMax) return r.id;
    }
    return {};
}

const std::vector<EdgeDef>& edges() {
    static const std::vector<EdgeDef> list = [] {
        std::vector<EdgeDef> out;
        auto at = [](int c, int r) -> const RoomDef* {
            for (const RoomDef& d : rooms())
                if (d.col == c && d.row == r && !d.outdoor) return &d;
            return nullptr;
        };
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                const RoomDef* a = at(c, r);
                if (const RoomDef* e = at(c + 1, r)) {
                    vec3 m = roomCenter(*a) + vec3(kCell * 0.5f, 0, 0);
                    out.push_back({std::string(a->id) + "-" + e->id, a->id, e->id, m, false});
                }
                if (const RoomDef* s = at(c, r + 1)) {
                    vec3 m = roomCenter(*a) + vec3(0, 0, kCell * 0.5f);
                    out.push_back({std::string(a->id) + "-" + s->id, a->id, s->id, m, true});
                }
            }
        const RoomDef* hall = findRoom("hall");
        out.push_back({kFrontDoor, "hall", "porch", roomCenter(*hall) + vec3(0, 0, kCell * 0.5f), true});
        return out;
    }();
    return list;
}

const EdgeDef* findEdge(const std::string& id) {
    for (const EdgeDef& e : edges())
        if (e.id == id) return &e;
    return nullptr;
}

const EdgeDef* edgeBetween(const std::string& a, const std::string& b) {
    for (const EdgeDef& e : edges())
        if ((e.a == a && e.b == b) || (e.a == b && e.b == a)) return &e;
    return nullptr;
}

const std::vector<std::string>& spotNames() {
    static const std::vector<std::string> names = {"nw", "n", "ne", "w", "c", "e", "sw", "s", "se"};
    return names;
}

bool validSpot(const std::string& spot) {
    const auto& n = spotNames();
    return std::find(n.begin(), n.end(), spot) != n.end();
}

vec3 spotPos(const std::string& room, const std::string& spot) {
    const RoomDef* r = findRoom(room);
    if (!r) return vec3(0.0f);
    vec3 c = roomCenter(*r);
    float x = 0.0f, z = 0.0f;
    if (spot.find('w') != std::string::npos) x = -2.0f;
    if (spot.find('e') != std::string::npos) x = 2.0f;
    if (spot.find('n') != std::string::npos) z = -2.0f;
    if (spot.find('s') != std::string::npos) z = 2.0f;
    return c + vec3(x, 0.0f, z);
}

const std::vector<PropKind>& propKinds() {
    static const std::vector<PropKind> list = {
        {"chair", "chair", {0.5f, 1.07f, 0.5f}, true, "A hard chair. Someone sat here long enough to wear it pale."},
        {"chair_clean", "chair_clean", {0.5f, 1.07f, 0.5f}, true, "Scrubbed. Nobody scrubs a chair unless something was on it."},
        {"table", "table", {1.8f, 0.76f, 0.9f}, true, "Scored with knife marks. Tallies, mostly."},
        {"bed", "bed", {1.9f, 0.82f, 0.8f}, true, "Made tight. The blanket is warm."},
        {"mattress", "mattress", {1.84f, 0.12f, 0.74f}, false, "A mattress on the boards. It still holds a shape."},
        {"desk", "desk", {1.6f, 0.8f, 0.7f}, true, "A keeper's desk. The ledger has been taken away."},
        {"clock", "clock", {0.52f, 1.87f, 0.3f}, true, "It ticks. The hands don't move."},
        {"stove", "stove", {1.22f, 1.5f, 0.8f}, true, "Banked low. It has never been allowed to go out."},
        {"cask", "cask_black", {0.46f, 0.57f, 0.46f}, true, "Black oil. Not for the Lamp."},
        {"drum", "drum_pale", {0.7f, 1.0f, 0.75f}, true, "Pale oil, sealed. Somebody's name is chalked on the lid."},
        {"lectern", "lectern", {0.5f, 1.1f, 0.4f}, true, "A lectern with nothing on it."},
        {"pot", "pot", {0.58f, 0.42f, 0.48f}, false, "It is not soup."},
        {"lantern", "lantern", {0.15f, 0.25f, 0.15f}, false, "Cold. The wick has been trimmed very short."},
        {"bell", "bell", {0.25f, 0.43f, 0.5f}, false, "A hand bell. The clapper is wrapped in cloth."},
        {"oil_can", "oil_can", {0.16f, 0.28f, 0.26f}, false, "The oil can. Full."},
    };
    return list;
}

const PropKind* findKind(const std::string& id) {
    for (const PropKind& k : propKinds())
        if (id == k.id) return &k;
    return nullptr;
}

Prop* Plan::findProp(const std::string& id) {
    for (Prop& p : props)
        if (p.id == id) return &p;
    return nullptr;
}
const Prop* Plan::findProp(const std::string& id) const { return const_cast<Plan*>(this)->findProp(id); }
Note* Plan::findNote(const std::string& id) {
    for (Note& n : notes)
        if (n.id == id) return &n;
    return nullptr;
}
Mood Plan::mood(const std::string& room) const {
    auto it = moods.find(room);
    if (it != moods.end()) return it->second;
    Mood m;
    if (room == "lamp") m.color = vec3(1.0f, 0.85f, 0.5f);
    if (room == "porch") m.color = vec3(1.0f, 0.77f, 0.48f);
    return m;
}

Plan Plan::afterLamp() const {
    Plan p = *this;
    for (const std::string& e : late.seal) p.openDoors.erase(e);
    for (const std::string& e : late.open) p.openDoors.insert(e);
    if (late.moveKeeper) {
        p.keeper.present = true;
        p.keeper.room = late.keeperRoom;
        p.keeper.spot = late.keeperSpot;
    }
    p.late = {};
    return p;
}

// ----- JSON ------------------------------------------------------------------------

std::string hexColor(vec3 c) {
    char buf[8];
    auto b = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", b(c.r), b(c.g), b(c.b));
    return buf;
}

bool parseHexColor(const std::string& s, vec3& out) {
    std::string h = s;
    if (!h.empty() && h[0] == '#') h = h.substr(1);
    if (h.size() != 6 || h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    unsigned v = static_cast<unsigned>(std::stoul(h, nullptr, 16));
    out = color::hex(v);
    return true;
}

void toJson(const Plan& p, Json& out) {
    out = Json::object();
    out["visit"] = p.visit;
    out["open_doors"] = Json(std::vector<std::string>(p.openDoors.begin(), p.openDoors.end()));
    Json props = Json::array();
    for (const Prop& pr : p.props) {
        Json j{{"id", pr.id}, {"kind", pr.kind}, {"room", pr.room}, {"spot", pr.spot}, {"yaw", pr.yaw}};
        if (!pr.look.empty()) j["look"] = pr.look;
        props.push_back(j);
    }
    out["props"] = props;
    Json moods = Json::object();
    for (const auto& [room, m] : p.moods)
        moods[room] = Json{{"color", hexColor(m.color)}, {"intensity", m.intensity}, {"flicker", m.flicker}};
    out["moods"] = moods;
    Json notes = Json::array();
    for (const Note& n : p.notes) notes.push_back(Json{{"id", n.id}, {"room", n.room}, {"spot", n.spot}, {"lines", n.lines}});
    out["notes"] = notes;
    out["keeper"] = Json{{"present", p.keeper.present}, {"room", p.keeper.room}, {"spot", p.keeper.spot},
                         {"facing", p.keeper.facing}, {"lines", p.keeper.lines}};
    if (!p.lampLook.empty()) out["lamp_look"] = p.lampLook;
    Json late{{"seal", p.late.seal}, {"open", p.late.open}};
    if (p.late.moveKeeper) late["keeper"] = Json{{"room", p.late.keeperRoom}, {"spot", p.late.keeperSpot}};
    out["after_lamp"] = late;
}

bool fromJson(const Json& in, Plan& out, std::string* error) {
    try {
        Plan p;
        p.visit = in.value("visit", 1);
        for (const auto& e : in.at("open_doors")) p.openDoors.insert(e.get<std::string>());
        for (const auto& j : in.at("props")) {
            Prop pr;
            pr.id = j.at("id").get<std::string>();
            pr.kind = j.at("kind").get<std::string>();
            pr.room = j.at("room").get<std::string>();
            pr.spot = j.at("spot").get<std::string>();
            pr.yaw = j.value("yaw", 0.0f);
            pr.look = j.value("look", std::string());
            p.props.push_back(pr);
        }
        if (in.contains("moods"))
            for (const auto& [room, j] : in.at("moods").items()) {
                Mood m;
                parseHexColor(j.value("color", std::string("#FFC785")), m.color);
                m.intensity = j.value("intensity", 1.0f);
                m.flicker = j.value("flicker", 0.08f);
                p.moods[room] = m;
            }
        if (in.contains("notes"))
            for (const auto& j : in.at("notes"))
                p.notes.push_back({j.at("id").get<std::string>(), j.at("room").get<std::string>(), j.at("spot").get<std::string>(),
                                   j.at("lines").get<std::vector<std::string>>()});
        const Json& k = in.at("keeper");
        p.keeper.present = k.value("present", true);
        p.keeper.room = k.value("room", std::string("passage"));
        p.keeper.spot = k.value("spot", std::string("ne"));
        p.keeper.facing = k.value("facing", std::string("center"));
        p.keeper.lines = k.value("lines", std::vector<std::string>{});
        p.lampLook = in.value("lamp_look", std::string());
        if (in.contains("after_lamp")) {
            const Json& l = in.at("after_lamp");
            p.late.seal = l.value("seal", std::vector<std::string>{});
            p.late.open = l.value("open", std::vector<std::string>{});
            if (l.contains("keeper")) {
                p.late.moveKeeper = true;
                p.late.keeperRoom = l["keeper"].value("room", std::string());
                p.late.keeperSpot = l["keeper"].value("spot", std::string());
            }
        }
        out = std::move(p);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

// ----- the first night -----------------------------------------------------------------

Plan basePlan() {
    Plan p;
    p.visit = 1;
    p.openDoors = {kFrontDoor, "passage-hall", "lamp-passage", "kitchen-passage", "dormitory-kitchen", "hall-cloakroom"};
    p.props = {
        // hall
        {"hall_clock", "clock", "hall", "nw", 90.0f, ""},
        {"hall_chair", "chair", "hall", "sw", 45.0f, ""},
        {"hall_lectern", "lectern", "hall", "ne", -90.0f, ""},
        // passage
        {"passage_desk", "desk", "passage", "e", -90.0f, ""},
        {"passage_lantern", "lantern", "passage", "sw", 0.0f, ""},
        // kitchen
        {"kitchen_stove", "stove", "kitchen", "w", -90.0f, ""},
        {"kitchen_table", "table", "kitchen", "c", 0.0f, ""},
        {"kitchen_chair", "chair", "kitchen", "sw", 150.0f, ""},
        {"kitchen_pot", "pot", "kitchen", "nw", 0.0f, ""},
        {"oil_can", "oil_can", "kitchen", "se", 30.0f, ""},
        // dormitory
        {"dorm_bed_1", "bed", "dormitory", "nw", 0.0f, ""},
        {"dorm_bed_2", "bed", "dormitory", "w", 0.0f, ""},
        {"dorm_mattress", "mattress", "dormitory", "ne", 0.0f, ""},
        {"dorm_chair", "chair", "dormitory", "se", -90.0f, ""},
        // lamp room (the Lamp itself stands at its centre; see the Builder)
        {"lamp_drum", "drum", "lamp", "nw", 20.0f, ""},
        {"lamp_cask", "cask", "lamp", "ne", 0.0f, ""},
        // cloakroom
        {"cloak_bell", "bell", "cloakroom", "c", 0.0f, ""},
        {"cloak_chair", "chair", "cloakroom", "ne", 200.0f, ""},
        // pantry, study and parlour: shut away on the first night
        {"pantry_cask_1", "cask", "pantry", "nw", 0.0f, ""},
        {"pantry_cask_2", "cask", "pantry", "w", 0.0f, ""},
        {"pantry_drum", "drum", "pantry", "sw", 0.0f, ""},
        {"study_desk", "desk", "study", "n", 0.0f, ""},
        {"study_lectern", "lectern", "study", "c", 180.0f, ""},
        {"study_chair", "chair_clean", "study", "ne", 210.0f, ""},
        {"parlour_table", "table", "parlour", "c", 90.0f, ""},
        {"parlour_chair_1", "chair", "parlour", "sw", 45.0f, ""},
        {"parlour_chair_2", "chair", "parlour", "se", -45.0f, ""},
        {"parlour_chair_3", "chair", "parlour", "ne", 0.0f, ""},
    };
    p.keeper.present = true;
    p.keeper.room = "passage";
    p.keeper.spot = "ne";
    p.keeper.facing = "center";
    p.keeper.lines = {"You're the relief. Good.", "The Lamp's straight through. Oil's in the kitchen, by the door.",
                      "Fill it, then go home. Don't stay."};
    return p;
}

// ----- queries ---------------------------------------------------------------------------

std::set<std::string> reachable(const Plan& plan, const std::string& from) {
    std::set<std::string> seen{from};
    std::deque<std::string> queue{from};
    while (!queue.empty()) {
        std::string cur = queue.front();
        queue.pop_front();
        for (const EdgeDef& e : edges()) {
            if (!plan.doorOpen(e.id)) continue;
            const std::string* next = e.a == cur ? &e.b : e.b == cur ? &e.a : nullptr;
            if (next && seen.insert(*next).second) queue.push_back(*next);
        }
    }
    return seen;
}

std::string describe(const Plan& plan) {
    std::ostringstream s;
    s << "Visit " << plan.visit << ".\nOpen doors:";
    for (const std::string& d : plan.openDoors) s << " " << d;
    s << "\nSealed doorways:";
    for (const EdgeDef& e : edges())
        if (!plan.doorOpen(e.id)) s << " " << e.id;
    std::set<std::string> reach = reachable(plan);
    s << "\nRooms the player can reach:";
    for (const RoomDef& r : rooms())
        if (reach.count(r.id)) s << " " << r.id;
    s << "\nShut-away rooms:";
    for (const RoomDef& r : rooms())
        if (!reach.count(r.id)) s << " " << r.id;
    s << "\nProps:\n";
    for (const Prop& p : plan.props) {
        s << "  " << p.id << " (" << p.kind << ") in " << p.room << " at " << p.spot;
        if (!p.look.empty()) s << ", look: \"" << p.look << "\"";
        s << "\n";
    }
    s << "The Lamp stands at the centre of the lamp room";
    if (!plan.lampLook.empty()) s << ", look: \"" << plan.lampLook << "\"";
    s << ".\nKeeper: ";
    if (plan.keeper.present) {
        s << "in " << plan.keeper.room << " at " << plan.keeper.spot << ", facing " << plan.keeper.facing << ", says:";
        for (const std::string& l : plan.keeper.lines) s << " \"" << l << "\"";
    } else {
        s << "absent";
    }
    s << "\nRoom moods (rooms not listed are lit plainly):\n";
    for (const auto& [room, m] : plan.moods)
        s << "  " << room << ": " << hexColor(m.color) << " intensity " << m.intensity << " flicker " << m.flicker << "\n";
    s << "Notes:\n";
    for (const Note& n : plan.notes) {
        s << "  " << n.id << " in " << n.room << " at " << n.spot << ":";
        for (const std::string& l : n.lines) s << " \"" << l << "\"";
        s << "\n";
    }
    return s.str();
}

} // namespace shift
