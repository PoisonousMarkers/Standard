#include "Telemetry.h"
#include <cstdio>
#include <sstream>

namespace shift {

void Telemetry::tick(float dt, const std::string& room, const std::string& hover, bool moving, bool nearKeeper, bool uiOpen) {
    seconds += dt;
    if (!room.empty()) roomSeconds[room] += dt;
    if (!hover.empty()) gaze[hover] += dt;
    if (!moving && !uiOpen) idleSeconds += dt;
    if (nearKeeper && !room.empty()) keeperNear[room] += dt;
    if (!room.empty() && room != m_room) {
        if (!m_room.empty())
            if (const EdgeDef* e = edgeBetween(m_room, room)) ++doorUses[e->id];
        route.push_back(room);
        m_room = room;
    }
}

float Telemetry::interest(const std::string& id) const {
    float v = 0.0f;
    if (auto it = gaze.find(id); it != gaze.end()) v += it->second;
    if (auto it = touches.find(id); it != touches.end()) v += 2.0f * static_cast<float>(it->second);
    return v;
}

std::string Telemetry::longestRoom(const std::set<std::string>& exclude) const {
    std::string best;
    float t = -1.0f;
    for (const auto& [room, s] : roomSeconds)
        if (!exclude.count(room) && s > t) best = room, t = s;
    return best;
}

std::string Telemetry::mostGazed(const std::set<std::string>& exclude) const {
    std::set<std::string> ids;
    for (const auto& [id, s] : gaze) ids.insert(id);
    for (const auto& [id, n] : touches) ids.insert(id);
    std::string best;
    float v = 0.0f;
    for (const std::string& id : ids)
        if (!exclude.count(id) && interest(id) > v) best = id, v = interest(id);
    return best;
}

std::string Telemetry::mostUsedDoor(const std::set<std::string>& exclude) const {
    std::string best;
    int n = 0;
    for (const auto& [edge, c] : doorUses)
        if (!exclude.count(edge) && c > n) best = edge, n = c;
    return best;
}

std::string Telemetry::leastVisitedRoom(const std::set<std::string>& among) const {
    std::string best;
    float t = 1e9f;
    for (const std::string& room : among) {
        auto it = roomSeconds.find(room);
        float s = it == roomSeconds.end() ? 0.0f : it->second;
        if (s < t) best = room, t = s;
    }
    return best;
}

std::string Telemetry::summary() const {
    std::ostringstream s;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.0f s", seconds);
    s << "Visit " << visit << " lasted " << buf;
    std::snprintf(buf, sizeof buf, "%.0f s", idleSeconds);
    s << " (standing still " << buf << ").\nTime in each room:";
    for (const auto& [room, t] : roomSeconds) {
        std::snprintf(buf, sizeof buf, " %s %.0f s;", room.c_str(), t);
        s << buf;
    }
    s << "\nRoute:";
    for (const std::string& r : route) s << " " << r;
    s << "\nLooked at (seconds under the cursor):";
    for (const auto& [id, t] : gaze)
        if (t >= 0.5f) {
            std::snprintf(buf, sizeof buf, " %s %.1f;", id.c_str(), t);
            s << buf;
        }
    s << "\nTouched:";
    for (const auto& [id, n] : touches) s << " " << id << " x" << n << ";";
    s << "\nDoors walked through:";
    for (const auto& [e, n] : doorUses) s << " " << e << " x" << n << ";";
    s << "\nSpoke to the keeper " << keeperTalks << " time(s). Time near him:";
    for (const auto& [room, t] : keeperNear) {
        std::snprintf(buf, sizeof buf, " %s %.0f s;", room.c_str(), t);
        s << buf;
    }
    s << "\nNotes read:";
    for (const std::string& n : notesRead) s << " " << n;
    std::snprintf(buf, sizeof buf, "\nFound the oil can after %.0f s, fed the Lamp after %.0f s.", timeToCan, timeToLamp);
    s << buf << "\n";
    return s.str();
}

void toJson(const Telemetry& t, Json& out) {
    out = Json{{"visit", t.visit},
               {"seconds", t.seconds},
               {"idle_seconds", t.idleSeconds},
               {"room_seconds", t.roomSeconds},
               {"route", t.route},
               {"gaze", t.gaze},
               {"touches", t.touches},
               {"door_uses", t.doorUses},
               {"keeper_near", t.keeperNear},
               {"keeper_talks", t.keeperTalks},
               {"notes_read", t.notesRead},
               {"time_to_can", t.timeToCan},
               {"time_to_lamp", t.timeToLamp}};
}

bool fromJson(const Json& in, Telemetry& t) {
    try {
        t.visit = in.value("visit", 1);
        t.seconds = in.value("seconds", 0.0f);
        t.idleSeconds = in.value("idle_seconds", 0.0f);
        t.roomSeconds = in.value("room_seconds", std::map<std::string, float>{});
        t.route = in.value("route", std::vector<std::string>{});
        t.gaze = in.value("gaze", std::map<std::string, float>{});
        t.touches = in.value("touches", std::map<std::string, int>{});
        t.doorUses = in.value("door_uses", std::map<std::string, int>{});
        t.keeperNear = in.value("keeper_near", std::map<std::string, float>{});
        t.keeperTalks = in.value("keeper_talks", 0);
        t.notesRead = in.value("notes_read", std::vector<std::string>{});
        t.timeToCan = in.value("time_to_can", -1.0f);
        t.timeToLamp = in.value("time_to_lamp", -1.0f);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace shift
