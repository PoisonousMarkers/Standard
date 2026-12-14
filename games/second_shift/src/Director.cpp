#include "Director.h"
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace sd;

namespace shift {

namespace {

constexpr int kMaxEdits = 12;
constexpr int kMaxDoorEditsPerPhase = 3;
constexpr int kMaxNotes = 6;
constexpr size_t kMaxProps = 40;

std::string roomName(const std::string& id) {
    const RoomDef* r = findRoom(id);
    return r ? r->name : id;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The game's font is ASCII. Typographic punctuation becomes ASCII; anything else is refused.
bool cleanText(std::string& s, size_t maxLen, std::string& why) {
    static const std::pair<const char*, const char*> kMap[] = {
        {"\xE2\x80\x98", "'"}, {"\xE2\x80\x99", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""},
        {"\xE2\x80\x94", "-"}, {"\xE2\x80\x93", "-"}, {"\xE2\x80\xA6", "..."}, {"\xC2\xA0", " "},
    };
    for (auto [from, to] : kMap)
        for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p)) s.replace(p, std::strlen(from), to);
    for (unsigned char c : s)
        if (c < 32 || c > 126) {
            why = "text has characters the game cannot draw";
            return false;
        }
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    s = a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    if (s.empty()) {
        why = "empty text";
        return false;
    }
    if (s.size() > maxLen) {
        why = "text longer than " + std::to_string(maxLen) + " characters";
        return false;
    }
    std::string l = lower(s);
    if (l.find("http") != std::string::npos || l.find("www.") != std::string::npos) {
        why = "no links in the house";
        return false;
    }
    return true;
}

bool cleanLines(std::vector<std::string>& lines, size_t maxLines, size_t maxLen, std::string& why) {
    if (lines.empty() || lines.size() > maxLines) {
        why = "needs 1 to " + std::to_string(maxLines) + " lines";
        return false;
    }
    for (std::string& l : lines)
        if (!cleanText(l, maxLen, why)) return false;
    return true;
}

bool indoor(const std::string& room) {
    const RoomDef* r = findRoom(room);
    return r && !r->outdoor;
}

// What already stands on a spot (props, the Lamp, the keeper now or later). "" if free.
std::string occupant(const Plan& p, const std::string& room, const std::string& spot, const std::string& ignoreProp = {},
                     bool ignoreKeeper = false) {
    if (room == "lamp" && spot == "c") return "the Lamp";
    for (const Prop& pr : p.props)
        if (pr.id != ignoreProp && pr.room == room && pr.spot == spot) return pr.id;
    if (!ignoreKeeper) {
        if (p.keeper.present && p.keeper.room == room && p.keeper.spot == spot) return "the keeper";
        if (p.late.moveKeeper && p.late.keeperRoom == room && p.late.keeperSpot == spot) return "the keeper (after the Lamp)";
    }
    return {};
}

int doorEdits(const Plan& before, const Plan& after) {
    int n = 0;
    for (const EdgeDef& e : edges())
        if (before.doorOpen(e.id) != after.doorOpen(e.id)) ++n;
    return n;
}

// Shortest chain of doors between two rooms (empty if none or the same room).
std::vector<std::string> doorPath(const Plan& plan, const std::string& from, const std::string& to) {
    std::map<std::string, std::pair<std::string, std::string>> prev; // room -> (previous room, edge)
    std::deque<std::string> q{from};
    prev[from] = {"", ""};
    while (!q.empty()) {
        std::string cur = q.front();
        q.pop_front();
        if (cur == to) break;
        for (const EdgeDef& e : edges()) {
            if (!plan.doorOpen(e.id)) continue;
            const std::string* n = e.a == cur ? &e.b : e.b == cur ? &e.a : nullptr;
            if (n && !prev.count(*n)) {
                prev[*n] = {cur, e.id};
                q.push_back(*n);
            }
        }
    }
    std::vector<std::string> out;
    if (!prev.count(to)) return out;
    for (std::string r = to; r != from; r = prev[r].first) out.push_back(prev[r].second);
    std::reverse(out.begin(), out.end());
    return out;
}

} // namespace

// ----- edits -----------------------------------------------------------------------------

const std::vector<std::string>& opNames() {
    static const std::vector<std::string> ops = {"seal_door", "open_door",  "move_prop",    "add_prop",      "remove_prop", "set_look",
                                                 "set_mood",  "move_keeper", "keeper_lines", "keeper_absent", "add_note",    "remove_note"};
    return ops;
}

std::string opHelp() {
    return R"(Edit operations (fields not listed for an op are ignored; send "" / [] / 0 for them):
- seal_door: target = doorway id. phase "arrival" seals it before the visit; "after_lamp" seals it behind the player the moment the Lamp is fed. The front door (hall-porch) can never be sealed.
- open_door: target = doorway id. Opens a doorway, which can reveal a shut-away room. phase as above.
- move_prop: target = prop id, room, spot, value = yaw in degrees (0 faces north).
- add_prop: text = prop kind, room, spot, value = yaw, target = a new unique id (optional). Kinds: chair, chair_clean, table, bed, mattress, desk, clock, stove, cask, drum, lectern, pot, lantern, bell.
- remove_prop: target = prop id (never oil_can).
- set_look: target = prop id or "lamp", text = the line shown when the player clicks it (max 120 characters).
- set_mood: room, color = "#RRGGBB" for its light, value = intensity 0.15 to 2.0 (1 is normal), flicker = 0 to 0.6.
- move_keeper: room, spot, facing = center | door | wall. phase "after_lamp" moves him while the player is at the Lamp.
- keeper_lines: lines = 1 to 4 lines he says when spoken to (max 140 characters each). Also brings him back if absent.
- keeper_absent: he is not in the house this visit.
- add_note: room, spot, lines = 1 to 6 lines (max 60 characters each). Lies on the floor or on whatever stands there.
- remove_note: target = note id.
Spots are nw n ne w c e sw s se (2 m apart, c is the room's centre). Two props never share a spot; the keeper never stands on a prop; the Lamp fills the lamp room's c.
Text must be plain ASCII.)";
}

void toJson(const Edit& e, Json& out) {
    out = Json{{"op", e.op}, {"target", e.target}, {"room", e.room}, {"spot", e.spot}, {"text", e.text}, {"lines", e.lines},
               {"color", e.color}, {"value", e.value}, {"flicker", e.flicker}, {"facing", e.facing}, {"phase", e.phase}, {"why", e.why}};
}

bool fromJson(const Json& in, Edit& e) {
    if (!in.is_object()) return false;
    auto str = [&](const char* k) { return in.contains(k) && in[k].is_string() ? in[k].get<std::string>() : std::string(); };
    auto num = [&](const char* k) { return in.contains(k) && in[k].is_number() ? in[k].get<float>() : 0.0f; };
    e.op = str("op");
    e.target = str("target");
    e.room = str("room");
    e.spot = str("spot");
    e.text = str("text");
    e.color = str("color");
    e.facing = str("facing");
    e.phase = str("phase").empty() ? "arrival" : str("phase");
    e.why = str("why");
    e.value = num("value");
    e.flicker = num("flicker");
    e.lines.clear();
    if (in.contains("lines") && in["lines"].is_array())
        for (const Json& l : in["lines"])
            if (l.is_string()) e.lines.push_back(l.get<std::string>());
    return !e.op.empty();
}

std::string describe(const Edit& e) {
    std::ostringstream s;
    s << e.op;
    if (!e.target.empty()) s << " " << e.target;
    if (!e.room.empty()) s << " -> " << e.room << (e.spot.empty() ? "" : "/" + e.spot);
    if (!e.text.empty()) s << " \"" << e.text << "\"";
    if (!e.color.empty()) s << " " << e.color;
    if (e.op == "set_mood") s << " x" << e.value << " flicker " << e.flicker;
    if (!e.facing.empty()) s << " facing " << e.facing;
    for (const std::string& l : e.lines) s << " | " << l;
    if (e.phase == "after_lamp") s << " (after the Lamp)";
    return s.str();
}

std::string checkInvariants(const Plan& plan) {
    if (!plan.doorOpen(kFrontDoor)) return "the front door must stay open";
    std::set<std::string> reach = reachable(plan);
    if (!reach.count("lamp")) return "the Lamp cannot be reached from the porch";
    const Prop* can = plan.findProp("oil_can");
    if (!can) return "the oil can is gone";
    if (!reach.count(can->room)) return "the oil can (in the " + roomName(can->room) + ") cannot be reached";
    Plan late = plan.afterLamp();
    if (!reachable(late, "lamp").count("porch")) return "once the Lamp is fed there is no way back out";
    return {};
}

bool applyEdit(Plan& plan, const Edit& in, std::string& reason) {
    Edit e = in;
    Plan p = plan;
    const bool late = e.phase == "after_lamp";
    if (e.phase != "arrival" && !late) return reason = "phase must be arrival or after_lamp", false;
    auto needRoomSpot = [&]() -> bool {
        if (!indoor(e.room)) return reason = "unknown or outdoor room '" + e.room + "'", false;
        if (!validSpot(e.spot)) return reason = "unknown spot '" + e.spot + "'", false;
        return true;
    };

    if (e.op == "seal_door" || e.op == "open_door") {
        const EdgeDef* d = findEdge(e.target);
        if (!d) return reason = "unknown doorway '" + e.target + "'", false;
        bool open = e.op == "open_door";
        if (!open && e.target == kFrontDoor) return reason = "the front door can never be sealed", false;
        if (late) {
            auto& list = open ? p.late.open : p.late.seal;
            if (std::find(list.begin(), list.end(), e.target) != list.end()) return reason = "already planned", false;
            bool nowOpen = p.afterLamp().doorOpen(e.target);
            if (nowOpen == open) return reason = std::string("it is already ") + (open ? "open" : "sealed") + " then", false;
            list.push_back(e.target);
            if (doorEdits(plan.afterLamp(), p.afterLamp()) > kMaxDoorEditsPerPhase) return reason = "too many door changes after the Lamp", false;
        } else {
            if (p.doorOpen(e.target) == open) return reason = std::string("it is already ") + (open ? "open" : "sealed"), false;
            if (open) p.openDoors.insert(e.target);
            else p.openDoors.erase(e.target);
        }
    } else if (e.op == "move_prop" || e.op == "add_prop") {
        if (!needRoomSpot()) return false;
        Prop pr;
        if (e.op == "move_prop") {
            Prop* existing = p.findProp(e.target);
            if (!existing) return reason = "unknown prop '" + e.target + "'", false;
            pr = *existing;
        } else {
            const PropKind* k = findKind(e.text);
            if (!k || e.text == "oil_can") return reason = "unknown prop kind '" + e.text + "'", false;
            if (p.props.size() >= kMaxProps) return reason = "the house is full", false;
            pr.kind = e.text;
            pr.id = e.target.empty() ? "added_" + e.text + "_" + std::to_string(p.props.size()) : e.target;
            if (p.findProp(pr.id) || p.findNote(pr.id) || pr.id == kLampId || pr.id == kKeeperId)
                return reason = "the id '" + pr.id + "' is taken", false;
        }
        std::string who = occupant(p, e.room, e.spot, pr.id);
        if (!who.empty()) return reason = e.room + "/" + e.spot + " is taken by " + who, false;
        pr.room = e.room;
        pr.spot = e.spot;
        pr.yaw = std::fmod(e.value, 360.0f);
        if (e.op == "move_prop") *p.findProp(pr.id) = pr;
        else p.props.push_back(pr);
    } else if (e.op == "remove_prop") {
        if (e.target == "oil_can") return reason = "the oil can stays", false;
        auto it = std::find_if(p.props.begin(), p.props.end(), [&](const Prop& x) { return x.id == e.target; });
        if (it == p.props.end()) return reason = "unknown prop '" + e.target + "'", false;
        p.props.erase(it);
    } else if (e.op == "set_look") {
        if (!cleanText(e.text, 120, reason)) return false;
        if (e.target == kLampId) p.lampLook = e.text;
        else if (Prop* pr = p.findProp(e.target)) pr->look = e.text;
        else return reason = "unknown prop '" + e.target + "'", false;
    } else if (e.op == "set_mood") {
        if (!findRoom(e.room)) return reason = "unknown room '" + e.room + "'", false;
        Mood m;
        if (!parseHexColor(e.color, m.color)) return reason = "colour must be #RRGGBB", false;
        if (e.value < 0.15f || e.value > 2.0f) return reason = "intensity must be 0.15 to 2", false;
        if (e.flicker < 0.0f || e.flicker > 0.6f) return reason = "flicker must be 0 to 0.6", false;
        m.intensity = e.value;
        m.flicker = e.flicker;
        p.moods[e.room] = m;
    } else if (e.op == "move_keeper") {
        if (!needRoomSpot()) return false;
        std::string facing = e.facing.empty() ? e.text : e.facing;
        if (facing.empty()) facing = "center";
        if (facing != "center" && facing != "door" && facing != "wall") return reason = "facing must be center, door or wall", false;
        std::string who = occupant(p, e.room, e.spot, {}, true);
        if (!who.empty()) return reason = e.room + "/" + e.spot + " is taken by " + who, false;
        if (late) {
            p.late.moveKeeper = true;
            p.late.keeperRoom = e.room;
            p.late.keeperSpot = e.spot;
        } else {
            p.keeper.present = true;
            p.keeper.room = e.room;
            p.keeper.spot = e.spot;
        }
        p.keeper.facing = facing;
    } else if (e.op == "keeper_lines") {
        if (!cleanLines(e.lines, 4, 140, reason)) return false;
        p.keeper.lines = e.lines;
        p.keeper.present = true;
    } else if (e.op == "keeper_absent") {
        p.keeper.present = false;
        p.late.moveKeeper = false;
    } else if (e.op == "add_note") {
        if (!needRoomSpot()) return false;
        if (!cleanLines(e.lines, 6, 60, reason)) return false;
        if (static_cast<int>(p.notes.size()) >= kMaxNotes) return reason = "too many notes", false;
        for (const Note& n : p.notes)
            if (n.room == e.room && n.spot == e.spot) return reason = "a note already lies there", false;
        std::string id = e.target.empty() ? "note_" + std::to_string(p.visit) + "_" + std::to_string(p.notes.size() + 1) : e.target;
        if (p.findNote(id) || p.findProp(id)) id += "_" + std::to_string(p.notes.size() + 1);
        p.notes.push_back({id, e.room, e.spot, e.lines});
    } else if (e.op == "remove_note") {
        auto it = std::find_if(p.notes.begin(), p.notes.end(), [&](const Note& n) { return n.id == e.target; });
        if (it == p.notes.end()) return reason = "unknown note '" + e.target + "'", false;
        p.notes.erase(it);
    } else {
        return reason = "unknown op '" + e.op + "'", false;
    }
    if (late && e.op != "seal_door" && e.op != "open_door" && e.op != "move_keeper") return reason = "only doors and the keeper can change after the Lamp", false;
    if (doorEdits(plan, p) > kMaxDoorEditsPerPhase) return reason = "too many door changes in one visit", false;
    std::string broken = checkInvariants(p);
    if (!broken.empty()) return reason = broken, false;
    plan = std::move(p);
    return true;
}

// ----- the offline planner -------------------------------------------------------------------

std::vector<Edit> rulePlan(const Plan& current, const std::vector<Telemetry>& history, std::string& intent) {
    std::vector<Edit> out;
    Plan sim = current;
    sim.late = {};
    Telemetry t = history.empty() ? Telemetry{} : history.back();
    const int night = current.visit; // revise() hands over the plan already numbered for the coming night
    auto push = [&](Edit e) {
        std::string why;
        if (applyEdit(sim, e, why)) {
            out.push_back(std::move(e));
            return true;
        }
        return false;
    };
    auto freeSpot = [&](const std::string& room, std::initializer_list<const char*> order) -> std::string {
        for (const char* s : order)
            if (occupant(sim, room, s).empty()) {
                bool note = false;
                for (const Note& n : sim.notes) note |= n.room == room && n.spot == s;
                if (!note) return s;
            }
        return {};
    };
    char buf[160];

    // 1. The door they relied on to reach the Lamp is gone; the way round goes through a room they never saw.
    std::vector<std::string> toLamp = doorPath(sim, "porch", "lamp");
    std::string trusted;
    int uses = 0;
    for (const std::string& d : toLamp)
        if (d != kFrontDoor && t.doorUses.count(d) && t.doorUses.at(d) > uses) trusted = d, uses = t.doorUses.at(d);
    if (trusted.empty())
        for (const std::string& d : toLamp)
            if (d != kFrontDoor) {
                trusted = d;
                break;
            }
    if (!trusted.empty()) {
        Edit seal{"seal_door", trusted};
        std::snprintf(buf, sizeof buf, "They walked through %s %d time(s) to reach the Lamp. It is wall now.", trusted.c_str(), uses);
        seal.why = buf;
        std::string why;
        Plan test = sim;
        if (applyEdit(test, seal, why)) {
            push(seal);
        } else {
            // Open a way round first (one or two doorways), through shut-away rooms if possible, the longer the better.
            std::set<std::string> known = reachable(sim);
            std::vector<std::string> closed;
            for (const EdgeDef& e : edges())
                if (!sim.doorOpen(e.id) && e.id != kFrontDoor) closed.push_back(e.id);
            std::vector<std::vector<std::string>> combos;
            for (size_t i = 0; i < closed.size(); ++i) {
                combos.push_back({closed[i]});
                for (size_t j = i + 1; j < closed.size(); ++j) combos.push_back({closed[i], closed[j]});
            }
            std::vector<std::string> best;
            size_t bestScore = 0;
            for (const auto& combo : combos) {
                Plan a = sim;
                std::string w2;
                bool ok = true;
                size_t revealed = 0;
                for (const std::string& id : combo) {
                    const EdgeDef* e = findEdge(id);
                    revealed += (!known.count(e->a) || !known.count(e->b)) ? 1 : 0;
                    ok = ok && applyEdit(a, Edit{"open_door", id}, w2);
                }
                if (!ok || !applyEdit(a, seal, w2)) continue;
                // Prefer revealing rooms, then a longer way round, then fewer changes.
                size_t score = revealed * 100 + doorPath(a, "porch", "lamp").size() * 10 + (3 - combo.size());
                if (score > bestScore) best = combo, bestScore = score;
            }
            for (const std::string& id : best) {
                const EdgeDef* e = findEdge(id);
                std::string newRoom = !known.count(e->a) ? e->a : !known.count(e->b) ? e->b : "";
                Edit open{"open_door", id};
                open.why = newRoom.empty() ? "A way round, so the Lamp can still be reached."
                                           : "A way round through the " + roomName(newRoom) + ", a room they have never been in.";
                push(open);
            }
            if (!best.empty()) push(seal);
        }
    }

    // 2. Where they lingered: it goes red and low, and the keeper waits there facing the wall.
    std::string linger = t.longestRoom({"porch", "lamp"});
    float lingerSeconds = linger.empty() ? 0.0f : t.roomSeconds.at(linger);
    if (!linger.empty()) {
        Edit mood{"set_mood"};
        mood.room = linger;
        mood.color = night >= 3 ? "#8A1E14" : "#B0482C";
        mood.value = night >= 3 ? 0.35f : 0.5f;
        mood.flicker = night >= 3 ? 0.5f : 0.35f;
        std::snprintf(buf, sizeof buf, "They spent %.0f s in the %s, longer than anywhere else. It is darker there now.", lingerSeconds,
                      roomName(linger).c_str());
        mood.why = buf;
        push(mood);
    }

    // 3. What they looked at longest follows them to the Lamp.
    std::set<std::string> skip{"oil_can", kLampId, kKeeperId};
    for (const Note& n : sim.notes) skip.insert(n.id);
    std::string stared = t.mostGazed(skip);
    if (stared.empty() || !sim.findProp(stared)) stared = sim.findProp("hall_clock") ? "hall_clock" : "";
    if (const Prop* pr = sim.findProp(stared)) {
        std::string spot = freeSpot("lamp", {"s", "sw", "se", "w", "e"});
        if (!spot.empty() && pr->room != "lamp") {
            Edit mv{"move_prop", stared, "lamp", spot};
            mv.value = 180.0f; // faces the doorway the player comes in by
            std::snprintf(buf, sizeof buf, "They looked at %s for %.0f s. It is waiting by the Lamp.", stared.c_str(), t.interest(stared));
            mv.why = buf;
            push(mv);
            Edit look{"set_look", stared};
            std::snprintf(buf, sizeof buf, "You looked at this for %.0f seconds last night. It came to look back.", t.interest(stared));
            look.text = buf;
            look.why = "Make the move unmistakable.";
            push(look);
        }
    }

    // 4. The oil can goes to the room they visited least (and can now reach).
    std::set<std::string> among;
    for (const std::string& r : reachable(sim))
        if (indoor(r) && r != "lamp" && r != linger && r != sim.findProp("oil_can")->room) among.insert(r);
    std::string far = t.leastVisitedRoom(among);
    if (!far.empty()) {
        std::string spot = freeSpot(far, {"nw", "ne", "sw", "se", "n", "w", "e", "s", "c"});
        if (!spot.empty()) {
            Edit mv{"move_prop", "oil_can", far, spot};
            mv.value = 30.0f;
            auto it = t.roomSeconds.find(far);
            std::snprintf(buf, sizeof buf, "They spent %.0f s in the %s. The oil is there now.", it == t.roomSeconds.end() ? 0.0f : it->second,
                          roomName(far).c_str());
            mv.why = buf;
            push(mv);
        }
    }

    // 5. The keeper: on night 2 he waits where they lingered, facing the wall; on night 3 he is gone.
    if (night <= 2 && !linger.empty()) {
        std::string spot = freeSpot(linger, {"ne", "nw", "se", "sw", "e", "w", "n", "s"});
        if (!spot.empty()) {
            Edit k{"move_keeper"};
            k.room = linger;
            k.spot = spot;
            k.facing = "wall";
            k.why = "He waits in the room they could not leave.";
            push(k);
        }
        Edit lines{"keeper_lines"};
        if (t.keeperTalks == 0) lines.lines.push_back("You walked past me last night. That's all right. Most do.");
        std::snprintf(buf, sizeof buf, "You stood in the %s a long while. %.0f seconds. I counted.", lower(roomName(linger)).c_str(), lingerSeconds);
        lines.lines.push_back(buf);
        lines.lines.push_back("We moved the oil. The house likes to be looked for.");
        lines.why = t.keeperTalks == 0 ? "They ignored him; now he speaks first, and knows things." : "He knows how long they stayed.";
        push(lines);
    } else {
        Edit gone{"keeper_absent"};
        gone.why = "The one person in the house is gone. Nobody tells them where.";
        push(gone);
    }

    // 6. A ledger of their own last night, left where they will pass it.
    {
        Edit note{"add_note"};
        note.room = "hall";
        note.spot = freeSpot("hall", {"c", "s", "w", "e", "se"});
        note.lines.push_back("RELIEF - NIGHT " + std::to_string(night));
        if (!linger.empty()) {
            std::snprintf(buf, sizeof buf, "%s: %.0f s", roomName(linger).c_str(), lingerSeconds);
            note.lines.push_back(buf);
        }
        if (!stared.empty()) {
            std::snprintf(buf, sizeof buf, "%s: looked at, %.0f s", stared.c_str(), t.interest(stared));
            note.lines.push_back(buf);
        }
        if (t.timeToLamp > 0.0f) {
            std::snprintf(buf, sizeof buf, "The Lamp: %.0f s", t.timeToLamp);
            note.lines.push_back(buf);
        }
        note.lines.push_back(night >= 3 ? "Stay tonight." : "Better tonight.");
        note.why = "The house kept score.";
        if (!note.spot.empty()) push(note);
    }

    // 7. Behind them: once the Lamp is fed, the way they came in seals and the way out is new.
    {
        std::vector<std::string> back = doorPath(sim, "lamp", "porch");
        for (const std::string& d : back) {
            if (d == kFrontDoor) continue;
            Edit seal{"seal_door", d};
            seal.phase = "after_lamp";
            seal.why = "Behind them while they fill the Lamp: the way they came is gone.";
            Plan test = sim;
            std::string why;
            if (applyEdit(test, seal, why)) {
                push(seal);
                break;
            }
            // Needs another way out: open one after the Lamp, then seal.
            bool done = false;
            for (const EdgeDef& e : edges()) {
                if (sim.afterLamp().doorOpen(e.id) || e.id == kFrontDoor) continue;
                Plan a = sim;
                Edit open{"open_door", e.id};
                open.phase = "after_lamp";
                open.why = "The only way out after the Lamp, through somewhere new.";
                std::string w2;
                if (applyEdit(a, open, w2) && applyEdit(a, seal, w2)) {
                    push(open);
                    push(seal);
                    done = true;
                    break;
                }
            }
            if (done) break;
        }
    }

    intent = "Rules: take away the door they trusted, darken where they lingered, bring what they stared at to the Lamp, "
             "hide the oil where they never go, and close the way back once the Lamp is lit.";
    if (static_cast<int>(out.size()) > kMaxEdits) out.resize(kMaxEdits);
    return out;
}

// ----- the Claude planner ------------------------------------------------------------------

std::string directorSystemPrompt() {
    return R"(You are the director of SECOND SHIFT, a quiet first-person horror game. The player is the relief keeper at a wayhouse on a tidal causeway. Every night they come back to do one job: find the oil can, fill the Lamp, and walk back out along the causeway. Between nights the house rewrites itself, and you decide how.

Your goal: unsettle this particular player by changing the house in response to exactly what they did last night (where they lingered, what they stared at, what they touched, which doors they relied on, whether they spoke to the keeper). The changes should feel like the house noticed them. Prefer specific, personal, quiet changes over loud ones: a thing they looked at appearing somewhere it should not be, a door they relied on becoming wall, a room they never entered opening up, the light going wrong in the room where they stayed too long, the keeper knowing things he should not know. Escalate across nights; do not repeat last night's trick unchanged.

Hard rules (edits that break them are refused by the game, so do not waste them):
- The job must stay possible: the Lamp and the oil can must be reachable from the porch, and after the Lamp is fed there must be a way back out. The front door (hall-porch) is never sealed.
- Use only the operations, ids, rooms and spots you are given. Two props never share a spot.
- No gore, no slurs, nothing about the real player outside the game. Plain ASCII text. Short lines.
- 4 to 10 edits. Every edit needs a "why" that ties it to something in the telemetry.

Reply with JSON only, matching the schema: an "intent" (one sentence: what you are doing to this player tonight) and the list of "edits".)";
}

std::string directorUserPrompt(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous) {
    std::ostringstream s;
    s << "THE HOUSE\nA 3 x 3 grid of rooms (north is row 0):\n"
         "  dormitory | lamp      | study\n"
         "  kitchen   | passage   | parlour\n"
         "  pantry    | hall      | cloakroom\n"
         "              porch (outside, the causeway runs south from it)\n"
         "Doorways can exist between any two side-by-side rooms. Their ids: ";
    for (const EdgeDef& e : edges()) s << e.id << " ";
    s << "\n\nTHE HOUSE AS THE PLAYER LEFT IT (you are planning night " << current.visit << ")\n"
      << describe(current) << "\n";
    s << opHelp() << "\n\nWHAT THE PLAYER DID\n";
    for (const Telemetry& t : history) s << t.summary() << "\n";
    if (!previous.empty()) {
        s << "WHAT YOU (OR THE RULES) CHANGED ON EARLIER NIGHTS\n";
        for (const Revision& r : previous) {
            s << "Night " << r.fromVisit << " -> " << r.toVisit << ": " << r.intent << "\n";
            for (const Edit& e : r.applied) s << "  " << describe(e) << "  (" << e.why << ")\n";
        }
    }
    s << "\nPlan night " << current.visit << ".";
    return s.str();
}

Json editSchema() {
    Json str{{"type", "string"}};
    Json edit{{"type", "object"},
              {"additionalProperties", false},
              {"required", {"op", "target", "room", "spot", "text", "lines", "color", "value", "flicker", "facing", "phase", "why"}},
              {"properties",
               {{"op", {{"type", "string"}, {"enum", opNames()}}},
                {"target", str},
                {"room", str},
                {"spot", str},
                {"text", str},
                {"lines", {{"type", "array"}, {"items", str}}},
                {"color", str},
                {"value", {{"type", "number"}}},
                {"flicker", {{"type", "number"}}},
                {"facing", str},
                {"phase", {{"type", "string"}, {"enum", {"arrival", "after_lamp"}}}},
                {"why", str}}}};
    return Json{{"type", "object"},
                {"additionalProperties", false},
                {"required", {"intent", "edits"}},
                {"properties", {{"intent", str}, {"edits", {{"type", "array"}, {"items", edit}}}}}};
}

namespace {

std::string envOr(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name);
    return v && *v ? std::string(v) : fallback;
}

// POST the body with curl (present on Windows 10+, macOS and Linux). The key goes in a
// header file, never on a command line. Returns the response body.
bool postJson(const std::string& url, const std::vector<std::string>& headers, const std::string& body, const std::filesystem::path& dir,
              std::string& response, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path headerFile = dir / "headers.txt", bodyFile = dir / "request.json", outFile = dir / "response.json";
    {
        std::ofstream h(headerFile, std::ios::binary | std::ios::trunc);
        for (const std::string& l : headers) h << l << "\n";
    }
    {
        std::ofstream b(bodyFile, std::ios::binary | std::ios::trunc);
        b << body;
    }
    std::filesystem::remove(outFile, ec);
    std::string hArg = "@" + headerFile.string(), bArg = "@" + bodyFile.string(), oArg = outFile.string();
    const char* args[] = {"curl", "-sS", "--max-time", "300", "-X", "POST", url.c_str(), "-H", hArg.c_str(), "--data-binary", bArg.c_str(),
                          "-o", oArg.c_str(), "-w", "%{http_code}", nullptr};
    SDL_Process* proc = SDL_CreateProcess(args, true);
    if (!proc) {
        std::filesystem::remove(headerFile, ec);
        error = std::string("could not run curl: ") + SDL_GetError();
        return false;
    }
    size_t size = 0;
    int exitCode = -1;
    void* out = SDL_ReadProcess(proc, &size, &exitCode);
    std::string status = out ? std::string(static_cast<const char*>(out), size) : std::string();
    SDL_free(out);
    SDL_DestroyProcess(proc);
    std::filesystem::remove(headerFile, ec); // the key does not stay on disk
    std::ifstream r(outFile, std::ios::binary);
    response.assign(std::istreambuf_iterator<char>(r), std::istreambuf_iterator<char>());
    if (exitCode != 0) {
        error = "curl failed (exit " + std::to_string(exitCode) + "): " + status;
        return false;
    }
    if (status != "200") {
        error = "HTTP " + status + ": " + response.substr(0, 400);
        return false;
    }
    return true;
}

} // namespace

bool claudePlan(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous,
                const DirectorOptions& options, std::vector<Edit>& edits, std::string& intent, std::string& error, std::string* modelUsed) {
    std::string key = envOr("ANTHROPIC_API_KEY", ""), token = envOr("ANTHROPIC_AUTH_TOKEN", "");
    if (key.empty() && token.empty()) {
        error = "no ANTHROPIC_API_KEY set";
        return false;
    }
    std::string model = !options.model.empty() ? options.model : envOr("SHIFT_MODEL", "claude-opus-5-5");
    std::string url = !options.apiUrl.empty() ? options.apiUrl : envOr("SHIFT_API_URL", "https://api.anthropic.com/v1/messages");
    if (modelUsed) *modelUsed = model;

    Json body{{"model", model},
              {"max_tokens", 16000},
              {"system", directorSystemPrompt()},
              {"messages", Json::array({Json{{"role", "user"}, {"content", directorUserPrompt(current, history, previous)}}})},
              {"output_config", {{"effort", "medium"}, {"format", {{"type", "json_schema"}, {"schema", editSchema()}}}}},
              {"fallbacks", "default"}};
    std::vector<std::string> headers = {"content-type: application/json", "anthropic-version: 2026-10-21",
                                        "anthropic-beta: server-side-fallback-2026-07-01"};
    headers.push_back(!key.empty() ? "x-api-key: " + key : "authorization: Bearer " + token);

    std::string response;
    std::filesystem::path dir = options.workDir.empty() ? std::filesystem::temp_directory_path() / "second_shift" : std::filesystem::path(options.workDir);
    if (!postJson(url, headers, body.dump(), dir, response, error)) return false;

    Json r = Json::parse(response, nullptr, false);
    if (r.is_discarded()) return error = "the reply is not JSON", false;
    if (r.value("type", std::string()) == "error") return error = r["error"].value("message", std::string("API error")), false;
    if (r.value("stop_reason", std::string()) == "refusal") return error = "the model declined", false;
    if (r.value("stop_reason", std::string()) == "max_tokens") return error = "the reply was cut off", false;
    if (r.contains("model") && modelUsed) *modelUsed = r["model"].get<std::string>();
    std::string text;
    for (const Json& block : r.value("content", Json::array()))
        if (block.value("type", std::string()) == "text") text += block.value("text", std::string());
    Json plan = Json::parse(text, nullptr, false);
    if (plan.is_discarded() || !plan.is_object()) return error = "the plan is not JSON", false;
    intent = plan.value("intent", std::string());
    edits.clear();
    for (const Json& j : plan.value("edits", Json::array())) {
        Edit e;
        if (fromJson(j, e)) edits.push_back(std::move(e));
    }
    if (edits.empty()) return error = "the plan has no edits", false;
    return true;
}

// ----- the whole revision ------------------------------------------------------------------

void toJson(const Revision& r, Json& out) {
    out = Json::object();
    out["from_visit"] = r.fromVisit;
    out["to_visit"] = r.toVisit;
    out["planner"] = r.planner;
    out["planner_note"] = r.plannerNote;
    out["intent"] = r.intent;
    auto list = [](const std::vector<Edit>& edits) {
        Json a = Json::array();
        for (const Edit& e : edits) {
            Json j;
            toJson(e, j);
            a.push_back(j);
        }
        return a;
    };
    out["proposed"] = list(r.proposed);
    out["applied"] = list(r.applied);
    Json refused = Json::array();
    for (const auto& [e, why] : r.refused) {
        Json j;
        toJson(e, j);
        j["refused_because"] = why;
        refused.push_back(j);
    }
    out["refused"] = refused;
    out["bot_ok"] = r.botOk;
    out["bot_runs"] = r.botRuns;
    out["bot_log"] = r.botLog;
    out["seconds"] = r.seconds;
    Json plan;
    toJson(r.plan, plan);
    out["plan"] = plan;
}

std::string describe(const Revision& r) {
    std::ostringstream s;
    s << "Night " << r.fromVisit << " -> " << r.toVisit << " by " << r.planner;
    if (!r.plannerNote.empty()) s << " (" << r.plannerNote << ")";
    s << "\nIntent: " << r.intent << "\nApplied:\n";
    for (const Edit& e : r.applied) s << "  + " << describe(e) << "\n      why: " << e.why << "\n";
    if (!r.refused.empty()) {
        s << "Refused:\n";
        for (const auto& [e, why] : r.refused) s << "  - " << describe(e) << "\n      because: " << why << "\n";
    }
    s << "Bots: " << (r.botOk ? "finished the shift" : "FAILED") << " after " << r.botRuns << " run(s)\n";
    for (const std::string& l : r.botLog) s << "  " << l << "\n";
    return s.str();
}

Revision revise(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous,
                const DirectorOptions& options) {
    auto t0 = std::chrono::steady_clock::now();
    auto progress = [&](const std::string& s) {
        if (options.progress) options.progress(s);
    };
    Revision rev;
    rev.fromVisit = current.visit;
    rev.toVisit = current.visit + 1;
    Plan base = current;
    base.visit = current.visit + 1;
    base.late = {}; // last night's after-the-Lamp changes are history; the doors stand as the plan says

    std::string intent, error, model;
    std::vector<Edit> edits;
    bool fromClaude = false;
    if (options.useClaude) {
        progress("asking Claude to rewrite the house");
        fromClaude = claudePlan(base, history, previous, options, edits, intent, error, &model);
        if (!fromClaude) rev.plannerNote = "Claude unavailable: " + error + "; used the rules";
    } else {
        rev.plannerNote = "offline";
    }
    if (!fromClaude) {
        progress("rewriting the house by the rules");
        edits = rulePlan(base, history, intent);
    }
    rev.planner = fromClaude ? "claude (" + model + ")" : "rules";
    rev.intent = intent;
    rev.proposed = edits;

    // Validate in order; each edit sees the ones before it.
    auto validate = [&](const std::vector<Edit>& list, std::vector<Edit>* applied, std::vector<std::pair<Edit, std::string>>* refused) {
        Plan p = base;
        for (const Edit& e : list) {
            if (applied && static_cast<int>(applied->size()) >= kMaxEdits) {
                if (refused) refused->push_back({e, "more than " + std::to_string(kMaxEdits) + " edits"});
                continue;
            }
            std::string why;
            if (applyEdit(p, e, why)) {
                if (applied) applied->push_back(e);
            } else if (refused) {
                refused->push_back({e, why});
            }
        }
        return p;
    };
    progress("checking every change against the house's rules");
    Plan next = validate(edits, &rev.applied, &rev.refused);

    // The bots play it. If they cannot finish, drop edits (latest first) until they can.
    progress("bots are playing the new house");
    BotReport bot = runShiftBot(next);
    ++rev.botRuns;
    if (!bot.ok) {
        rev.botLog.push_back("full plan: " + bot.failure);
        bool fixed = false;
        for (int i = static_cast<int>(rev.applied.size()) - 1; i >= 0 && !fixed; --i) {
            std::vector<Edit> without = rev.applied;
            without.erase(without.begin() + i);
            std::vector<Edit> ok;
            Plan p = validate(without, &ok, nullptr);
            progress("bots are replaying without one change");
            BotReport b = runShiftBot(p);
            ++rev.botRuns;
            if (b.ok) {
                rev.refused.push_back({rev.applied[static_cast<size_t>(i)], "the bots could not finish the shift with it: " + bot.failure});
                rev.applied = ok;
                next = p;
                bot = b;
                fixed = true;
            }
        }
        if (!fixed) {
            for (const Edit& e : rev.applied) rev.refused.push_back({e, "the bots could not finish the shift: " + bot.failure});
            rev.applied.clear();
            next = base;
            bot = runShiftBot(next);
            ++rev.botRuns;
        }
    }
    rev.botOk = bot.ok;
    for (const std::string& l : bot.log) rev.botLog.push_back(l);
    rev.plan = next;
    rev.seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
    progress(bot.ok ? "the house is ready" : "the bots could not finish the house");
    return rev;
}

} // namespace shift
