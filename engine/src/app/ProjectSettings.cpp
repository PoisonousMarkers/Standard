#include "app/ProjectSettings.h"
#include "scene/SettingsReflection.h"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace sd {

namespace {
using OJson = nlohmann::ordered_json;
constexpr const char* kQualityNames[] = {"Low", "Medium", "High", "Ultra"};
constexpr const char* kBusKeys[] = {"master", "music", "ambience", "sfx", "voice"}; // audio/Mixer.h busName()
} // namespace

bool ProjectSettings::layersCollide(int a, int b) const {
    if (a < 0 || b < 0 || a >= kLayerCount || b >= kLayerCount) return true;
    return (layerCollisions[static_cast<size_t>(a)] >> b) & 1u;
}

void ProjectSettings::setLayersCollide(int a, int b, bool collide) {
    if (a < 0 || b < 0 || a >= kLayerCount || b >= kLayerCount) return;
    auto set = [&](int row, int bit) {
        u32& r = layerCollisions[static_cast<size_t>(row)];
        r = collide ? (r | (1u << bit)) : (r & ~(1u << bit));
    };
    set(a, b);
    set(b, a);
}

std::array<u32, 32> ProjectSettings::collisionMatrix() const {
    std::array<u32, 32> m{};
    const u32 high = ~((1u << kLayerCount) - 1u); // unnamed layers: collide with everything
    for (int i = 0; i < 32; ++i) m[static_cast<size_t>(i)] = i < kLayerCount ? (layerCollisions[static_cast<size_t>(i)] | high) : ~0u;
    return m;
}

void ProjectSettings::toJson(OJson& out) const {
    out = OJson::object();
    out["format"] = "standard.project";
    out["version"] = 1;
    out["name"] = name;
    out["startupScene"] = startupScene;
    OJson input;
    this->input.toJson(input);
    out["input"] = std::move(input);
    OJson physics = OJson::object();
    physics["gravity"] = {gravity.x, gravity.y, gravity.z};
    physics["fixedHz"] = fixedHz;
    OJson layers = OJson::array();
    for (int i = 0; i < kLayerCount; ++i) {
        OJson l = OJson::object();
        l["name"] = layerNames[static_cast<size_t>(i)];
        OJson with = OJson::array();
        for (int j = 0; j < kLayerCount; ++j)
            if (layersCollide(i, j)) with.push_back(j);
        l["collidesWith"] = std::move(with);
        layers.push_back(std::move(l));
    }
    physics["layers"] = std::move(layers);
    out["physics"] = std::move(physics);
    out["tags"] = tags;
    OJson render = OJson::object();
    render["Quality"] = kQualityNames[static_cast<int>(this->render.quality) & 3];
    Json fields;
    fieldsToJson(renderSettingsInfo(), &this->render, fields, {});
    for (auto it = fields.begin(); it != fields.end(); ++it) render[it.key()] = it.value();
    out["render"] = std::move(render);
    OJson audio = OJson::object();
    OJson buses = OJson::object();
    for (size_t i = 0; i < busVolumes.size(); ++i) buses[kBusKeys[i]] = busVolumes[i];
    audio["busVolumes"] = std::move(buses);
    out["audio"] = std::move(audio);
}

void ProjectSettings::fromJson(const OJson& in, std::vector<std::string>* errors) {
    auto error = [&](const std::string& e) {
        if (errors) errors->push_back(e);
    };
    if (!in.is_object()) {
        error("project: expected a JSON object");
        return;
    }
    if (auto it = in.find("name"); it != in.end() && it->is_string()) name = it->get<std::string>();
    if (auto it = in.find("startupScene"); it != in.end() && it->is_string()) startupScene = it->get<std::string>();
    if (auto it = in.find("input"); it != in.end()) input.fromJson(*it, errors);
    if (auto pit = in.find("physics"); pit != in.end() && pit->is_object()) {
        const OJson& p = *pit;
        if (auto it = p.find("gravity"); it != p.end()) {
            if (it->is_array() && it->size() == 3 && (*it)[0].is_number() && (*it)[1].is_number() && (*it)[2].is_number())
                gravity = vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>());
            else error("physics.gravity: expected [x, y, z]");
        }
        if (auto it = p.find("fixedHz"); it != p.end() && it->is_number()) {
            const double hz = it->get<double>();
            if (hz >= 1.0 && hz <= 1000.0) fixedHz = hz;
            else error("physics.fixedHz: out of range (1..1000)");
        }
        if (auto it = p.find("layers"); it != p.end() && it->is_array()) {
            layerCollisions.fill(0);
            for (size_t i = 0; i < it->size() && i < static_cast<size_t>(kLayerCount); ++i) {
                const OJson& l = (*it)[i];
                if (!l.is_object()) continue;
                if (auto n = l.find("name"); n != l.end() && n->is_string()) layerNames[i] = n->get<std::string>();
                if (auto w = l.find("collidesWith"); w != l.end() && w->is_array())
                    for (const OJson& j : *w)
                        if (j.is_number_integer()) setLayersCollide(static_cast<int>(i), j.get<int>(), true);
            }
            // Rows not in the file collide with everything.
            for (size_t i = it->size(); i < static_cast<size_t>(kLayerCount); ++i)
                for (int j = 0; j < kLayerCount; ++j) setLayersCollide(static_cast<int>(i), j, true);
        }
    }
    if (auto it = in.find("tags"); it != in.end()) {
        if (it->is_array()) {
            tags.clear();
            for (const OJson& t : *it)
                if (t.is_string() && !t.get<std::string>().empty()) tags.push_back(t.get<std::string>());
        } else {
            error("tags: expected a list of names");
        }
    }
    if (auto rit = in.find("render"); rit != in.end() && rit->is_object()) {
        if (auto q = rit->find("Quality"); q != rit->end() && q->is_string())
            for (int i = 0; i < 4; ++i)
                if (q->get<std::string>() == kQualityNames[i]) render.quality = static_cast<Quality>(i);
        fieldsFromJson(renderSettingsInfo(), &render, *rit, {});
    }
    if (auto ait = in.find("audio"); ait != in.end() && ait->is_object())
        if (auto bit = ait->find("busVolumes"); bit != ait->end() && bit->is_object())
            for (size_t i = 0; i < busVolumes.size(); ++i)
                if (auto v = bit->find(kBusKeys[i]); v != bit->end()) {
                    if (v->is_number() && v->get<double>() >= 0.0 && v->get<double>() <= 16.0) busVolumes[i] = v->get<float>();
                    else error(std::string("audio.busVolumes.") + kBusKeys[i] + ": expected a volume (0..16)");
                }
}

bool ProjectSettings::save(const std::string& path) const {
    OJson j;
    toJson(j);
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2) << '\n';
    return static_cast<bool>(f);
}

bool ProjectSettings::load(const std::string& path, std::vector<std::string>* errors) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    OJson j = OJson::parse(ss.str(), nullptr, false);
    if (j.is_discarded()) {
        if (errors) errors->push_back(path + ": not valid JSON");
        return false;
    }
    fromJson(j, errors);
    return true;
}

std::string ProjectSettings::pathIn(const std::string& projectDir) {
    return (std::filesystem::path(projectDir) / kFileName).lexically_normal().generic_string();
}

bool ProjectSettings::operator==(const ProjectSettings& o) const {
    OJson a, b;
    toJson(a);
    o.toJson(b);
    return a == b;
}

} // namespace sd
