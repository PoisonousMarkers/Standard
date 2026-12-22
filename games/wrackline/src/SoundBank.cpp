#include "SoundBank.h"

namespace wl {

bool SoundBank::load(const std::string& folder, std::string* error) {
    m_folder = folder;
    if (!m_folder.empty() && m_folder.back() != '/' && m_folder.back() != '\\') m_folder += '/';
    const auto bytes = assets::readFileBytes(m_folder + "sounds.json");
    if (!bytes) {
        m_entries.clear();
        m_events.clear();
        m_marks.clear();
        if (error) *error = "there is no sounds.json in " + folder;
        return false;
    }
    return parse(std::string(bytes->begin(), bytes->end()), error);
}

bool SoundBank::parse(const std::string& text, std::string* error) {
    m_entries.clear();
    m_events.clear();
    m_marks.clear();
    const Json j = Json::parse(text, nullptr, false, true); // comments allowed
    if (j.is_discarded() || !j.is_object() || !j.contains("sounds") || !j["sounds"].is_object()) {
        if (error) *error = "sounds.json is not a valid catalogue";
        return false;
    }
    auto number = [](const Json& o, const char* key, float otherwise) { return o.contains(key) && o[key].is_number() ? o[key].get<float>() : otherwise; };
    for (const auto& [name, v] : j["sounds"].items()) {
        if (!v.is_object()) continue;
        SoundSpec s;
        s.name = name;
        if (v.contains("files") && v["files"].is_array())
            for (const Json& f : v["files"])
                if (f.is_string()) s.files.push_back(f.get<std::string>());
        s.loop = v.contains("loop") && v["loop"].is_boolean() && v["loop"].get<bool>();
        s.volume = std::max(number(v, "volume", s.volume), 0.0f);
        s.nearest = std::max(number(v, "nearest", s.nearest), 0.1f);
        s.farthest = std::max(number(v, "farthest", s.farthest), s.nearest + 0.1f);
        if (v.contains("text") && v["text"].is_string()) s.text = v["text"].get<std::string>();
        m_entries[name].spec = std::move(s);
    }
    auto table = [&](const char* key, std::map<std::string, std::string>& out) {
        if (!j.contains(key) || !j[key].is_object()) return;
        for (const auto& [event, sound] : j[key].items())
            if (sound.is_string()) out[event] = sound.get<std::string>();
    };
    table("events", m_events);
    table("marks", m_marks);
    return true;
}

const SoundSpec* SoundBank::find(const std::string& name) const {
    const auto it = m_entries.find(name);
    return it == m_entries.end() ? nullptr : &it->second.spec;
}

const SoundGroup& SoundBank::group(const std::string& name) {
    static const SoundGroup none;
    const auto it = m_entries.find(name);
    if (it == m_entries.end()) return none;
    Entry& e = it->second;
    if (!e.read) {
        e.read = true; // a file that can't be read is not tried again every time
        for (const std::string& f : e.spec.files)
            if (SoundRef s = Audio::loadFile(m_folder + f)) e.group.variants.push_back(std::move(s));
    }
    return e.group;
}

SoundRef SoundBank::first(const std::string& name) {
    const SoundGroup& g = group(name);
    return g.empty() ? nullptr : g.variants.front();
}

void SoundBank::prepare(const std::vector<std::string>& names) {
    for (const std::string& n : names) group(n);
}

std::vector<std::string> SoundBank::names() const {
    std::vector<std::string> out;
    for (const auto& [name, entry] : m_entries) out.push_back(name);
    return out;
}

std::string SoundBank::forEvent(const std::string& event, int value) const {
    auto it = m_events.find(event + ":" + std::to_string(value));
    if (it == m_events.end()) it = m_events.find(event);
    return it == m_events.end() ? std::string() : it->second;
}

std::string SoundBank::forMark(const std::string& mark) const {
    const auto it = m_marks.find(mark);
    return it == m_marks.end() ? std::string() : it->second;
}

} // namespace wl
