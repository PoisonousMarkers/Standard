#include "gameplay/Action.h"
#include "scene/Reflection.h" // toJson / fromJson for floats and vectors
#include <algorithm>
#include <nlohmann/json.hpp>

namespace sd {

namespace {

struct TypeName {
    ActionType type;
    const char* name;
};

// In enum order.
constexpr TypeName kTypes[] = {
    {ActionType::SetFlag, "SetFlag"},
    {ActionType::AddFlag, "AddFlag"},
    {ActionType::Give, "Give"},
    {ActionType::Take, "Take"},
    {ActionType::Swap, "Swap"},
    {ActionType::Look, "Look"},
    {ActionType::Say, "Say"},
    {ActionType::Talk, "Talk"},
    {ActionType::Sound, "Sound"},
    {ActionType::Show, "Show"},
    {ActionType::Hide, "Hide"},
    {ActionType::Enable, "Enable"},
    {ActionType::Disable, "Disable"},
    {ActionType::Move, "Move"},
    {ActionType::Rotate, "Rotate"},
    {ActionType::TweenLight, "TweenLight"},
    {ActionType::TweenEmissive, "TweenEmissive"},
    {ActionType::PlaySequence, "PlaySequence"},
    {ActionType::Hook, "Hook"},
};

void setError(std::string* error, const std::string& message) {
    if (!error) return;
    if (!error->empty()) *error += "; ";
    *error += message;
}

// Reads `key` if present. A key with the wrong JSON type is an error, a missing one is not.
template <typename T, typename Check> bool readKey(const Json& in, const char* key, T& out, Check check, std::string* error) {
    auto it = in.find(key);
    if (it == in.end()) return true;
    if (!check(*it)) {
        setError(error, std::string("'") + key + "' has the wrong type");
        return false;
    }
    out = it->template get<T>();
    return true;
}

} // namespace

const char* actionTypeName(ActionType t) {
    for (const TypeName& n : kTypes)
        if (n.type == t) return n.name;
    return "?";
}

bool actionTypeFromName(const std::string& name, ActionType& out) {
    for (const TypeName& n : kTypes) {
        if (name == n.name) {
            out = n.type;
            return true;
        }
    }
    return false;
}

const std::vector<std::string>& actionTypeNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (const TypeName& n : kTypes) v.emplace_back(n.name);
        return v;
    }();
    return names;
}

void toJson(const Action& a, nlohmann::ordered_json& out) {
    out = Json::object();
    out["type"] = actionTypeName(a.type);

    auto target = [&] { out["target"] = a.target; };
    auto optionalAmount = [&] {
        if (a.amount != 1.0f) out["amount"] = toJson(a.amount);
    };
    switch (a.type) {
    case ActionType::SetFlag:
    case ActionType::AddFlag:
        target();
        out["value"] = a.value;
        break;
    case ActionType::Give:
    case ActionType::Take:
    case ActionType::Talk:
    case ActionType::Show:
    case ActionType::Hide:
    case ActionType::Enable:
    case ActionType::Disable:
    case ActionType::PlaySequence:
        target();
        break;
    case ActionType::Swap:
        target();
        out["text"] = a.text;
        break;
    case ActionType::Look:
        out["text"] = a.text;
        break;
    case ActionType::Say:
        target();
        if (!a.text.empty()) out["text"] = a.text; // voice id
        out["lines"] = a.lines;
        break;
    case ActionType::Sound:
        target();
        optionalAmount();
        if (a.value != 0) out["value"] = a.value;
        break;
    case ActionType::Move:
    case ActionType::Rotate:
        target();
        out["vec"] = toJson(a.vec);
        break;
    case ActionType::TweenLight:
        target();
        out["amount"] = toJson(a.amount);
        if (a.color.a > 0.0f) out["color"] = toJson(a.color);
        break;
    case ActionType::TweenEmissive:
        target();
        out["color"] = toJson(vec3(a.color));
        optionalAmount();
        break;
    case ActionType::Hook:
        // Game code gets the whole action, so keep whatever the author filled in.
        target();
        if (!a.text.empty()) out["text"] = a.text;
        if (a.value != 0) out["value"] = a.value;
        optionalAmount();
        if (a.vec != vec3(0.0f)) out["vec"] = toJson(a.vec);
        if (a.color != vec4(0.0f)) out["color"] = toJson(a.color);
        if (!a.lines.empty()) out["lines"] = a.lines;
        break;
    }
    if (a.at != 0.0f) out["at"] = toJson(a.at);
    if (a.duration != 0.0f) out["duration"] = toJson(a.duration);
}

bool fromJson(const nlohmann::ordered_json& in, Action& out, std::string* error) {
    if (!in.is_object()) {
        setError(error, "an action must be a JSON object");
        return false;
    }
    auto type = in.find("type");
    if (type == in.end() || !type->is_string()) {
        setError(error, "action without a \"type\"");
        return false;
    }
    Action a;
    if (!actionTypeFromName(type->get<std::string>(), a.type)) {
        setError(error, "unknown action type '" + type->get<std::string>() + "'");
        return false;
    }

    auto isString = [](const Json& j) { return j.is_string(); };
    auto isNumber = [](const Json& j) { return j.is_number(); };
    auto isInt = [](const Json& j) { return j.is_number_integer(); };
    bool ok = true;
    ok &= readKey(in, "at", a.at, isNumber, error);
    ok &= readKey(in, "duration", a.duration, isNumber, error);
    ok &= readKey(in, "target", a.target, isString, error);
    ok &= readKey(in, "text", a.text, isString, error);
    ok &= readKey(in, "value", a.value, isInt, error);
    ok &= readKey(in, "amount", a.amount, isNumber, error);
    if (auto it = in.find("vec"); it != in.end() && !fromJson(*it, a.vec)) {
        setError(error, "'vec' must be [x, y, z]");
        ok = false;
    }
    if (auto it = in.find("color"); it != in.end()) {
        vec3 rgb;
        if (fromJson(*it, rgb)) {
            // Three numbers: for a light that still means "tween the colour too".
            a.color = vec4(rgb, a.type == ActionType::TweenLight ? 1.0f : 0.0f);
        } else if (!fromJson(*it, a.color)) {
            setError(error, "'color' must be [r, g, b] or [r, g, b, a]");
            ok = false;
        }
    }
    if (auto it = in.find("lines"); it != in.end()) {
        bool strings = it->is_array() && std::all_of(it->begin(), it->end(), [](const Json& l) { return l.is_string(); });
        if (strings) {
            a.lines = it->get<std::vector<std::string>>();
        } else {
            setError(error, "'lines' must be a list of strings");
            ok = false;
        }
    }
    if (!ok) return false;
    if (a.at < 0.0f) a.at = 0.0f;
    if (a.duration < 0.0f) a.duration = 0.0f;
    out = std::move(a);
    return true;
}

void toJson(const ActionList& list, nlohmann::ordered_json& out) {
    out = Json::array();
    for (const Action& a : list) {
        Json j;
        toJson(a, j);
        out.push_back(std::move(j));
    }
}

// Actions that fail to load are skipped (and reported); the rest of the list is kept.
bool fromJson(const nlohmann::ordered_json& in, ActionList& out, std::string* error) {
    out.clear();
    if (!in.is_array()) {
        setError(error, "an action list must be a JSON array");
        return false;
    }
    bool ok = true;
    size_t index = 0;
    for (const Json& j : in) {
        Action a;
        std::string e;
        if (fromJson(j, a, &e)) {
            out.push_back(std::move(a));
        } else {
            setError(error, "action " + std::to_string(index + 1) + ": " + e);
            ok = false;
        }
        ++index;
    }
    return ok;
}

float listDuration(const ActionList& list) {
    float end = 0.0f;
    for (const Action& a : list) end = std::max(end, a.at + a.duration);
    return end;
}

} // namespace sd
