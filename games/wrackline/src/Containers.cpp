#include "Containers.h"
#include <map>
#include <nlohmann/json.hpp>

namespace wl {

namespace {

constexpr const char* kBefore = R"({
  "loot_case": {"name": "Supply case", "size": [1.2, 0.8, 0.8], "opening": {
      "parts": [{"node": "lid", "hinge": [0, 0.58, 0.39], "axis": [1, 0, 0], "degrees": 78, "when": [0.28, 1]}],
      "grips": [{"at": [0.36, 0.575, -0.415], "on": 0, "hand": 0}, {"at": [-0.36, 0.575, -0.415], "on": 0, "hand": 1}],
      "inside": [0, 0.34, 0], "inside half": [0.5, 0.2, 0.3], "rim": [0.30, 0.58, -0.38], "low": 1}},
  "loot_crate": {"name": "Crate", "size": [2.0, 1.2, 1.2], "opening": {
      "parts": [{"node": "lid", "hinge": [0, 1.08, 0.6], "axis": [1, 0, 0], "degrees": 78, "when": [0.2, 1]}],
      "grips": [{"at": [0.30, 1.08, -0.62], "on": 0, "hand": 0}, {"at": [-0.30, 1.08, -0.62], "on": 0, "hand": 1}],
      "inside": [0, 0.75, -0.2], "inside half": [0.6, 0.25, 0.3], "rim": [0.35, 1.08, -0.58], "low": 0}},
  "loot_cabinet": {"name": "Cabinet", "size": [0.8, 1.8, 0.5], "opening": {
      "parts": [{"node": "door_L", "hinge": [-0.4, 0.9, -0.25], "axis": [0, 1, 0], "degrees": 100, "when": [0.15, 1]},
                {"node": "door_R", "hinge": [0.4, 0.9, -0.25], "axis": [0, -1, 0], "degrees": 100, "when": [0.15, 1]}],
      "grips": [{"at": [-0.06, 1.05, -0.285], "along": [0, 1, 0], "on": 0, "hand": 1}, {"at": [0.06, 1.05, -0.285], "along": [0, 1, 0], "on": 1, "hand": 0}],
      "inside": [0, 1.1, 0], "inside half": [0.3, 0.35, 0.16], "rim": [-0.37, 1.2, -0.24], "stand": 0.85, "low": 0}},
  "loot_drawer": {"name": "Drawer", "size": [0.6, 0.2, 0.6], "opening": {
      "parts": [], "grips": [], "inside": [0, 0.12, 0], "inside half": [0.22, 0.05, 0.22], "rim": [0.24, 0.19, -0.28], "stand": 0.6, "low": 1}}
})";

vec3 readVec(const nlohmann::json& j, const char* key, const vec3& otherwise) {
    const auto v = j.find(key);
    return v == j.end() ? otherwise : vec3(v->at(0).get<float>(), v->at(1).get<float>(), v->at(2).get<float>());
}

std::map<std::string, ContainerKind, std::less<>>& kinds() {
    static std::map<std::string, ContainerKind, std::less<>> all;
    return all;
}

void read(const std::string& text) {
    const nlohmann::json file = nlohmann::json::parse(text, nullptr, true, true);
    for (const auto& [piece, j] : file.items()) {
        ContainerKind k;
        k.piece = piece, k.name = j.at("name").get<std::string>(), k.size = readVec(j, "size", vec3(1.0f)), k.mount = j.value("mount", 0.0f);
        const auto& o = j.at("opening");
        Opening& how = k.how;
        for (const auto& p : o.at("parts")) {
            Opening::Part part;
            part.node = p.at("node").get<std::string>(), part.on = p.value("on", -1);
            part.hinge = readVec(p, "hinge", vec3(0.0f)), part.axis = readVec(p, "axis", vec3(1, 0, 0)), part.slide = readVec(p, "slide", vec3(0.0f));
            part.angle = math::radians(p.value("degrees", 0.0f));
            if (const auto w = p.find("when"); w != p.end()) part.from = w->at(0).get<float>(), part.to = w->at(1).get<float>();
            how.parts.push_back(part);
        }
        for (const auto& g : o.at("grips")) {
            Opening::Grip grip;
            grip.at = readVec(g, "at", vec3(0.0f)), grip.along = readVec(g, "along", grip.along), grip.off = readVec(g, "off", grip.off);
            grip.on = g.value("on", 0), grip.hand = g.value("hand", -1);
            if (const auto w = g.find("when"); w != g.end()) grip.from = w->at(0).get<float>(), grip.to = w->at(1).get<float>();
            how.grips.push_back(grip);
        }
        how.inside = readVec(o, "inside", vec3(0.0f)), how.insideHalf = readVec(o, "inside half", vec3(0.2f)), how.rim = readVec(o, "rim", vec3(0.0f));
        how.stand = o.value("stand", how.stand), how.low = o.value("low", -1);
        kinds()[piece] = std::move(k);
    }
}

} // namespace

bool loadContainers(const std::string& text, std::string* error) {
    try {
        read(kBefore);
        read(text);
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
    return true;
}

const ContainerKind* containerKind(const std::string& piece) {
    if (kinds().empty()) {
        const auto text = assets::readText("data/containers.json");
        std::string error;
        if (!loadContainers(text ? *text : "{}", &error)) SD_WARN("containers.json: {}", error);
    }
    const auto found = kinds().find(piece);
    return found == kinds().end() ? nullptr : &found->second;
}

} // namespace wl
