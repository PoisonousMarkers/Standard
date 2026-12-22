#include "gameplay/GameData.h"
#include "core/Log.h"
#include "scene/Reflection.h" // toJson / fromJson for floats and vectors
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace sd {

namespace {

namespace fs = std::filesystem;

void append(std::string* error, const std::string& message) {
    if (!error || message.empty()) return;
    if (!error->empty()) *error += "; ";
    *error += message;
}

std::string getString(const Json& in, const char* key, const std::string& fallback = {}) {
    auto it = in.find(key);
    return it != in.end() && it->is_string() ? it->get<std::string>() : fallback;
}

bool readStrings(const Json& j, std::vector<std::string>& out) {
    if (!j.is_array()) return false;
    std::vector<std::string> list;
    for (const Json& e : j) {
        if (!e.is_string()) return false;
        list.push_back(e.get<std::string>());
    }
    out = std::move(list);
    return true;
}

const char* kModeNames[] = {"Normal", "Once", "Cycle"};

// Node fields are written into `out` (an object that may already hold other keys).
void nodeToJson(const DialogueNode& n, Json& out) {
    out["id"] = n.id;
    if (!n.when.empty()) out["when"] = n.when.source();
    if (n.mode != NodeMode::Normal) out["mode"] = kModeNames[static_cast<int>(n.mode)];
    out["lines"] = n.lines;
    if (!n.actions.empty()) {
        Json actions;
        toJson(n.actions, actions);
        out["actions"] = std::move(actions);
    }
}

bool nodeFromJson(const Json& in, DialogueNode& out, std::string* error) {
    if (!in.is_object()) {
        append(error, "a dialogue node must be a JSON object");
        return false;
    }
    bool ok = true;
    DialogueNode n;
    n.id = getString(in, "id");
    n.when = getString(in, "when");
    if (auto it = in.find("mode"); it != in.end()) {
        bool found = false;
        for (int i = 0; i < 3 && it->is_string(); ++i) {
            if (it->get<std::string>() == kModeNames[i]) {
                n.mode = static_cast<NodeMode>(i);
                found = true;
            }
        }
        if (!found) {
            append(error, "'" + n.id + "': unknown mode " + it->dump());
            ok = false;
        }
    }
    if (auto it = in.find("lines"); it != in.end() && !readStrings(*it, n.lines)) {
        append(error, "'" + n.id + "': 'lines' must be a list of strings");
        ok = false;
    }
    if (auto it = in.find("actions"); it != in.end()) {
        std::string e;
        if (!fromJson(*it, n.actions, &e)) {
            append(error, "'" + n.id + "': " + e);
            ok = false;
        }
    }
    out = std::move(n);
    return ok;
}

// --- Files ------------------------------------------------------------------------

// Like the scene printer, but tuned for authored text: lists of numbers and short
// plain values stay on one line, and so does a small flat object inside a list (one
// action per line reads as a timeline). Everything else gets one line per field.
constexpr size_t kInlineWidth = 100;

std::string compact(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

std::string inlineText(const Json& j) {
    if (j.is_array()) {
        std::string s = "[";
        for (size_t i = 0; i < j.size(); ++i) s += (i ? ", " : "") + inlineText(j[i]);
        return s + "]";
    }
    if (j.is_object()) {
        std::string s = "{";
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            s += (first ? "" : ", ") + compact(Json(it.key())) + ": " + inlineText(it.value());
            first = false;
        }
        return s + "}";
    }
    return compact(j);
}

bool flatList(const Json& j) {
    return j.is_array() && std::none_of(j.begin(), j.end(), [](const Json& e) { return e.is_structured(); });
}
bool numberList(const Json& j) {
    return j.is_array() && std::all_of(j.begin(), j.end(), [](const Json& e) { return e.is_number(); });
}

void writePretty(std::string& out, const Json& j, int indent, bool listElement) {
    auto newline = [&](int n) {
        out += '\n';
        out.append(static_cast<size_t>(n), ' ');
    };
    if (j.is_object() && !j.empty()) {
        bool flat = std::all_of(j.begin(), j.end(), [](const Json& v) { return !v.is_structured() || flatList(v); });
        if (listElement && flat) {
            std::string line = inlineText(j);
            if (line.size() + static_cast<size_t>(indent) <= kInlineWidth) {
                out += line;
                return;
            }
        }
        out += '{';
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (!first) out += ',';
            first = false;
            newline(indent + 2);
            out += compact(Json(it.key()));
            out += ": ";
            writePretty(out, it.value(), indent + 2, false);
        }
        newline(indent);
        out += '}';
    } else if (j.is_array() && !j.empty()) {
        if (flatList(j)) {
            std::string line = inlineText(j);
            if (numberList(j) || line.size() + static_cast<size_t>(indent) <= kInlineWidth) {
                out += line;
                return;
            }
        }
        out += '[';
        bool first = true;
        for (const Json& e : j) {
            if (!first) out += ',';
            first = false;
            newline(indent + 2);
            writePretty(out, e, indent + 2, true);
        }
        newline(indent);
        out += ']';
    } else {
        out += compact(j);
    }
}

std::string pretty(const Json& j) {
    std::string out;
    writePretty(out, j, 0, false);
    out += '\n';
    return out;
}

// Writes next to the target and renames, so a crash can't leave half a file.
bool writeFile(const fs::path& path, const std::string& text) {
    fs::path temp = path;
    temp += ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file) {
            SD_ERROR("GameData: can't write '{}'", temp.string());
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
        SD_ERROR("GameData: can't write '{}': {}", path.string(), ec.message());
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

// Reads and parses a JSON file. Returns false (with a message) if it can't be.
bool readJson(const fs::path& path, Json& out, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "can't open file";
        return false;
    }
    std::stringstream text;
    text << file.rdbuf();
    try {
        out = Json::parse(text.str());
        return true;
    } catch (const std::exception& ex) {
        error = std::string("invalid JSON: ") + ex.what();
        return false;
    }
}

// A file `load` could not use: not JSON, or not the kind of value it holds. What is in it is not
// in the data being saved, so saving must not throw it away.
bool unusable(const fs::path& path, bool wantArray) {
    Json j;
    std::string error;
    return !readJson(path, j, error) || (wantArray ? !j.is_array() : !j.is_object());
}

// Unchanged files are left alone, so saving doesn't touch every file's timestamp. A file that
// could not be loaded is kept beside the new one, as "<name>.bak".
bool writeIfChanged(const fs::path& path, const std::string& text, bool isArray) {
    std::ifstream file(path, std::ios::binary);
    if (file) {
        std::stringstream existing;
        existing << file.rdbuf();
        file.close();
        if (existing.str() == text) return true;
        if (unusable(path, isArray)) {
            fs::path backup = path;
            backup += ".bak";
            std::error_code ec;
            fs::rename(path, backup, ec);
            if (ec) {
                SD_ERROR("GameData: '{}' can't be read and can't be moved to '{}' ({}); not saved", path.string(), backup.string(), ec.message());
                return false;
            }
            SD_WARN("GameData: '{}' could not be read; kept as '{}'", path.string(), backup.string());
        }
    }
    return writeFile(path, text);
}

// An id becomes a file name, so it has to be a plain one on every platform.
bool safeFileId(const std::string& id) {
    if (id.empty() || id == "." || id == "..") return false;
    if (id.front() == ' ' || id.back() == ' ' || id.back() == '.') return false;
    for (char c : id) {
        if (static_cast<unsigned char>(c) < 32) return false;
        if (std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos) return false;
    }
    return true;
}

// The .json files of a folder, sorted by name so loading is the same on every machine.
std::vector<fs::path> jsonFiles(const fs::path& dir) {
    std::vector<fs::path> files;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return files;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc) && it->path().extension() == ".json") files.push_back(it->path());
    }
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) { return a.stem().string() < b.stem().string(); });
    return files;
}

// One file per id in `dir`; .json files of ids that no longer exist are removed. Files that
// could not be loaded stay: their ids are missing from the data because of the error in them.
template <typename T> bool saveFolder(const fs::path& dir, const std::vector<T>& list, const char* what) {
    bool ok = true;
    std::error_code ec;
    std::set<std::string> written;
    for (const T& v : list) {
        if (!safeFileId(v.id)) {
            SD_ERROR("GameData: {} id '{}' can't be used as a file name; not saved", what, v.id);
            ok = false;
            continue;
        }
        if (!written.insert(v.id).second) {
            SD_ERROR("GameData: two {}s share the id '{}'; only the first is saved", what, v.id);
            ok = false;
            continue;
        }
        fs::create_directories(dir, ec);
        Json j;
        toJson(v, j);
        ok &= writeIfChanged(dir / (v.id + ".json"), pretty(j), false);
    }
    for (const fs::path& file : jsonFiles(dir)) {
        if (written.count(file.stem().string())) continue;
        if (unusable(file, false)) {
            SD_WARN("GameData: '{}' can't be read, so it was left as it is", file.string());
            continue;
        }
        fs::remove(file, ec);
        if (ec) {
            SD_ERROR("GameData: can't remove '{}': {}", file.string(), ec.message());
            ok = false;
        }
    }
    return ok;
}

void report(std::vector<std::string>* errors, const std::string& message) {
    if (errors) errors->push_back(message);
}

template <typename T> const T* findById(const std::vector<T>& list, const std::string& id) {
    for (const T& v : list)
        if (v.id == id) return &v;
    return nullptr;
}

// --- Walking every condition and action (load errors, lint) -------------------------

// fn(where, when, actions): `when` is null for sequences.
template <typename Fn> void forEachNode(const NpcDef& npc, Fn&& fn) {
    for (const DialogueNode& n : npc.talk) fn("npc '" + npc.id + "' talk '" + n.id + "'", &n.when, n.actions);
    for (size_t i = 0; i < npc.show.size(); ++i)
        fn("npc '" + npc.id + "' show '" + npc.show[i].node.id + "'", &npc.show[i].node.when, npc.show[i].node.actions);
}

void conditionErrors(const GameData& data, std::vector<std::string>& out) {
    for (const NpcDef& npc : data.npcs) {
        forEachNode(npc, [&](const std::string& where, const Condition* when, const ActionList&) {
            if (!when->valid()) out.push_back(where + ": condition \"" + when->source() + "\": " + when->error());
        });
    }
}

} // namespace

// --- JSON ---------------------------------------------------------------------------

void toJson(const ItemDef& v, nlohmann::ordered_json& out) {
    out = Json::object();
    out["id"] = v.id;
    out["name"] = v.name;
    if (!v.examine.empty()) out["examine"] = v.examine;
    out["color"] = toJson(v.color);
    if (v.dot != vec3(0.0f)) out["dot"] = toJson(v.dot);
    if (!v.icon.empty()) out["icon"] = v.icon;
}

bool fromJson(const nlohmann::ordered_json& in, ItemDef& out, std::string* error) {
    if (!in.is_object()) {
        append(error, "an item must be a JSON object");
        return false;
    }
    ItemDef v;
    v.id = getString(in, "id");
    v.name = getString(in, "name");
    v.examine = getString(in, "examine");
    v.icon = getString(in, "icon");
    bool ok = true;
    if (auto it = in.find("color"); it != in.end() && !fromJson(*it, v.color)) {
        append(error, "item '" + v.id + "': 'color' must be [r, g, b]");
        ok = false;
    }
    if (auto it = in.find("dot"); it != in.end() && !fromJson(*it, v.dot)) {
        append(error, "item '" + v.id + "': 'dot' must be [r, g, b]");
        ok = false;
    }
    out = std::move(v);
    return ok;
}

void toJson(const NpcDef& v, nlohmann::ordered_json& out) {
    out = Json::object();
    out["id"] = v.id;
    out["name"] = v.name;
    out["color"] = toJson(v.color);
    if (!v.blip.empty()) out["blip"] = v.blip;
    out["charsPerSecond"] = toJson(v.charsPerSecond);
    Json talk = Json::array();
    for (const DialogueNode& n : v.talk) {
        Json j = Json::object();
        nodeToJson(n, j);
        talk.push_back(std::move(j));
    }
    out["talk"] = std::move(talk);
    Json show = Json::array();
    for (const ShowRule& r : v.show) {
        Json j = Json::object();
        j["items"] = r.items;
        nodeToJson(r.node, j);
        show.push_back(std::move(j));
    }
    out["show"] = std::move(show);
    if (!v.fallback.empty()) out["fallback"] = v.fallback;
    if (!v.fallbackId.empty()) out["fallbackId"] = v.fallbackId;
}

// Keeps everything that parses: a bad node or action is reported and skipped.
bool fromJson(const nlohmann::ordered_json& in, NpcDef& out, std::string* error) {
    if (!in.is_object()) {
        append(error, "an npc must be a JSON object");
        return false;
    }
    NpcDef v;
    bool ok = true;
    v.id = getString(in, "id");
    v.name = getString(in, "name");
    v.blip = getString(in, "blip");
    v.fallback = getString(in, "fallback");
    v.fallbackId = getString(in, "fallbackId");
    if (auto it = in.find("color"); it != in.end() && !fromJson(*it, v.color)) {
        append(error, "'color' must be [r, g, b]");
        ok = false;
    }
    if (auto it = in.find("charsPerSecond"); it != in.end() && !fromJson(*it, v.charsPerSecond)) {
        append(error, "'charsPerSecond' must be a number");
        ok = false;
    }
    if (auto it = in.find("talk"); it != in.end()) {
        if (!it->is_array()) {
            append(error, "'talk' must be a list");
            ok = false;
        } else {
            for (const Json& j : *it) {
                DialogueNode n;
                std::string e;
                bool nodeOk = nodeFromJson(j, n, &e);
                if (!nodeOk) append(error, "talk " + e);
                ok &= nodeOk;
                if (j.is_object()) v.talk.push_back(std::move(n));
            }
        }
    }
    if (auto it = in.find("show"); it != in.end()) {
        if (!it->is_array()) {
            append(error, "'show' must be a list");
            ok = false;
        } else {
            for (const Json& j : *it) {
                ShowRule r;
                std::string e;
                bool ruleOk = nodeFromJson(j, r.node, &e);
                if (j.is_object()) {
                    if (auto items = j.find("items"); items != j.end() && !readStrings(*items, r.items)) {
                        append(&e, "'" + r.node.id + "': 'items' must be a list of strings");
                        ruleOk = false;
                    }
                }
                if (!ruleOk) append(error, "show " + e);
                ok &= ruleOk;
                if (j.is_object()) v.show.push_back(std::move(r));
            }
        }
    }
    out = std::move(v);
    return ok;
}

void toJson(const Sequence& v, nlohmann::ordered_json& out) {
    out = Json::object();
    out["id"] = v.id;
    if (!v.notes.empty()) out["notes"] = v.notes;
    Json actions;
    toJson(v.actions, actions);
    out["actions"] = std::move(actions);
}

bool fromJson(const nlohmann::ordered_json& in, Sequence& out, std::string* error) {
    if (!in.is_object()) {
        append(error, "a sequence must be a JSON object");
        return false;
    }
    Sequence v;
    bool ok = true;
    v.id = getString(in, "id");
    v.notes = getString(in, "notes");
    if (auto it = in.find("actions"); it != in.end()) ok = fromJson(*it, v.actions, error);
    out = std::move(v);
    return ok;
}

// --- GameData -----------------------------------------------------------------------

const ItemDef* GameData::findItem(const std::string& id) const { return findById(items, id); }
const NpcDef* GameData::findNpc(const std::string& id) const { return findById(npcs, id); }
NpcDef* GameData::findNpc(const std::string& id) { return const_cast<NpcDef*>(findById(npcs, id)); }
const Sequence* GameData::findSequence(const std::string& id) const { return findById(sequences, id); }
Sequence* GameData::findSequence(const std::string& id) { return const_cast<Sequence*>(findById(sequences, id)); }

void GameData::toJson(nlohmann::ordered_json& out) const {
    out = Json::object();
    Json itemList = Json::array(), npcList = Json::array(), sequenceList = Json::array();
    for (const ItemDef& v : items) {
        Json j;
        sd::toJson(v, j);
        itemList.push_back(std::move(j));
    }
    for (const NpcDef& v : npcs) {
        Json j;
        sd::toJson(v, j);
        npcList.push_back(std::move(j));
    }
    for (const Sequence& v : sequences) {
        Json j;
        sd::toJson(v, j);
        sequenceList.push_back(std::move(j));
    }
    out["items"] = std::move(itemList);
    out["npcs"] = std::move(npcList);
    out["sequences"] = std::move(sequenceList);
}

namespace {
template <typename T>
bool listFromJson(const Json& in, const char* key, const char* what, std::vector<T>& out, std::vector<std::string>* errors) {
    auto it = in.find(key);
    if (it == in.end()) return true;
    if (!it->is_array()) {
        report(errors, std::string("'") + key + "' must be a list");
        return false;
    }
    bool ok = true;
    for (const Json& j : *it) {
        T v;
        std::string e;
        bool itemOk = fromJson(j, v, &e);
        if (!itemOk) report(errors, std::string(what) + " '" + v.id + "': " + e);
        ok &= itemOk;
        if (j.is_object()) out.push_back(std::move(v));
    }
    return ok;
}
} // namespace

bool GameData::fromJson(const nlohmann::ordered_json& in, std::vector<std::string>* errors) {
    items.clear();
    npcs.clear();
    sequences.clear();
    if (!in.is_object()) {
        report(errors, "game data must be a JSON object");
        return false;
    }
    bool ok = true;
    ok &= listFromJson(in, "items", "item", items, errors);
    ok &= listFromJson(in, "npcs", "npc", npcs, errors);
    ok &= listFromJson(in, "sequences", "sequence", sequences, errors);
    if (errors) conditionErrors(*this, *errors);
    return ok;
}

bool GameData::load(const std::filesystem::path& root, std::vector<std::string>* errors) {
    items.clear();
    npcs.clear();
    sequences.clear();
    bool ok = true;
    const fs::path dir = root / "data";
    std::error_code ec;

    if (fs::path file = dir / "items.json"; fs::exists(file, ec)) {
        Json j;
        std::string e;
        if (!readJson(file, j, e)) {
            report(errors, "data/items.json: " + e);
            ok = false;
        } else if (!j.is_array()) {
            report(errors, "data/items.json: must be a list of items");
            ok = false;
        } else {
            for (const Json& item : j) {
                ItemDef v;
                std::string itemError;
                if (!sd::fromJson(item, v, &itemError)) {
                    report(errors, "data/items.json: " + itemError);
                    ok = false;
                }
                if (item.is_object()) items.push_back(std::move(v));
            }
        }
    }

    // The file name is the id (a copied or renamed file becomes its own npc), and
    // files are read in name order, so the lists come back sorted by id.
    auto loadFolder = [&](const char* folder, auto& list) {
        for (const fs::path& file : jsonFiles(dir / folder)) {
            std::string label = std::string("data/") + folder + "/" + file.filename().string();
            Json j;
            std::string e;
            if (!readJson(file, j, e)) {
                report(errors, label + ": " + e);
                ok = false;
                continue;
            }
            typename std::remove_reference_t<decltype(list)>::value_type v;
            if (!sd::fromJson(j, v, &e)) {
                report(errors, label + ": " + e);
                ok = false;
                if (!j.is_object()) continue;
            }
            v.id = file.stem().string();
            list.push_back(std::move(v));
        }
    };
    loadFolder("npcs", npcs);
    loadFolder("sequences", sequences);

    if (errors) conditionErrors(*this, *errors);
    return ok;
}

bool GameData::save(const std::filesystem::path& root) const {
    const fs::path dir = root / "data";
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        SD_ERROR("GameData: can't create '{}': {}", dir.string(), ec.message());
        return false;
    }
    bool ok = true;
    Json itemList = Json::array();
    for (const ItemDef& v : items) {
        Json j;
        sd::toJson(v, j);
        itemList.push_back(std::move(j));
    }
    ok &= writeIfChanged(dir / "items.json", pretty(itemList), true);
    ok &= saveFolder(dir / "npcs", npcs, "npc");
    ok &= saveFolder(dir / "sequences", sequences, "sequence");
    return ok;
}

std::vector<std::string> GameData::lint() const {
    std::vector<std::string> out;

    auto duplicates = [&](const auto& list, const char* what) {
        std::set<std::string> seen, reported;
        for (const auto& v : list) {
            if (v.id.empty()) out.push_back(std::string(what) + " without an id");
            else if (!seen.insert(v.id).second && reported.insert(v.id).second)
                out.push_back(std::string("duplicate ") + what + " id '" + v.id + "'");
        }
    };
    duplicates(items, "item");
    duplicates(npcs, "npc");
    duplicates(sequences, "sequence");
    for (const NpcDef& npc : npcs)
        if (!npc.id.empty() && !safeFileId(npc.id)) out.push_back("npc id '" + npc.id + "' can't be used as a file name");
    for (const Sequence& s : sequences)
        if (!s.id.empty() && !safeFileId(s.id)) out.push_back("sequence id '" + s.id + "' can't be used as a file name");

    auto checkItem = [&](const std::string& where, const std::string& id) {
        if (!findItem(id)) out.push_back(where + ": unknown item '" + id + "'");
    };
    auto checkActions = [&](const std::string& where, const ActionList& actions) {
        for (size_t i = 0; i < actions.size(); ++i) {
            const Action& a = actions[i];
            std::string at = where + ": action " + std::to_string(i + 1) + " (" + actionTypeName(a.type) + ")";
            switch (a.type) {
            case ActionType::Give:
            case ActionType::Take:
                checkItem(at, a.target);
                break;
            case ActionType::Swap:
                checkItem(at, a.target);
                checkItem(at, a.text);
                break;
            case ActionType::Say:
            case ActionType::Talk:
                if (!findNpc(a.target)) out.push_back(at + ": unknown npc '" + a.target + "'");
                break;
            case ActionType::PlaySequence:
                if (!findSequence(a.target)) out.push_back(at + ": unknown sequence '" + a.target + "'");
                break;
            default:
                break;
            }
        }
    };
    auto checkCondition = [&](const std::string& where, const Condition& when) {
        if (!when.valid()) {
            out.push_back(where + ": condition \"" + when.source() + "\": " + when.error());
            return;
        }
        for (const std::string& item : when.itemsUsed()) checkItem(where + ": condition", item);
    };

    for (const NpcDef& npc : npcs) {
        std::set<std::string> nodeIds;
        auto checkNodeId = [&](const std::string& where, const std::string& id) {
            if (id.empty()) out.push_back(where + ": node without an id");
            else if (!nodeIds.insert(id).second) out.push_back("npc '" + npc.id + "': duplicate node id '" + id + "'");
        };
        for (const DialogueNode& n : npc.talk) checkNodeId("npc '" + npc.id + "' talk", n.id);
        for (const ShowRule& r : npc.show) {
            checkNodeId("npc '" + npc.id + "' show", r.node.id);
            for (const std::string& item : r.items) checkItem("npc '" + npc.id + "' show '" + r.node.id + "'", item);
        }
        if (!npc.fallbackId.empty() && nodeIds.count(npc.fallbackId))
            out.push_back("npc '" + npc.id + "': fallbackId '" + npc.fallbackId + "' is also a node id");
        forEachNode(npc, [&](const std::string& where, const Condition* when, const ActionList& actions) {
            checkCondition(where, *when);
            checkActions(where, actions);
        });
    }
    for (const Sequence& s : sequences) checkActions("sequence '" + s.id + "'", s.actions);
    return out;
}

} // namespace sd
