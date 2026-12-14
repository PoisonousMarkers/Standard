// Console: an spdlog sink that keeps the last kMaxLogLines lines (any thread), and the
// Console window that lists them (like Unity's Console / Godot's Output): level toggles
// with counts, search, collapse of repeated messages, auto-scroll that pauses while the
// user looks further up, multi-selection with copy, and a details pane for the selected
// line. The status bar shows the warning / error counts (EditorUi.cpp).
#include "Editor.h"
#include "ScriptTools.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/sinks/base_sink.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace sd::editor {

namespace {

struct CaptureState {
    std::deque<LogLine> lines;
    u64 nextSeq = 1;
    u64 version = 0; // goes up with every change (new line, clear)
    LogCounts counts;
};

CaptureState& capture() {
    static CaptureState state;
    return state;
}

int levelGroup(int level) { return level >= spdlog::level::err ? 2 : level == spdlog::level::warn ? 1 : 0; }

void countLine(LogCounts& c, int level, int delta) {
    switch (levelGroup(level)) {
    case 2: c.error += delta; break;
    case 1: c.warn += delta; break;
    default: c.info += delta; break;
    }
}

std::string_view baseName(std::string_view path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

// "Editor" for the editor's files, the engine folder for the engine's ("Scene", "Render"...),
// "Game" for anything else (the game's own code, scripts).
std::string sourceOf(std::string_view file, const std::string& logger) {
    if (file.empty()) return logger.empty() || logger == "standard" ? std::string("Engine") : logger;
    std::string path(file);
    std::replace(path.begin(), path.end(), '\\', '/');
    if (path.find("/editor/src/") != std::string::npos || path.find("/editor/app/") != std::string::npos) return "Editor";
    if (const size_t at = path.find("/engine/src/"); at != std::string::npos) {
        const size_t start = at + 12, end = path.find('/', start);
        if (end != std::string::npos) {
            std::string dir = path.substr(start, end - start);
            if (!dir.empty()) dir[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(dir[0])));
            return dir;
        }
        return "Engine";
    }
    return "Game";
}

constexpr const char* kScriptPrefix = "[script] ";

// "scripts/door.luau:12: message" -> scripts/door.luau, 12. Also "path: message" (line 0).
void parseScriptLocation(const std::string& text, std::string& path, int& line) {
    path.clear();
    line = 0;
    for (const char* ext : {".luau:", ".lua:"}) {
        const size_t at = text.find(ext);
        if (at == std::string::npos) continue;
        const size_t end = at + std::strlen(ext) - 1; // the colon
        const std::string candidate = text.substr(0, end);
        if (candidate.empty() || candidate.find_first_of(" \t\n\"'") != std::string::npos) return;
        path = candidate;
        size_t i = end + 1;
        int n = 0;
        bool digits = false;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
            n = n * 10 + (text[i] - '0');
            digits = true;
            ++i;
        }
        if (digits && i < text.size() && text[i] == ':') line = n;
        return;
    }
}

std::string formatTime(std::chrono::system_clock::time_point t) {
    const std::time_t secs = std::chrono::system_clock::to_time_t(t);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &secs);
#else
    localtime_r(&secs, &tm);
#endif
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count() % 1000;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<int>(ms));
    return buf;
}

// spdlog may call it from any thread (audio, asset loading), so everything is
// guarded by capturedLogMutex().
class CaptureSink final : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        LogLine line;
        line.level = static_cast<int>(msg.level);
        line.time = formatTime(msg.time);
        line.logger.assign(msg.logger_name.data(), msg.logger_name.size());
        line.text.assign(msg.payload.data(), msg.payload.size());
        while (!line.text.empty() && (line.text.back() == '\n' || line.text.back() == '\r')) line.text.pop_back();
        std::string_view file = msg.source.filename ? std::string_view(msg.source.filename) : std::string_view();
        line.source = sourceOf(file, line.logger);
        if (!file.empty()) line.file = std::string(baseName(file)) + ":" + std::to_string(msg.source.line);
        // Luau scripts (ScriptEngine logs "[script] ..."): the source is "Script", and the
        // file is the script and line the message names, which the console links.
        if (line.text.rfind(kScriptPrefix, 0) == 0) {
            line.text.erase(0, std::strlen(kScriptPrefix));
            line.source = "Script";
            parseScriptLocation(line.text, line.scriptPath, line.scriptLine);
            line.file = line.scriptPath.empty() ? std::string() : line.scriptPath + (line.scriptLine > 0 ? ":" + std::to_string(line.scriptLine) : "");
        }

        std::lock_guard lock(capturedLogMutex());
        CaptureState& st = capture();
        line.seq = st.nextSeq++;
        countLine(st.counts, line.level, 1);
        st.lines.push_back(std::move(line));
        while (st.lines.size() > kMaxLogLines) {
            countLine(st.counts, st.lines.front().level, -1);
            st.lines.pop_front();
        }
        ++st.version;
    }
    void flush_() override {}
};

const LogLine* findLine(const std::deque<LogLine>& lines, u64 seq) {
    if (lines.empty() || seq < lines.front().seq || seq > lines.back().seq) return nullptr;
    const LogLine& l = lines[static_cast<size_t>(seq - lines.front().seq)]; // seqs are consecutive
    return l.seq == seq ? &l : nullptr;
}

bool containsNoCase(std::string_view text, std::string_view needle) {
    if (needle.empty()) return true;
    auto it = std::search(text.begin(), text.end(), needle.begin(), needle.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    return it != text.end();
}

const char* levelLabel(int level) {
    switch (level) {
    case spdlog::level::trace: return "trace";
    case spdlog::level::debug: return "debug";
    case spdlog::level::warn: return "warning";
    case spdlog::level::err: return "error";
    case spdlog::level::critical: return "critical";
    default: return "info";
    }
}

std::string formatLine(const LogLine& l) {
    std::string out = "[" + l.time + "] [" + levelLabel(l.level) + "] " + l.source + ": " + l.text;
    return out;
}

// Rows over a locked log (the caller holds capturedLogMutex()).
std::vector<ConsoleRow> filterLocked(const std::deque<LogLine>& lines, const ConsoleFilter& f) {
    std::vector<ConsoleRow> rows;
    rows.reserve(lines.size());
    std::unordered_map<std::string, size_t> seen; // level + text -> row
    for (const LogLine& l : lines) {
        const int g = levelGroup(l.level);
        if ((g == 0 && !f.info) || (g == 1 && !f.warn) || (g == 2 && !f.error)) continue;
        if (!f.search.empty() && !containsNoCase(l.text, f.search) && !containsNoCase(l.source, f.search) &&
            !containsNoCase(l.file, f.search))
            continue;
        if (f.collapse) {
            std::string key = std::to_string(l.level);
            key += '\x1f';
            key += l.text;
            auto [it, inserted] = seen.try_emplace(std::move(key), rows.size());
            if (!inserted) {
                ConsoleRow& r = rows[it->second];
                ++r.count;
                r.lastSeq = l.seq;
                continue;
            }
        }
        rows.push_back({l.seq, l.seq, 1});
    }
    return rows;
}

// --- The panel's state ------------------------------------------------------------------

struct ConsoleState {
    ConsoleFilter filter;
    bool filterFromPrefs = false;
    // Cached rows, rebuilt when the log or the filter changes.
    std::vector<ConsoleRow> rows;
    u64 rowsVersion = ~0ull;
    ConsoleFilter rowsFilter;
    // Selection: first seq of each selected row; `anchor` for Shift+click ranges.
    std::unordered_set<u64> selected;
    u64 active = 0; // the row shown in the details pane
    u64 anchor = 0;
    // Auto-scroll: follow new lines while the list is scrolled to the bottom.
    bool follow = true;
    size_t seenRows = 0;      // rows when the user stopped following (for "N new")
    int scrollToActive = 0; // frames left to keep the active row in view (the list may not have its size yet)
    float prevScrollY = 0.0f;
    float detailsHeight = 0.0f;
};

ConsoleState& consoleState() {
    static ConsoleState state;
    return state;
}

bool sameFilter(const ConsoleFilter& a, const ConsoleFilter& b) {
    return a.info == b.info && a.warn == b.warn && a.error == b.error && a.search == b.search && a.collapse == b.collapse;
}

ImVec4 levelColor(int level) {
    const theme::Palette& p = theme::palette();
    switch (levelGroup(level)) {
    case 2: return p.error;
    case 1: return p.warn;
    default: return level < spdlog::level::info ? p.textFaint : p.text;
    }
}

const char* levelIcon(int level) {
    if (!theme::fonts().icons) return levelGroup(level) == 2 ? "E" : levelGroup(level) == 1 ? "W" : "i";
    switch (levelGroup(level)) {
    case 2: return ICON_FA_CIRCLE_EXCLAMATION;
    case 1: return ICON_FA_TRIANGLE_EXCLAMATION;
    default: return level < spdlog::level::info ? ICON_FA_BUG : ICON_FA_CIRCLE_INFO;
    }
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

// Toggle with an icon and a count: "(!) 12". Returns true when clicked.
bool levelToggle(const char* id, const char* icon, int count, bool on, const ImVec4& color, const char* tip) {
    const float s = uiScale();
    char text[64];
    std::snprintf(text, sizeof(text), "%s %d###%s", icon, count, id);
    ImGui::PushStyleColor(ImGuiCol_Button, on ? theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_FrameBg), color, 0.28f)
                                              : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered), color, on ? 0.38f : 0.15f));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? theme::palette().text : theme::palette().textFaint);
    const bool clicked = ImGui::Button(text);
    ImGui::PopStyleColor(3);
    if (on) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(a, b, theme::u32(color, 0.75f), ImGui::GetStyle().FrameRounding, 0, 1.0f * s);
    }
    ImGui::SetItemTooltip("%s", tip);
    return clicked;
}

// A flat toggle button (Collapse, Clear on Play).
bool flatToggle(const char* label, bool on, const char* tip) {
    const theme::Palette& p = theme::palette();
    ImGui::PushStyleColor(ImGuiCol_Button, on ? p.buttonOn : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? p.text : p.textDim);
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(2);
    ImGui::SetItemTooltip("%s", tip);
    return clicked;
}

std::string firstLine(const std::string& text, bool* more) {
    const size_t nl = text.find('\n');
    if (more) *more = nl != std::string::npos;
    return nl == std::string::npos ? text : text.substr(0, nl);
}

void copySelection(const ConsoleState& st, bool messageOnly) {
    std::vector<u64> seqs;
    for (const ConsoleRow& r : st.rows)
        if (st.selected.count(r.seq)) seqs.push_back(r.seq);
    if (seqs.empty() && st.active) seqs.push_back(st.active);
    if (seqs.empty()) return;
    std::string text;
    if (messageOnly) {
        std::lock_guard lock(capturedLogMutex());
        for (u64 seq : seqs)
            if (const LogLine* l = findLine(capture().lines, seq)) text += l->text + "\n";
    } else {
        text = formatLogLines(seqs);
    }
    ImGui::SetClipboardText(text.c_str());
}

} // namespace

// ---------------------------------------------------------------------------------------
// Capture API
// ---------------------------------------------------------------------------------------

std::mutex& capturedLogMutex() {
    static std::mutex m;
    return m;
}

std::deque<LogLine>& capturedLog() { return capture().lines; }

void installLogCapture() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    log::init(); // make sure the "standard" logger is the default before adding to it
    spdlog::default_logger()->sinks().push_back(std::make_shared<CaptureSink>());
}

LogCounts logCounts() {
    std::lock_guard lock(capturedLogMutex());
    return capture().counts;
}

std::vector<ConsoleRow> filterLog(const ConsoleFilter& filter) {
    std::lock_guard lock(capturedLogMutex());
    return filterLocked(capture().lines, filter);
}

ConsoleFilter& consoleFilter() { return consoleState().filter; }

namespace {
bool g_consoleFocused = false; // the log list had keyboard focus last frame
} // namespace

bool consoleHasFocus() { return g_consoleFocused; }

void consoleSelect(u64 seq) {
    ConsoleState& st = consoleState();
    st.selected.clear();
    st.active = seq;
    st.anchor = seq;
    if (seq) {
        st.selected.insert(seq);
        st.scrollToActive = 3;
        st.follow = false;
        st.seenRows = SIZE_MAX; // counted from the rows at the next draw
    }
}

std::string formatLogLines(const std::vector<u64>& seqs) {
    std::lock_guard lock(capturedLogMutex());
    std::string out;
    for (u64 seq : seqs)
        if (const LogLine* l = findLine(capture().lines, seq)) out += formatLine(*l) + "\n";
    return out;
}

void Editor::clearLog() {
    {
        std::lock_guard lock(capturedLogMutex());
        CaptureState& c = capture();
        c.lines.clear();
        c.counts = {};
        ++c.version;
    }
    ConsoleState& st = consoleState();
    st.selected.clear();
    st.active = st.anchor = 0;
    st.follow = true;
}

void Editor::showConsole() {
    panels().console = true;
    if (ImGui::GetCurrentContext()) ImGui::SetWindowFocus(kConsoleWindow);
}

// ---------------------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------------------

void drawConsole(Editor& ed) {
    if (!panels().console) {
        g_consoleFocused = false;
        return;
    }
    ConsoleState& st = consoleState();
    if (!st.filterFromPrefs) {
        st.filterFromPrefs = true;
        st.filter.collapse = ed.prefs().consoleCollapse;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * uiScale(), 4.0f * uiScale()));
    const bool visible = ImGui::Begin(kConsoleWindow, &panels().console);
    ImGui::PopStyleVar();
    if (!visible) {
        g_consoleFocused = false;
        ImGui::End();
        return;
    }
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    EditorPrefs& prefs = ed.prefs();
    const LogCounts counts = logCounts();
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

    // --- Toolbar: Clear, Collapse, Clear on Play | search | level toggles -----------------
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f * s, ImGui::GetStyle().ItemSpacing.y));
    if (ImGui::Button(icons ? ICON_FA_BAN "  Clear" : "Clear")) ed.clearLog();
    ImGui::SetItemTooltip("Clear the console  (Ctrl+L while it has focus)");
    ImGui::SameLine();
    if (flatToggle(icons ? ICON_FA_LAYER_GROUP "  Collapse" : "Collapse", st.filter.collapse,
                   "Show repeated messages once, with how often they were logged")) {
        st.filter.collapse = !st.filter.collapse;
        prefs.consoleCollapse = st.filter.collapse;
        ed.savePrefs();
    }
    ImGui::SameLine();
    if (flatToggle(icons ? ICON_FA_CIRCLE_PLAY "  Clear on Play" : "Clear on Play", prefs.consoleClearOnPlay,
                   "Clear the console every time Play starts")) {
        prefs.consoleClearOnPlay = !prefs.consoleClearOnPlay;
        ed.savePrefs();
    }
    ImGui::SameLine(0.0f, 10.0f * s);

    // Level toggles, right-aligned: measure them first.
    auto toggleWidth = [&](const char* icon, int n) {
        char t[48];
        std::snprintf(t, sizeof(t), "%s %d", icon, n);
        return ImGui::CalcTextSize(t).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    };
    const char* infoIcon = icons ? ICON_FA_CIRCLE_INFO : "i";
    const char* warnIcon = icons ? ICON_FA_TRIANGLE_EXCLAMATION : "!";
    const char* errorIcon = icons ? ICON_FA_CIRCLE_EXCLAMATION : "x";
    const float togglesW = toggleWidth(infoIcon, counts.info) + toggleWidth(warnIcon, counts.warn) + toggleWidth(errorIcon, counts.error) +
                           6.0f * s;
    {
        // Search box with a magnifier inside and a clear button (as in the asset browser).
        const float searchW = std::max(80.0f * s, right - ImGui::GetCursorScreenPos().x - togglesW - 10.0f * s);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float iconPad = icons ? ImGui::GetFontSize() + 8.0f * s : 0.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x + iconPad, ImGui::GetStyle().FramePadding.y));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * s);
        ImGui::SetNextItemWidth(searchW);
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F))
            ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##console_search", "Search messages", &st.filter.search);
        ImGui::PopStyleVar(2);
        ImGui::SetItemTooltip("Matches the message, the source and the file  (Ctrl+F)");
        if (icons)
            ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + 9.0f * s, p.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * 0.5f),
                                                theme::u32(pal.textDim), ICON_FA_MAGNIFYING_GLASS);
        if (!st.filter.search.empty()) {
            const float b = ImGui::GetFrameHeight();
            ImGui::SameLine();
            ImGui::SetCursorScreenPos(ImVec2(p.x + searchW - b, p.y));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * s);
            if (ImGui::Button(icons ? ICON_FA_XMARK "##clear_console_search" : "x##clear_console_search", ImVec2(b, b))) st.filter.search.clear();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::SetCursorScreenPos(ImVec2(p.x + searchW, p.y));
            ImGui::Dummy(ImVec2(0, 0));
        }
    }
    ImGui::SameLine(0.0f, 8.0f * s);
    ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetCursorScreenPos().x, right - togglesW), ImGui::GetCursorScreenPos().y));
    if (levelToggle("info", infoIcon, counts.info, st.filter.info, pal.accent, "Show messages (info and debug)")) st.filter.info = !st.filter.info;
    ImGui::SameLine();
    if (levelToggle("warn", warnIcon, counts.warn, st.filter.warn, pal.warn, "Show warnings")) st.filter.warn = !st.filter.warn;
    ImGui::SameLine();
    if (levelToggle("error", errorIcon, counts.error, st.filter.error, pal.error, "Show errors")) st.filter.error = !st.filter.error;
    ImGui::PopStyleVar();

    // --- Rows -------------------------------------------------------------------------------
    u64 version;
    {
        std::lock_guard lock(capturedLogMutex());
        version = capture().version;
    }
    if (version != st.rowsVersion || !sameFilter(st.filter, st.rowsFilter)) {
        st.rows = filterLog(st.filter);
        st.rowsVersion = version;
        st.rowsFilter = st.filter;
    }
    if (st.follow || st.seenRows == SIZE_MAX) st.seenRows = st.rows.size();

    // Details pane below the list when a row is selected.
    const bool showDetails = st.active != 0;
    const float splitter = 6.0f * s;
    if (st.detailsHeight <= 0.0f) st.detailsHeight = std::round(110.0f * s);
    const float avail = ImGui::GetContentRegionAvail().y;
    st.detailsHeight = std::clamp(st.detailsHeight, 50.0f * s, std::max(50.0f * s, avail - 80.0f * s));
    const float listH = showDetails ? std::max(40.0f * s, avail - st.detailsHeight - splitter) : 0.0f;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), ImGui::GetStyleColorVec4(ImGuiCol_FrameBg), 0.35f));
    ImGui::BeginChild("##log", ImVec2(0, listH), ImGuiChildFlags_Borders, ImGuiWindowFlags_None);
    ImGui::PopStyleColor();
    const bool listFocused = ImGui::IsWindowFocused();
    g_consoleFocused = listFocused;
    const ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadOuterX;
    // Columns: level icon, time, source, message, count.
    const bool collapse = st.filter.collapse;
    std::vector<u64> order; // visible order of row seqs, for Shift+click
    order.reserve(st.rows.size());
    for (const ConsoleRow& r : st.rows) order.push_back(r.seq);
    if (st.rows.empty()) {
        const char* msg = counts.info + counts.warn + counts.error == 0 ? "The console is empty" : "No messages match the filter";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        ImGui::SetCursorPos(ImVec2((ImGui::GetWindowWidth() - ts.x) * 0.5f, (ImGui::GetWindowHeight() - ts.y) * 0.45f));
        ImGui::TextDisabled("%s", msg);
    } else if (ImGui::BeginTable("##rows", collapse ? 5 : 4, tableFlags)) {
        ImGui::TableSetupColumn("lvl", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.3f);
        ImGui::TableSetupColumn("time", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00:00:00.000").x);
        ImGui::TableSetupColumn("source", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Scripting").x + 6.0f * s);
        ImGui::TableSetupColumn("message", ImGuiTableColumnFlags_WidthStretch);
        if (collapse) ImGui::TableSetupColumn("count", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("99999").x + 12.0f * s);

        std::lock_guard lock(capturedLogMutex());
        const std::deque<LogLine>& lines = capture().lines;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(st.rows.size()));
        int activeIndex = -1;
        if (st.scrollToActive)
            for (size_t i = 0; i < st.rows.size(); ++i)
                if (st.rows[i].seq == st.active) activeIndex = static_cast<int>(i);
        if (activeIndex >= 0) clipper.IncludeItemByIndex(activeIndex);
        while (clipper.Step()) {
            for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
                const ConsoleRow& row = st.rows[static_cast<size_t>(r)];
                const LogLine* first = findLine(lines, row.seq);
                const LogLine* last = findLine(lines, row.lastSeq);
                if (!first) continue;
                if (!last) last = first;
                ImGui::TableNextRow();
                ImGui::PushID(static_cast<int>(row.seq));
                const bool isSelected = st.selected.count(row.seq) != 0;
                const int group = levelGroup(first->level);
                if (group > 0 && !isSelected)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, theme::u32(group == 2 ? pal.error : pal.warn, 0.07f));

                ImGui::TableSetColumnIndex(0);
                const ImVec2 rowStart = ImGui::GetCursorScreenPos();
                ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
                if (ImGui::Selectable("##row", isSelected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                    const ImGuiIO& io = ImGui::GetIO();
                    if (io.KeyShift && st.anchor) {
                        auto a = std::find(order.begin(), order.end(), st.anchor), b = std::find(order.begin(), order.end(), row.seq);
                        if (a != order.end() && b != order.end()) {
                            if (a > b) std::swap(a, b);
                            if (!io.KeyCtrl) st.selected.clear();
                            for (auto it = a; it <= b; ++it) st.selected.insert(*it);
                        }
                    } else if (io.KeyCtrl) {
                        if (isSelected) st.selected.erase(row.seq);
                        else st.selected.insert(row.seq);
                        st.anchor = row.seq;
                    } else {
                        st.selected.clear();
                        st.selected.insert(row.seq);
                        st.anchor = row.seq;
                    }
                    st.active = row.seq;
                }
                if (!first->scriptPath.empty() && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    openInExternalEditor(ed, first->scriptPath, first->scriptLine);
                ImGui::PopStyleVar();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !isSelected) {
                    st.selected.clear();
                    st.selected.insert(row.seq);
                    st.active = st.anchor = row.seq;
                }
                if (r == activeIndex && st.scrollToActive > 0) ImGui::SetScrollHereY(0.5f);
                ImGui::SetCursorScreenPos(rowStart);
                ImGui::PushStyleColor(ImGuiCol_Text, levelColor(first->level));
                ImGui::TextUnformatted(levelIcon(first->level));
                ImGui::PopStyleColor();

                ImGui::TableSetColumnIndex(1);
                ImGui::PushStyleColor(ImGuiCol_Text, pal.textFaint);
                ImGui::TextUnformatted(last->time.c_str());
                ImGui::PopStyleColor();

                ImGui::TableSetColumnIndex(2);
                ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
                ImGui::TextUnformatted(first->source.c_str());
                ImGui::PopStyleColor();
                if (!first->file.empty()) ImGui::SetItemTooltip("%s", first->file.c_str());

                ImGui::TableSetColumnIndex(3);
                bool more = false;
                std::string head = firstLine(first->text, &more);
                // A script message starts with its file and line: a link that opens it in the
                // script editor (double-clicking the row does too).
                if (!first->scriptPath.empty() && head.rfind(first->file, 0) == 0) {
                    if (ImGui::TextLink(first->file.c_str())) openInExternalEditor(ed, first->scriptPath, first->scriptLine);
                    ImGui::SetItemTooltip("Open %s in the script editor", first->file.c_str());
                    head.erase(0, first->file.size());
                    ImGui::SameLine(0.0f, 0.0f);
                }
                ImGui::PushStyleColor(ImGuiCol_Text, group > 0 ? levelColor(first->level) : pal.text);
                ImGui::TextUnformatted(head.c_str());
                ImGui::PopStyleColor();
                if (more) {
                    ImGui::SameLine(0.0f, 6.0f * s);
                    ImGui::TextDisabled("%s", icons ? ICON_FA_ELLIPSIS : "...");
                }

                if (collapse) {
                    ImGui::TableSetColumnIndex(4);
                    if (row.count > 1) {
                        // A pill with the repeat count, right-aligned.
                        char n[16];
                        std::snprintf(n, sizeof(n), "%d", std::min(row.count, 99999));
                        const ImVec2 ts = ImGui::CalcTextSize(n);
                        const float cw = ImGui::GetContentRegionAvail().x;
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        const float h = ImGui::GetTextLineHeight();
                        const ImVec2 a(p.x + cw - ts.x - 12.0f * s, p.y), b(p.x + cw - 2.0f * s, p.y + h);
                        ImDrawList* dl = ImGui::GetWindowDrawList();
                        dl->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_FrameBgHovered), h * 0.5f);
                        dl->AddText(ImVec2(a.x + 5.0f * s, p.y), theme::u32(pal.text), n);
                        ImGui::Dummy(ImVec2(cw, h));
                    }
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    // Context menu on the list.
    if (ImGui::BeginPopupContextWindow("##log_ctx", ImGuiPopupFlags_MouseButtonRight)) {
        const bool any = !st.selected.empty() || st.active;
        if (ImGui::MenuItem(icons ? ICON_FA_COPY "  Copy" : "Copy", "Ctrl+C", false, any)) copySelection(st, false);
        if (ImGui::MenuItem("Copy Message Only", nullptr, false, any)) copySelection(st, true);
        if (ImGui::MenuItem("Select All", "Ctrl+A", false, !st.rows.empty())) {
            for (const ConsoleRow& r : st.rows) st.selected.insert(r.seq);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(icons ? ICON_FA_BAN "  Clear" : "Clear")) ed.clearLog();
        ImGui::EndPopup();
    }
    // Keyboard: copy, select all, clear, Up / Down move the selection.
    if (listFocused && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) copySelection(st, false);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A))
            for (const ConsoleRow& r : st.rows) st.selected.insert(r.seq);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L)) ed.clearLog();
        const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow), down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
        if ((up || down) && !order.empty()) {
            auto it = std::find(order.begin(), order.end(), st.active);
            if (it == order.end()) it = up ? order.end() - 1 : order.begin();
            else if (up && it != order.begin()) --it;
            else if (down && it + 1 != order.end()) ++it;
            consoleSelect(*it);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) consoleSelect(0);
    }

    // Auto-scroll: follow while at the bottom; scrolling up (wheel, scrollbar, a selection
    // further up) stops following until the list is back at the bottom.
    // New lines only make the list longer, so the scroll position going up means the user did it.
    const float scrollY = ImGui::GetScrollY(), scrollMax = ImGui::GetScrollMaxY();
    if (st.scrollToActive > 0) {
        --st.scrollToActive;
    } else {
        if (scrollY < st.prevScrollY - 0.5f) st.follow = false;
        else if (scrollY >= scrollMax - 2.0f) st.follow = true;
        if (st.follow) ImGui::SetScrollY(scrollMax + 1000.0f);
    }
    st.prevScrollY = scrollY;

    // "Jump to latest" when not following and new lines arrived.
    if (!st.follow && st.rows.size() > st.seenRows) {
        char label[64];
        std::snprintf(label, sizeof(label), "%s  %zu new", icons ? ICON_FA_ARROW_DOWN : "v", st.rows.size() - st.seenRows);
        const ImVec2 ts = ImGui::CalcTextSize(label);
        const ImVec2 bs(ts.x + 20.0f * s, ImGui::GetFrameHeight());
        ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - bs.x - 18.0f * s, ImGui::GetScrollY() + ImGui::GetWindowHeight() - bs.y - 8.0f * s));
        ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHover);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, bs.y * 0.5f);
        if (ImGui::Button(label, bs)) {
            st.follow = true;
            st.seenRows = st.rows.size();
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        ImGui::SetItemTooltip("Scroll to the newest message and follow new ones");
    }
    ImGui::EndChild();

    // --- Details pane -----------------------------------------------------------------------
    if (showDetails) {
        // Splitter: drag to resize the details pane.
        ImGui::InvisibleButton("##console_split", ImVec2(-FLT_MIN, splitter));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive()) st.detailsHeight -= ImGui::GetIO().MouseDelta.y;
        {
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
            ImGui::GetWindowDrawList()->AddLine(ImVec2(cx - 14.0f * s, cy), ImVec2(cx + 14.0f * s, cy),
                                                theme::u32(ImGui::IsItemActive() || ImGui::IsItemHovered() ? pal.textDim : pal.textFaint, 0.8f),
                                                2.0f * s);
        }
        LogLine line;
        int repeats = 1;
        bool found = false;
        {
            std::lock_guard lock(capturedLogMutex());
            if (const LogLine* l = findLine(capture().lines, st.active)) {
                line = *l;
                found = true;
            }
        }
        for (const ConsoleRow& r : st.rows)
            if (r.seq == st.active) repeats = r.count;
        ImGui::BeginChild("##details", ImVec2(0, 0), ImGuiChildFlags_Borders);
        if (!found) {
            ImGui::TextDisabled("The selected message was cleared.");
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, levelColor(line.level));
            ImGui::TextUnformatted(levelIcon(line.level));
            ImGui::SameLine();
            ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
            std::string title = levelLabel(line.level);
            title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
            ImGui::TextUnformatted(title.c_str());
            ImGui::PopFont();
            ImGui::PopStyleColor();
            std::string meta = line.time + "   " + line.source;
            if (!line.file.empty()) meta += "   " + line.file;
            if (!line.logger.empty()) meta += "   logger: " + line.logger;
            if (repeats > 1) meta += "   logged " + std::to_string(repeats) + " times";
            ImGui::SameLine(0.0f, 12.0f * s);
            ImGui::TextDisabled("%s", meta.c_str());
            if (!line.scriptPath.empty()) {
                ImGui::SameLine(0.0f, 12.0f * s);
                const std::string open = std::string(icons ? ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  " : "") + "Open " + line.file;
                if (ImGui::TextLink(open.c_str())) openInExternalEditor(ed, line.scriptPath, line.scriptLine);
                ImGui::SetItemTooltip("Open the script at this line (Preferences > Script editor)");
            }
            // Copy button on the right of the header line.
            const char* copyLabel = icons ? ICON_FA_COPY "##copy_details" : "Copy##copy_details";
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - ImGui::GetFrameHeight()));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            if (ImGui::SmallButton(copyLabel)) ImGui::SetClipboardText(line.text.c_str());
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("Copy the message");
            ImGui::Separator();
            // Read-only, selectable text: drag to select part of it, Ctrl+C copies.
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
            ImGui::InputTextMultiline("##details_text", &line.text, ImVec2(-FLT_MIN, -FLT_MIN), ImGuiInputTextFlags_ReadOnly);
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

} // namespace sd::editor
