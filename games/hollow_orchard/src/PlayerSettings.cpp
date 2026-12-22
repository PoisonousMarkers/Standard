#include "PlayerSettings.h"
#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>

namespace ho {

using nlohmann::json;

namespace {

void read(const json& j, const char* key, float& v, float lo, float hi) {
    if (const auto it = j.find(key); it != j.end() && it->is_number()) v = std::clamp(it->get<float>(), lo, hi);
}

void read(const json& j, const char* key, int& v, int lo, int hi) {
    if (const auto it = j.find(key); it != j.end() && it->is_number()) v = static_cast<int>(std::clamp(it->get<double>(), double(lo), double(hi)));
}

void read(const json& j, const char* key, bool& v) {
    if (const auto it = j.find(key); it != j.end() && it->is_boolean()) v = it->get<bool>();
}

} // namespace

float PlayerSettings::interfaceScale() const {
    constexpr std::array<float, 4> scales{0.85f, 1.0f, 1.1f, 1.2f}; // the almanac still fits at the largest
    return scales[static_cast<size_t>(std::clamp(interfaceSize, 0, 3))];
}

std::string PlayerSettings::toJson() const {
    return json{{"everything", everything}, {"music", music},           {"nature", nature},
                {"effects", effects},       {"mouseSpeed", mouseSpeed}, {"flipMouse", flipMouse},
                {"viewAngle", viewAngle},   {"fullScreen", fullScreen}, {"vsync", vsync},
                {"quality", quality},       {"interfaceSize", interfaceSize}}
        .dump(2);
}

PlayerSettings PlayerSettings::fromJson(const std::string& text) {
    PlayerSettings s;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
    read(j, "everything", s.everything, 0.0f, 1.0f);
    read(j, "music", s.music, 0.0f, 1.0f);
    read(j, "nature", s.nature, 0.0f, 1.0f);
    read(j, "effects", s.effects, 0.0f, 1.0f);
    read(j, "mouseSpeed", s.mouseSpeed, 0.2f, 3.0f);
    read(j, "flipMouse", s.flipMouse);
    read(j, "viewAngle", s.viewAngle, 50.0f, 90.0f);
    read(j, "fullScreen", s.fullScreen);
    read(j, "vsync", s.vsync);
    read(j, "quality", s.quality, 0, 3);
    read(j, "interfaceSize", s.interfaceSize, 0, 3);
    return s;
}

} // namespace ho
