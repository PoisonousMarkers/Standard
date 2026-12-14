#include "cinematic/Timeline.h"
#include "core/Log.h"
#include "scene/Reflection.h" // toJson / fromJson for floats and vectors
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace sd {

namespace fs = std::filesystem;

namespace {

constexpr const char* kTrackTypeNames[] = {"Transform", "Animation", "Audio", "Camera", "Event", "Activation"};
constexpr const char* kInterpNames[] = {"Smooth", "Linear", "EaseInOut", "Step"};
static_assert(std::size(kTrackTypeNames) == static_cast<size_t>(TrackType::Count));
static_assert(std::size(kInterpNames) == static_cast<size_t>(KeyInterp::Count));

void addError(std::string* error, const std::string& message) {
    if (!error) return;
    if (!error->empty()) *error += "; ";
    *error += message;
}

template <typename T> void readNumber(const Json& in, const char* key, T& out) {
    auto it = in.find(key);
    if (it != in.end() && it->is_number()) out = it->get<T>();
}
void readBool(const Json& in, const char* key, bool& out) {
    auto it = in.find(key);
    if (it != in.end() && it->is_boolean()) out = it->get<bool>();
}
void readString(const Json& in, const char* key, std::string& out) {
    auto it = in.find(key);
    if (it != in.end() && it->is_string()) out = it->get<std::string>();
}
void readVec3(const Json& in, const char* key, vec3& out) {
    auto it = in.find(key);
    if (it != in.end()) fromJson(*it, out);
}

float hermite(float p0, float p1, float m0, float m1, float u) {
    const float u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * p0 + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * p1 + (u3 - u2) * m1;
}

vec3 hermite(const vec3& p0, const vec3& p1, const vec3& m0, const vec3& m1, float u) {
    return {hermite(p0.x, p1.x, m0.x, m1.x, u), hermite(p0.y, p1.y, m0.y, m1.y, u), hermite(p0.z, p1.z, m0.z, m1.z, u)};
}

// Catmull-Rom tangent at key i (per second times the segment length), for keys
// spaced unevenly in time. Ends get a zero tangent (ease into the first / last key).
template <typename Get> vec3 tangent(const std::vector<TransformKey>& keys, size_t i, float segment, Get get) {
    if (i == 0 || i + 1 >= keys.size()) return vec3(0.0f);
    const float span = keys[i + 1].time - keys[i - 1].time;
    if (span <= 1e-6f) return vec3(0.0f);
    return (get(keys[i + 1]) - get(keys[i - 1])) / span * segment;
}

} // namespace

const char* trackTypeName(TrackType type) {
    const size_t i = static_cast<size_t>(type);
    return i < std::size(kTrackTypeNames) ? kTrackTypeNames[i] : "?";
}

bool trackTypeFromName(const std::string& name, TrackType& out) {
    for (size_t i = 0; i < std::size(kTrackTypeNames); ++i) {
        if (name == kTrackTypeNames[i]) {
            out = static_cast<TrackType>(i);
            return true;
        }
    }
    return false;
}

const char* keyInterpName(KeyInterp interp) {
    const size_t i = static_cast<size_t>(interp);
    return i < std::size(kInterpNames) ? kInterpNames[i] : "?";
}

bool keyInterpFromName(const std::string& name, KeyInterp& out) {
    for (size_t i = 0; i < std::size(kInterpNames); ++i) {
        if (name == kInterpNames[i]) {
            out = static_cast<KeyInterp>(i);
            return true;
        }
    }
    return false;
}

// --- Track / Timeline -----------------------------------------------------------

std::string TimelineTrack::label() const {
    if (!name.empty()) return name;
    if (!target.empty()) return target;
    return trackTypeName(type);
}

float TimelineTrack::contentEnd() const {
    float end = 0.0f;
    for (const TransformKey& k : keys) end = std::max(end, k.time);
    for (const TimelineClip& c : clips) end = std::max(end, c.end());
    for (const TimelineEvent& e : events) end = std::max(end, e.time);
    return end;
}

void TimelineTrack::sort() {
    std::stable_sort(keys.begin(), keys.end(), [](const TransformKey& a, const TransformKey& b) { return a.time < b.time; });
    std::stable_sort(clips.begin(), clips.end(), [](const TimelineClip& a, const TimelineClip& b) { return a.start < b.start; });
    std::stable_sort(events.begin(), events.end(), [](const TimelineEvent& a, const TimelineEvent& b) { return a.time < b.time; });
}

float Timeline::contentEnd() const {
    float end = 0.0f;
    for (const TimelineTrack& t : tracks) end = std::max(end, t.contentEnd());
    return end;
}

void Timeline::sort() {
    for (TimelineTrack& t : tracks) t.sort();
}

// --- JSON -------------------------------------------------------------------------

void toJson(const TimelineTrack& t, Json& out) {
    out = Json::object();
    out["type"] = trackTypeName(t.type);
    if (!t.name.empty()) out["name"] = t.name;
    if (!t.target.empty()) out["target"] = t.target;
    if (t.muted) out["muted"] = true;
    if (t.locked) out["locked"] = true;
    if (t.type == TrackType::Audio) {
        out["bus"] = busName(t.bus);
        if (t.spatial) out["spatial"] = true;
    }
    if (t.usesKeys()) {
        Json keys = Json::array();
        for (const TransformKey& k : t.keys) {
            Json j;
            j["time"] = toJson(k.time);
            j["position"] = toJson(k.position);
            if (k.rotation != vec3(0.0f)) j["rotation"] = toJson(k.rotation);
            if (k.scale != vec3(1.0f)) j["scale"] = toJson(k.scale);
            if (k.interp != KeyInterp::Smooth) j["interp"] = keyInterpName(k.interp);
            keys.push_back(std::move(j));
        }
        out["keys"] = std::move(keys);
    } else if (t.usesEvents()) {
        Json events = Json::array();
        for (const TimelineEvent& e : t.events) {
            Json j;
            j["time"] = toJson(e.time);
            j["function"] = e.function;
            if (!e.arg.empty()) j["arg"] = e.arg;
            events.push_back(std::move(j));
        }
        out["events"] = std::move(events);
    } else {
        Json clips = Json::array();
        for (const TimelineClip& c : t.clips) {
            Json j;
            j["start"] = toJson(c.start);
            j["duration"] = toJson(c.duration);
            if (!c.name.empty()) j["name"] = c.name;
            switch (t.type) {
            case TrackType::Animation:
                if (c.speed != 1.0f) j["speed"] = toJson(c.speed);
                if (c.offset != 0.0f) j["offset"] = toJson(c.offset);
                if (c.loop) j["loop"] = true;
                break;
            case TrackType::Audio:
                if (c.volume != 1.0f) j["volume"] = toJson(c.volume);
                if (c.speed != 1.0f) j["pitch"] = toJson(c.speed);
                if (c.blendOut != 0.0f) j["blendOut"] = toJson(c.blendOut);
                break;
            case TrackType::Camera: j["fov"] = toJson(c.fov); break;
            default: break;
            }
            if (c.blendIn != 0.0f && t.type != TrackType::Activation) j["blendIn"] = toJson(c.blendIn);
            clips.push_back(std::move(j));
        }
        out["clips"] = std::move(clips);
    }
}

bool fromJson(const Json& in, TimelineTrack& out, std::string* error) {
    if (!in.is_object()) {
        addError(error, "a track is not an object");
        return false;
    }
    out = TimelineTrack{};
    std::string type;
    readString(in, "type", type);
    if (!trackTypeFromName(type, out.type)) {
        addError(error, "unknown track type '" + type + "'");
        return false;
    }
    readString(in, "name", out.name);
    readString(in, "target", out.target);
    readBool(in, "muted", out.muted);
    readBool(in, "locked", out.locked);
    readBool(in, "spatial", out.spatial);
    std::string bus;
    readString(in, "bus", bus);
    for (int b = 0; b < kBusCount; ++b)
        if (bus == busName(static_cast<Bus>(b))) out.bus = static_cast<Bus>(b);

    if (auto it = in.find("keys"); it != in.end() && it->is_array()) {
        for (const Json& j : *it) {
            if (!j.is_object()) continue;
            TransformKey k;
            readNumber(j, "time", k.time);
            readVec3(j, "position", k.position);
            readVec3(j, "rotation", k.rotation);
            readVec3(j, "scale", k.scale);
            std::string interp;
            readString(j, "interp", interp);
            if (!interp.empty() && !keyInterpFromName(interp, k.interp)) addError(error, "unknown interp '" + interp + "'");
            out.keys.push_back(k);
        }
    }
    if (auto it = in.find("clips"); it != in.end() && it->is_array()) {
        for (const Json& j : *it) {
            if (!j.is_object()) continue;
            TimelineClip c;
            readNumber(j, "start", c.start);
            readNumber(j, "duration", c.duration);
            readString(j, "name", c.name);
            readNumber(j, "speed", c.speed);
            readNumber(j, "pitch", c.speed);
            readNumber(j, "volume", c.volume);
            readNumber(j, "offset", c.offset);
            readNumber(j, "blendIn", c.blendIn);
            readNumber(j, "blendOut", c.blendOut);
            readNumber(j, "fov", c.fov);
            readBool(j, "loop", c.loop);
            c.duration = std::max(c.duration, 0.0f);
            out.clips.push_back(std::move(c));
        }
    }
    if (auto it = in.find("events"); it != in.end() && it->is_array()) {
        for (const Json& j : *it) {
            if (!j.is_object()) continue;
            TimelineEvent e;
            readNumber(j, "time", e.time);
            readString(j, "function", e.function);
            readString(j, "arg", e.arg);
            out.events.push_back(std::move(e));
        }
    }
    out.sort();
    return true;
}

void toJson(const Timeline& t, Json& out) {
    out = Json::object();
    out["duration"] = toJson(t.duration);
    out["frameRate"] = toJson(t.frameRate);
    if (!t.notes.empty()) out["notes"] = t.notes;
    Json tracks = Json::array();
    for (const TimelineTrack& track : t.tracks) {
        Json j;
        toJson(track, j);
        tracks.push_back(std::move(j));
    }
    out["tracks"] = std::move(tracks);
}

bool fromJson(const Json& in, Timeline& out, std::string* error) {
    if (!in.is_object()) {
        addError(error, "a timeline is a JSON object");
        return false;
    }
    out = Timeline{};
    readNumber(in, "duration", out.duration);
    readNumber(in, "frameRate", out.frameRate);
    readString(in, "notes", out.notes);
    out.duration = std::max(out.duration, 0.0f);
    if (out.frameRate <= 0.0f) out.frameRate = 30.0f;
    bool ok = true;
    if (auto it = in.find("tracks"); it != in.end() && it->is_array()) {
        for (const Json& j : *it) {
            TimelineTrack track;
            if (fromJson(j, track, error)) out.tracks.push_back(std::move(track));
            else ok = false; // keep the rest
        }
    }
    return ok;
}

bool Timeline::load(const fs::path& file, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        addError(error, "can't open '" + file.string() + "'");
        return false;
    }
    std::stringstream text;
    text << in.rdbuf();
    Json j = Json::parse(text.str(), nullptr, false);
    if (j.is_discarded()) {
        addError(error, "'" + file.string() + "' is not valid JSON");
        return false;
    }
    return fromJson(j, *this, error);
}

// One key / clip / event per line: diffs stay readable.
bool Timeline::save(const fs::path& file) const {
    Json j;
    toJson(*this, j);
    const auto compact = [](const Json& v) { return v.dump(-1, ' ', false, Json::error_handler_t::replace); };
    std::string s = "{\n";
    s += "  \"duration\": " + compact(j["duration"]) + ",\n";
    s += "  \"frameRate\": " + compact(j["frameRate"]) + ",\n";
    if (j.contains("notes")) s += "  \"notes\": " + compact(j["notes"]) + ",\n";
    s += "  \"tracks\": [";
    const Json& tracks = j["tracks"];
    for (size_t ti = 0; ti < tracks.size(); ++ti) {
        const Json& track = tracks[ti];
        s += ti ? ",\n    {" : "\n    {";
        bool first = true;
        for (auto it = track.begin(); it != track.end(); ++it) {
            s += first ? "" : ", ";
            first = false;
            s += "\"" + it.key() + "\": ";
            if (it->is_array()) {
                s += "[";
                for (size_t i = 0; i < it->size(); ++i) s += (i ? ",\n        " : "\n        ") + compact((*it)[i]);
                s += it->empty() ? "]" : "\n      ]";
            } else {
                s += compact(*it);
            }
        }
        s += "}";
    }
    s += tracks.empty() ? "]\n}\n" : "\n  ]\n}\n";

    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    fs::path temp = file;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
        out.close();
        if (!out) {
            SD_ERROR("Timeline: can't write '{}'", temp.string());
            return false;
        }
    }
    fs::rename(temp, file, ec);
    if (ec) {
        SD_ERROR("Timeline: can't write '{}': {}", file.string(), ec.message());
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

// --- Sampling ---------------------------------------------------------------------

bool sampleTransform(const std::vector<TransformKey>& keys, float t, SampledTransform& out) {
    if (keys.empty()) return false;
    vec3 pos, rot, scl;
    if (t <= keys.front().time || keys.size() == 1) {
        pos = keys.front().position, rot = keys.front().rotation, scl = keys.front().scale;
    } else if (t >= keys.back().time) {
        pos = keys.back().position, rot = keys.back().rotation, scl = keys.back().scale;
    } else {
        // The segment [i, i+1] that holds t.
        size_t i = static_cast<size_t>(
            std::upper_bound(keys.begin(), keys.end(), t, [](float v, const TransformKey& k) { return v < k.time; }) -
            keys.begin() - 1);
        const TransformKey& a = keys[i];
        const TransformKey& b = keys[i + 1];
        const float seg = b.time - a.time;
        const float u = seg > 1e-6f ? std::clamp((t - a.time) / seg, 0.0f, 1.0f) : 1.0f;
        switch (a.interp) {
        case KeyInterp::Step:
            pos = a.position, rot = a.rotation, scl = a.scale;
            break;
        case KeyInterp::Linear:
            pos = glm::mix(a.position, b.position, u);
            rot = glm::mix(a.rotation, b.rotation, u);
            scl = glm::mix(a.scale, b.scale, u);
            break;
        case KeyInterp::EaseInOut: {
            const float e = u * u * (3.0f - 2.0f * u);
            pos = glm::mix(a.position, b.position, e);
            rot = glm::mix(a.rotation, b.rotation, e);
            scl = glm::mix(a.scale, b.scale, e);
            break;
        }
        default: { // Smooth
            auto P = [](const TransformKey& k) { return k.position; };
            auto R = [](const TransformKey& k) { return k.rotation; };
            auto S = [](const TransformKey& k) { return k.scale; };
            // A key whose own interp is not Smooth ends its segment with zero slope, so
            // a smooth segment into an eased / linear one does not overshoot.
            const bool smoothOut = i + 1 < keys.size() - 1 && b.interp == KeyInterp::Smooth;
            const bool smoothIn = i > 0 && keys[i - 1].interp == KeyInterp::Smooth;
            const vec3 zero(0.0f);
            pos = hermite(a.position, b.position, smoothIn ? tangent(keys, i, seg, P) : zero,
                          smoothOut ? tangent(keys, i + 1, seg, P) : zero, u);
            rot = hermite(a.rotation, b.rotation, smoothIn ? tangent(keys, i, seg, R) : zero,
                          smoothOut ? tangent(keys, i + 1, seg, R) : zero, u);
            scl = hermite(a.scale, b.scale, smoothIn ? tangent(keys, i, seg, S) : zero,
                          smoothOut ? tangent(keys, i + 1, seg, S) : zero, u);
            break;
        }
        }
    }
    out.position = pos;
    out.eulerDegrees = rot;
    out.rotation = glm::normalize(math::fromEuler(glm::radians(rot)));
    out.scale = scl;
    return true;
}

int clipAt(const std::vector<TimelineClip>& clips, float t) {
    int found = -1;
    for (size_t i = 0; i < clips.size(); ++i) {
        if (clips[i].start > t) break; // sorted by start
        if (clips[i].contains(t)) found = static_cast<int>(i);
    }
    return found;
}

float animationClipTime(const TimelineClip& clip, float t, float clipLength) {
    float local = clip.offset + (t - clip.start) * clip.speed;
    if (clipLength <= 0.0f) return std::max(local, 0.0f);
    if (clip.loop) {
        local = std::fmod(local, clipLength);
        if (local < 0.0f) local += clipLength;
        return local;
    }
    return std::clamp(local, 0.0f, clipLength);
}

void eventsInRange(const std::vector<TimelineEvent>& events, float from, float to, std::vector<int>& out) {
    out.clear();
    for (size_t i = 0; i < events.size(); ++i)
        if (events[i].time >= from && events[i].time < to) out.push_back(static_cast<int>(i));
}

} // namespace sd
