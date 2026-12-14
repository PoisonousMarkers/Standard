// Luau script workflow: see ScriptTools.h.
#include "ScriptTools.h"
#include "Theme.h"
#include "scripting/ScriptEngine.h"
#include <SDL3/SDL_misc.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

std::string g_lastCommand;
bool g_dryRun = false;

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool isScriptFile(const std::string& name) { return assetKind(name) == AssetKind::Script; }

// A Luau identifier from a file name: "door opener" -> "DoorOpener".
std::string identifierFrom(const std::string& name) {
    std::string out;
    bool upper = true;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '_') {
            out += upper ? static_cast<char>(std::toupper(u)) : c;
            upper = false;
        } else {
            upper = true;
        }
    }
    if (out.empty()) out = "Script";
    if (std::isdigit(static_cast<unsigned char>(out[0]))) out = "Script" + out;
    return out;
}

i64 modifiedTime(const std::string& path) {
    std::error_code ec;
    const auto t = fs::last_write_time(path, ec);
    return ec ? 0 : static_cast<i64>(t.time_since_epoch().count());
}

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Script files of the project (project-relative), rescanned every couple of seconds.
const std::vector<std::string>& projectScripts(Editor& ed) {
    static std::vector<std::string> files;
    static double scanned = -10.0;
    static std::string project;
    if (nowSeconds() - scanned < 2.0 && project == ed.projectDir()) return files;
    scanned = nowSeconds();
    project = ed.projectDir();
    files.clear();
    std::error_code ec;
    for (fs::recursive_directory_iterator it(ed.projectDir(), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name[0] == '.') { // .thumbs, .trash, .git
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(ec) && isScriptFile(name)) files.push_back(ed.assetRelative(it->path().generic_string()));
    }
    std::sort(files.begin(), files.end());
    return files;
}

// What the inspector shows about a script file: the functions it defines (by its text).
struct ScriptInfo {
    i64 stamp = -1;
    bool exists = false;
    std::vector<std::string> functions;
};
const ScriptInfo& scriptInfo(Editor& ed, const std::string& rel) {
    static std::unordered_map<std::string, ScriptInfo> cache;
    ScriptInfo& info = cache[rel];
    const std::string abs = ed.assetAbsolute(rel);
    const i64 stamp = modifiedTime(abs);
    if (stamp != info.stamp) {
        info.stamp = stamp;
        std::error_code ec;
        info.exists = !rel.empty() && fs::is_regular_file(abs, ec);
        info.functions = info.exists ? scriptFunctions(readFile(abs)) : std::vector<std::string>{};
    }
    return info;
}

// Sets Script.path on every target as one undo step.
void assignScript(Editor& ed, const std::vector<Entity>& targets, const std::string& rel) {
    World& w = ed.world();
    ed.recordUndo("Set Script");
    for (Entity e : targets)
        if (Script* s = w.tryGet<Script>(e)) s->path = rel;
    ed.markDirty();
}

// --- Inspector row ---------------------------------------------------------------------------

void drawScriptRow(Editor& ed, const std::vector<Entity>& targets, void* component) {
    Script& script = *static_cast<Script*>(component);
    const bool icons = theme::fonts().icons;
    const theme::Palette& pal = theme::palette();
    const ImGuiStyle& style = ImGui::GetStyle();

    const char* newLabel = icons ? ICON_FA_FILE_CIRCLE_PLUS "##new" : "New##new";
    const char* openLabel = icons ? ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "##open" : "Open##open";
    const float button = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - 2.0f * (button + style.ItemInnerSpacing.x)));
    const std::string preview = script.path.empty() ? std::string("(none)") : script.path;
    if (ImGui::BeginCombo("##script", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable("(none)", script.path.empty()) && !script.path.empty()) assignScript(ed, targets, {});
        const std::vector<std::string>& files = projectScripts(ed);
        for (const std::string& f : files)
            if (ImGui::Selectable(f.c_str(), f == script.path) && f != script.path) assignScript(ed, targets, f);
        if (files.empty()) ImGui::TextDisabled("No .luau files in the project yet");
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Luau file run on the entity (drag one here from the Assets panel)");
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload, ImGuiDragDropFlags_AcceptBeforeDelivery)) {
            const std::string rel(static_cast<const char*>(p->Data));
            if (!isScriptFile(rel)) ImGui::SetTooltip("Only .luau scripts go here");
            else if (p->IsDelivery()) assignScript(ed, targets, rel);
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
    if (ImGui::Button(newLabel, ImVec2(button, 0.0f))) {
        ImGui::OpenPopup("new_script");
    }
    ImGui::SetItemTooltip("New Script... (from a template, in the project's scripts folder)");
    ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
    ImGui::BeginDisabled(script.path.empty());
    if (ImGui::Button(openLabel, ImVec2(button, 0.0f))) openInExternalEditor(ed, script.path, 1);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Open in the script editor (Preferences > Script editor)");

    if (ImGui::BeginPopup("new_script")) {
        static std::string name;
        if (ImGui::IsWindowAppearing()) {
            name = identifierFrom(ed.entityLabel(targets.front()));
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::TextUnformatted("New Script");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        const bool enter = ImGui::InputText("##name", &name, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextDisabled("scripts/%s.luau", identifierFrom(name).c_str());
        if (ImGui::Button("Create and Assign") || enter) {
            newScriptFor(ed, targets, name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // Status: the file, the functions it defines, and (while playing) how its instance runs.
    if (script.path.empty()) {
        ImGui::TextDisabled("No script. Pick one, drop one here, or create one with %s.", icons ? ICON_FA_FILE_CIRCLE_PLUS : "New");
        return;
    }
    const ScriptInfo& info = scriptInfo(ed, script.path);
    if (!info.exists) {
        ImGui::PushStyleColor(ImGuiCol_Text, pal.error);
        ImGui::TextWrapped("%s  File not found: %s", icons ? ICON_FA_TRIANGLE_EXCLAMATION : "!", script.path.c_str());
        ImGui::PopStyleColor();
        return;
    }
    std::string defines;
    for (const std::string& f : info.functions) defines += (defines.empty() ? "" : ", ") + f;
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::TextWrapped("Functions: %s", defines.empty() ? "(none found)" : defines.c_str());
    ImGui::PopStyleColor();
    if (ed.playing()) {
        if (ScriptEngine* engine = &ed.app().scene()->scripts()) {
            const Entity e = targets.front();
            if (engine->failed(e)) {
                ImGui::PushStyleColor(ImGuiCol_Text, pal.error);
                ImGui::TextWrapped("%s  Stopped by an error until the file is saved again (see the Console)", icons ? ICON_FA_TRIANGLE_EXCLAMATION : "!");
                ImGui::PopStyleColor();
            } else if (engine->hasInstance(e)) {
                ImGui::PushStyleColor(ImGuiCol_Text, pal.success);
                ImGui::TextUnformatted(icons ? ICON_FA_CIRCLE_CHECK "  Running" : "Running");
                ImGui::PopStyleColor();
            }
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, pal.textFaint);
        ImGui::TextWrapped("Keep the entity's state on self (set it in start). Saving the file checks it now and hot-reloads it while playing.");
        ImGui::PopStyleColor();
    }
}

} // namespace

std::vector<std::string> scriptFunctions(const std::string& source) {
    std::vector<std::string> out;
    size_t at = 0;
    while ((at = source.find("function ", at)) != std::string::npos) {
        const bool lineStart = at == 0 || source[at - 1] == '\n' || source[at - 1] == ' ' || source[at - 1] == '\t';
        at += 9;
        if (!lineStart) continue;
        size_t i = at;
        while (i < source.size() && (std::isalnum(static_cast<unsigned char>(source[i])) || source[i] == '_')) ++i;
        if (i >= source.size() || (source[i] != '.' && source[i] != ':') || i == at) continue;
        const size_t nameStart = ++i;
        while (i < source.size() && (std::isalnum(static_cast<unsigned char>(source[i])) || source[i] == '_')) ++i;
        if (i > nameStart && i < source.size() && source[i] == '(') {
            std::string name = source.substr(nameStart, i - nameStart);
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
    }
    return out;
}

std::string scriptTemplate(const std::string& name) {
    const std::string id = identifierFrom(name);
    return "-- " + id + ".luau: runs on every entity with a Script component that points here.\n"
           "-- Every function is optional: delete the ones you don't need. `self` belongs to one\n"
           "-- entity (self.entity is its handle); keep the entity's state in it.\n"
           "local " + id + " = {}\n"
           "\n"
           "-- Once, before the entity's first update. Hot reload keeps self's data and runs\n"
           "-- start again, so write defaults as `self.x = self.x or value`.\n"
           "function " + id + ".start(self)\n"
           "    self.speed = self.speed or 1\n"
           "end\n"
           "\n"
           "-- Every fixed step (60 Hz): gameplay, forces, velocities.\n"
           "function " + id + ".fixedUpdate(self, dt)\n"
           "end\n"
           "\n"
           "-- Every rendered frame.\n"
           "function " + id + ".update(self, dt)\n"
           "end\n"
           "\n"
           "-- A physics contact began or ended: event = {type = \"begin\" | \"end\", point, normal, speed}.\n"
           "function " + id + ".onContact(self, other, event)\n"
           "end\n"
           "\n"
           "-- The entity was destroyed or lost its Script.\n"
           "function " + id + ".destroy(self)\n"
           "end\n"
           "\n"
           "return " + id + "\n";
}

std::string createScript(Editor& ed, const std::string& folder, const std::string& name) {
    std::string dir = folder.empty() ? ed.projectDir() + "scripts" : ed.assetAbsolute(folder);
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string id = identifierFrom(name);
    std::string path;
    for (int i = 0; i < 1000; ++i) {
        path = dir + "/" + id + (i ? std::to_string(i) : std::string()) + kScriptExtension;
        if (!fs::exists(path, ec)) break;
    }
    std::ofstream out(path, std::ios::binary);
    if (!out || !(out << scriptTemplate(fs::path(path).stem().string()))) {
        SD_ERROR("Could not write the script {}", path);
        ed.notify("Could not create " + path, NotifyKind::Error);
        return {};
    }
    out.close();
    const std::string rel = ed.assetRelative(fs::path(path).generic_string());
    SD_INFO("Created script {}", rel);
    return rel;
}

std::string newScriptFor(Editor& ed, const std::vector<Entity>& targets, const std::string& name) {
    const std::string rel = createScript(ed, {}, name);
    if (rel.empty()) return {};
    if (!targets.empty()) assignScript(ed, targets, rel);
    ed.notify("Created " + rel, NotifyKind::Success);
    return rel;
}

const std::string& lastExternalCommand() { return g_lastCommand; }
void setExternalEditorDryRun(bool dryRun) { g_dryRun = dryRun; }

bool openInExternalEditor(Editor& ed, const std::string& path, int line) {
    std::string abs = ed.assetAbsolute(path);
    std::error_code ec;
    if (!fs::is_regular_file(abs, ec)) {
        ed.notify("Can't open " + path + ": the file doesn't exist", NotifyKind::Warning);
        return false;
    }
    abs = fs::absolute(abs, ec).make_preferred().string();
    const std::string& tmpl = ed.prefs().externalEditor;
    if (tmpl.empty()) {
        // The system's default app for the file type (no line numbers).
        std::string url = "file://";
        if (!abs.empty() && abs[0] != '/') url += "/";
        url += fs::path(abs).generic_string();
        g_lastCommand = "open " + url;
        if (g_dryRun) return true;
        if (!SDL_OpenURL(url.c_str())) {
            ed.notify("Could not open " + path + ": " + SDL_GetError(), NotifyKind::Error);
            return false;
        }
        return true;
    }
    std::string cmd = tmpl;
    auto replaceAll = [&](const std::string& key, const std::string& value) {
        for (size_t at = cmd.find(key); at != std::string::npos; at = cmd.find(key, at + value.size())) cmd.replace(at, key.size(), value);
    };
    const bool hasFile = cmd.find("{file}") != std::string::npos;
    replaceAll("{file}", "\"" + abs + "\"");
    replaceAll("{line}", std::to_string(std::max(line, 1)));
    if (!hasFile) cmd += " \"" + abs + "\"";
    g_lastCommand = cmd;
    if (g_dryRun) return true;
#ifdef _WIN32
    const std::string run = "start \"\" " + cmd;
#else
    const std::string run = "(" + cmd + ") >/dev/null 2>&1 &";
#endif
    if (std::system(run.c_str()) != 0) {
        ed.notify("The script editor command failed: " + cmd, NotifyKind::Error);
        return false;
    }
    return true;
}

bool checkScript(Editor& ed, const std::string& path, std::string* error) {
    const std::string source = readFile(ed.assetAbsolute(path));
    if (source.empty() && !fs::exists(ed.assetAbsolute(path))) {
        if (error) *error = path + ": file not found";
        return false;
    }
    // A scratch scene: its own World, physics and Luau state, gone when the check is done.
    Scene scratch;
    ScriptEngine& engine = scratch.scripts();
    const bool ok = engine.run(source, path);
    if (!ok && error) *error = engine.lastError();
    return ok;
}

void updateScriptTools(Editor& ed) {
    static double lastPoll = 0.0;
    static std::unordered_map<std::string, i64> stamps; // script (relative) -> modification time last seen
    static u64 lastSeq = 0;
    static bool started = false;

    // Hot reload messages of the running game -> toasts.
    {
        std::vector<std::pair<NotifyKind, std::string>> toasts;
        {
            std::lock_guard lock(capturedLogMutex());
            const std::deque<LogLine>& lines = capturedLog();
            if (!started) {
                started = true;
                lastSeq = lines.empty() ? 0 : lines.back().seq;
            }
            std::string lastError;
            for (const LogLine& l : lines) {
                if (l.seq <= lastSeq || l.source != "Script") continue;
                if (l.level >= 4) lastError = l.text;
                if (l.text.rfind("reloaded ", 0) == 0) toasts.push_back({NotifyKind::Success, "Script " + l.text});
                else if (l.text.find(": reload failed") != std::string::npos)
                    toasts.push_back({NotifyKind::Error, "Script reload failed: " + (lastError.empty() ? l.text : lastError)});
            }
            if (!lines.empty()) lastSeq = std::max(lastSeq, lines.back().seq);
        }
        for (auto& [kind, text] : toasts) ed.notify(text, kind);
    }

    // Edit mode: check the scene's scripts when their files change.
    if (ed.playing()) return;
    const double now = nowSeconds();
    if (now - lastPoll < 0.5) return;
    lastPoll = now;
    std::vector<std::string> used;
    for (auto [e, s] : ed.world().view<Script>().each()) {
        (void)e;
        if (!s.path.empty() && std::find(used.begin(), used.end(), s.path) == used.end()) used.push_back(s.path);
    }
    for (const std::string& rel : used) {
        const i64 stamp = modifiedTime(ed.assetAbsolute(rel));
        auto it = stamps.find(rel);
        if (it == stamps.end()) {
            stamps[rel] = stamp; // first sight: remember, don't check
            continue;
        }
        if (it->second == stamp) continue;
        it->second = stamp;
        std::string error;
        if (checkScript(ed, rel, &error)) ed.notify("Script OK: " + rel, NotifyKind::Success);
        else ed.notify("Script error: " + error, NotifyKind::Error);
    }
}

void registerScriptInspector() {
    registerFieldGroupWidget("Script", {.label = "Script",
                                        .tooltip = "Luau file run on the entity while playing (relative to the project folder)",
                                        .fields = {"Path"},
                                        .draw = drawScriptRow});
}

} // namespace sd::editor
