#include "gameplay/GameplayComponents.h"
#include "core/Log.h"
#include "scene/Reflection.h"
#include <nlohmann/json.hpp>

namespace sd {

namespace {

void append(std::string* error, const std::string& message) {
    if (!error || message.empty()) return;
    if (!error->empty()) *error += "; ";
    *error += message;
}

// A condition is saved as the text the author typed, even one that doesn't parse yet.
void loadCondition(const Json& in, const char* key, Condition& out, const char* component) {
    auto it = in.find(key);
    if (it == in.end()) return;
    if (!it->is_string()) {
        SD_WARN("Scene load: {}.{} should be a string", component, key);
        return;
    }
    out = it->get<std::string>();
    if (!out.valid()) SD_WARN("Scene load: {} condition \"{}\": {}", component, out.source(), out.error());
}

} // namespace

void toJson(const UseRule& r, nlohmann::ordered_json& out) {
    out = Json::object();
    out["items"] = r.items;
    if (!r.when.empty()) out["when"] = r.when.source();
    Json actions;
    toJson(r.actions, actions);
    out["actions"] = std::move(actions);
}

bool fromJson(const nlohmann::ordered_json& in, UseRule& out, std::string* error) {
    if (!in.is_object()) {
        append(error, "a rule must be a JSON object");
        return false;
    }
    UseRule r;
    bool ok = true;
    if (auto it = in.find("items"); it != in.end()) {
        bool strings = it->is_array();
        for (size_t i = 0; strings && i < it->size(); ++i) strings = (*it)[i].is_string();
        if (strings) {
            r.items = it->get<std::vector<std::string>>();
        } else {
            append(error, "'items' must be a list of strings");
            ok = false;
        }
    }
    if (auto it = in.find("when"); it != in.end()) {
        if (it->is_string()) {
            r.when = it->get<std::string>();
        } else {
            append(error, "'when' must be a string");
            ok = false;
        }
    }
    if (auto it = in.find("actions"); it != in.end()) ok &= fromJson(*it, r.actions, error);
    out = std::move(r);
    return ok;
}

void registerGameplayComponents() {
    // reflect() replaces an earlier registration in place, so calling this again is harmless.
    {
        auto builder = reflect<Interactable>("Interactable");
        const ComponentInfo* info = &builder.info(); // the registry is a deque: this stays valid
        builder.category("Gameplay")
            .field("Id", &Interactable::id, {.tooltip = "For Enable / Disable; empty = the entity's name"})
            .field("Prompt", &Interactable::prompt, {.tooltip = "Hover text"})
            .field("Look", &Interactable::look, {.hint = Hint::Multiline, .tooltip = "Said with empty hands when no rule matches"})
            .field("Enabled", &Interactable::enabled)
            .json(
                [info](const Interactable& c, Json& out, const SerializeContext& ctx) {
                    fieldsToJson(*info, &c, out, ctx);
                    Json rules = Json::array();
                    for (const UseRule& r : c.rules) {
                        Json j;
                        toJson(r, j);
                        rules.push_back(std::move(j));
                    }
                    out["Rules"] = std::move(rules);
                },
                [info](Interactable& c, const Json& in, const SerializeContext& ctx) {
                    fieldsFromJson(*info, &c, in, ctx);
                    if (!in.is_object()) return;
                    auto it = in.find("Rules");
                    if (it == in.end()) return;
                    c.rules.clear();
                    if (!it->is_array()) {
                        SD_WARN("Scene load: Interactable.Rules should be a list");
                        return;
                    }
                    for (const Json& j : *it) {
                        UseRule r;
                        std::string error;
                        if (!fromJson(j, r, &error)) SD_WARN("Scene load: Interactable '{}' rule: {}", c.id, error);
                        if (!r.when.valid())
                            SD_WARN("Scene load: Interactable '{}' condition \"{}\": {}", c.id, r.when.source(), r.when.error());
                        if (j.is_object()) c.rules.push_back(std::move(r));
                    }
                });
    }
    {
        auto builder = reflect<Trigger>("Trigger");
        const ComponentInfo* info = &builder.info();
        builder.category("Gameplay")
            .field("Size", &Trigger::size, {.min = 0, .max = 1000, .speed = 0.05f, .tooltip = "Box centred on the entity, in its local space"})
            .field("Once", &Trigger::once)
            .field("Enabled", &Trigger::enabled)
            .json(
                [info](const Trigger& c, Json& out, const SerializeContext& ctx) {
                    fieldsToJson(*info, &c, out, ctx);
                    out["When"] = c.when.source();
                    Json actions;
                    toJson(c.actions, actions);
                    out["Actions"] = std::move(actions);
                },
                [info](Trigger& c, const Json& in, const SerializeContext& ctx) {
                    fieldsFromJson(*info, &c, in, ctx);
                    if (!in.is_object()) return;
                    loadCondition(in, "When", c.when, "Trigger");
                    if (auto it = in.find("Actions"); it != in.end()) {
                        std::string error;
                        if (!fromJson(*it, c.actions, &error)) SD_WARN("Scene load: Trigger actions: {}", error);
                    }
                });
    }

    reflect<Area>("Area")
        .category("Gameplay")
        .field("Id", &Area::id)
        .field("Size", &Area::size, {.min = 0, .max = 10000, .speed = 0.05f, .tooltip = "Box centred on the entity; the smallest box around the player wins"})
        .field("Ambient", &Area::ambient, {.hint = Hint::Color})
        .field("Fog Color", &Area::fogColor, {.hint = Hint::Color})
        .field("Fog Start", &Area::fogStart, {.min = 0, .max = 10000, .speed = 0.1f})
        .field("Fog End", &Area::fogEnd, {.min = 0, .max = 10000, .speed = 0.1f})
        .field("Music", &Area::music, {.min = 0, .max = 4, .speed = 0.01f, .tooltip = "Music volume multiplier"})
        .field("Ambience", &Area::ambience, {.tooltip = "Looping sound id; empty = keep"})
        .field("Blend Seconds", &Area::blendSeconds, {.min = 0, .max = 60, .speed = 0.05f});

    reflect<LightFlicker>("LightFlicker")
        .category("Gameplay")
        .field("Base", &LightFlicker::base, {.min = 0, .max = 100, .speed = 0.05f, .tooltip = "Intensity the PointLight flickers around"})
        .field("Flicker", &LightFlicker::flicker, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Fraction of the base"})
        .field("Hz", &LightFlicker::hz, {.min = 0, .max = 60, .speed = 0.05f})
        .field("Phase", &LightFlicker::phase, {.speed = 0.01f, .tooltip = "Offsets the pattern so neighbours differ"});

    reflect<NpcSpawn>("NpcSpawn").category("Gameplay").field("Npc", &NpcSpawn::npc, {.tooltip = "Npc id (data/npcs/<id>.json)"});

    reflect<PlayerStart>("PlayerStart")
        .category("Gameplay")
        .field("Yaw", &PlayerStart::yaw, {.min = -360, .max = 360, .speed = 0.5f, .tooltip = "Degrees"})
        .field("Pitch", &PlayerStart::pitch, {.min = -89, .max = 89, .speed = 0.5f, .tooltip = "Degrees"});
}

} // namespace sd
