#include "BuildDialog.h"
#include "Editor.h"
#include "Theme.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

std::string quoteArgs(const std::vector<std::string>& args) {
    std::string out;
    for (const std::string& a : args) {
        if (!out.empty()) out += ' ';
        out += a.find_first_of(" \t\"") == std::string::npos ? a : "\"" + a + "\"";
    }
    return out;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A value from CMakeCache.txt ("CMAKE_GENERATOR:INTERNAL=Ninja" -> "Ninja").
std::string cacheValue(const std::string& buildDir, const std::string& key) {
    std::ifstream f(fs::path(buildDir) / "CMakeCache.txt");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind(key + ":", 0) != 0) continue;
        const size_t eq = line.find('=');
        if (eq != std::string::npos) return line.substr(eq + 1);
    }
    return {};
}

bool multiConfig(const std::string& generator) {
    return generator.find("Multi-Config") != std::string::npos || generator.find("Visual Studio") != std::string::npos ||
           generator.find("Xcode") != std::string::npos;
}

// The build folder the editor runs from: <build>/bin/editor -> <build>.
std::string defaultBuildDir() {
    const char* base = SDL_GetBasePath();
    if (!base) return {};
    fs::path p = fs::path(base);
    for (int i = 0; i < 3 && !p.empty(); ++i) {
        std::error_code ec;
        if (fs::exists(p / "CMakeCache.txt", ec)) return p.lexically_normal().generic_string();
        const fs::path parent = p.parent_path();
        if (parent == p) break;
        p = parent;
        if (p.filename().empty()) p = p.parent_path(); // trailing slash
    }
    return {};
}

std::string exeName(const std::string& target) {
#ifdef _WIN32
    return target + ".exe";
#else
    return target;
#endif
}

// Copies a folder (recursively), logging each top-level item. Skips editor-only files.
bool copyTree(const fs::path& from, const fs::path& to, const std::function<void(const std::string&)>& log, const std::atomic<bool>& cancel) {
    std::error_code ec;
    fs::create_directories(to, ec);
    size_t files = 0;
    for (auto it = fs::recursive_directory_iterator(from, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec || cancel.load()) return !ec && !cancel.load();
        const fs::path rel = it->path().lexically_relative(from);
        const std::string name = it->path().filename().string();
        if (name.find(".autosave.") != std::string::npos || name == "editor_prefs.json" || name == "editor_layout.ini") continue;
        if (it->is_directory(ec)) {
            if (name == ".thumbs" || name == ".trash" || name == ".git") {
                it.disable_recursion_pending(); // editor caches, not game data
                continue;
            }
            fs::create_directories(to / rel, ec);
            continue;
        }
        fs::copy_file(it->path(), to / rel, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            log("error: could not copy " + it->path().generic_string() + ": " + ec.message());
            return false;
        }
        ++files;
    }
    log("  copied " + std::to_string(files) + " files to " + to.generic_string());
    return true;
}

std::shared_ptr<spdlog::logger> buildLogger() {
    static std::shared_ptr<spdlog::logger> logger = [] {
        auto def = spdlog::default_logger();
        auto l = std::make_shared<spdlog::logger>("Build", def->sinks().begin(), def->sinks().end());
        l->set_level(spdlog::level::trace);
        return l;
    }();
    return logger;
}

struct DialogState {
    std::vector<std::string> log;
    bool autoScroll = true;
    bool scrollToEnd = false;
    std::string title;          // what is running / ran
    std::string outputDir;      // of the last build that copied files
    std::string executable;     // in outputDir
    float progress = -1.0f;     // ninja's [n/m], -1 unknown
    bool includeTools = false;
    std::vector<std::string> targets;
    std::string targetsFor;     // build dir the target list was read from
    BuildRunner::State reported = BuildRunner::State::Idle;
};
DialogState& dialog() {
    static DialogState d;
    return d;
}

} // namespace

// ---------------------------------------------------------------------------
// BuildRunner
// ---------------------------------------------------------------------------

BuildRunner::~BuildRunner() {
    cancel();
    wait();
}

bool BuildRunner::start(std::vector<BuildStep> steps) {
    if (running()) return false;
    wait();
    {
        std::lock_guard lock(m_mutex);
        m_lines.clear();
        m_step.clear();
    }
    m_cancel = false;
    m_exitCode = 0;
    m_start = nowSeconds();
    m_end = 0.0;
    m_state = State::Running;
    m_thread = std::thread([this, s = std::move(steps)]() mutable { run(std::move(s)); });
    return true;
}

void BuildRunner::cancel() {
    if (!running()) return;
    m_cancel = true;
    std::lock_guard lock(m_mutex);
    if (m_process) SDL_KillProcess(m_process, false);
}

void BuildRunner::wait() {
    if (m_thread.joinable()) m_thread.join();
}

std::vector<std::string> BuildRunner::takeLines() {
    std::lock_guard lock(m_mutex);
    std::vector<std::string> out;
    out.swap(m_lines);
    return out;
}

std::string BuildRunner::currentStep() const {
    std::lock_guard lock(m_mutex);
    return m_step;
}

double BuildRunner::seconds() const { return (m_end > 0.0 ? m_end : nowSeconds()) - m_start; }

void BuildRunner::push(const std::string& line) {
    std::lock_guard lock(m_mutex);
    m_lines.push_back(line);
}

bool BuildRunner::runProcess(const BuildStep& step) {
    std::vector<const char*> argv;
    for (const std::string& a : step.args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    if (!step.workingDir.empty()) SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, step.workingDir.c_str());
    SDL_Process* proc = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!proc) {
        push("error: could not start " + step.args.front() + ": " + SDL_GetError());
        m_exitCode = -1;
        return false;
    }
    {
        std::lock_guard lock(m_mutex);
        m_process = proc;
    }
    if (m_cancel) SDL_KillProcess(proc, false); // cancelled while starting

    // Read until the pipe closes, splitting into lines (\r\n and progress \r too).
    SDL_IOStream* out = SDL_GetProcessOutput(proc);
    std::string pending;
    char buf[4096];
    while (out) {
        const size_t n = SDL_ReadIO(out, buf, sizeof(buf));
        if (n == 0) {
            if (SDL_GetIOStatus(out) == SDL_IO_STATUS_NOT_READY) {
                SDL_Delay(5);
                continue;
            }
            break; // EOF or error
        }
        pending.append(buf, n);
        size_t start = 0;
        for (size_t i = 0; i < pending.size(); ++i) {
            if (pending[i] != '\n' && pending[i] != '\r') continue;
            if (i > start) push(pending.substr(start, i - start));
            start = i + 1;
        }
        pending.erase(0, start);
    }
    if (!pending.empty()) push(pending);
    int code = 0;
    SDL_WaitProcess(proc, true, &code);
    {
        std::lock_guard lock(m_mutex);
        m_process = nullptr;
    }
    SDL_DestroyProcess(proc);
    m_exitCode = code;
    return code == 0;
}

void BuildRunner::run(std::vector<BuildStep> steps) {
    bool ok = true;
    for (const BuildStep& step : steps) {
        if (m_cancel) break;
        {
            std::lock_guard lock(m_mutex);
            m_step = step.title;
        }
        if (step.args.empty()) push("> " + step.title);
        else if (step.title == step.args.front()) push("> " + quoteArgs(step.args));
        else push("> " + step.title + ": " + quoteArgs(step.args));
        if (!step.args.empty()) ok = runProcess(step);
        else if (step.work) ok = step.work([this](const std::string& l) { push(l); }, m_cancel);
        if (!ok) {
            if (!m_cancel) push("error: step '" + step.title + "' failed" + (step.args.empty() ? "" : " (exit code " + std::to_string(m_exitCode.load()) + ")"));
            break;
        }
    }
    m_end = nowSeconds();
    m_state = m_cancel ? State::Cancelled : ok ? State::Succeeded : State::Failed;
}

// ---------------------------------------------------------------------------
// Build configuration
// ---------------------------------------------------------------------------

BuildRunner& buildRunner() {
    static BuildRunner runner;
    return runner;
}

BuildConfig& buildConfig() {
    static BuildConfig config = [] {
        BuildConfig c;
        c.buildDir = defaultBuildDir();
        const std::string type = c.buildDir.empty() ? std::string() : cacheValue(c.buildDir, "CMAKE_BUILD_TYPE");
        if (!type.empty()) c.config = type;
        return c;
    }();
    return config;
}

const std::vector<std::string>& buildLog() { return dialog().log; }

std::vector<std::string> buildTargets(const std::string& buildDir, bool includeTools) {
    std::vector<std::string> out;
    std::ifstream f(fs::path(buildDir) / "build.ninja");
    std::string line;
    const std::string marker = "CXX_EXECUTABLE_LINKER__";
    while (f && std::getline(f, line)) {
        if (line.rfind("build ", 0) != 0) continue;
        const size_t at = line.find(marker);
        if (at == std::string::npos) continue;
        std::string rest = line.substr(at + marker.size());
        const size_t end = rest.find_first_of(" \t");
        if (end != std::string::npos) rest.resize(end);
        // "<target>_<Config>": drop the config suffix.
        if (const size_t us = rest.rfind('_'); us != std::string::npos) rest.resize(us);
        if (std::find(out.begin(), out.end(), rest) == out.end()) out.push_back(rest);
    }
    if (out.empty()) out = {"sandbox", "editor"}; // another generator: the known targets
    if (!includeTools)
        out.erase(std::remove_if(out.begin(), out.end(),
                                 [](const std::string& t) {
                                     return t.find("test") != std::string::npos || t.find("bench") != std::string::npos ||
                                            t.find("mcp") != std::string::npos;
                                 }),
                  out.end());
    // Games first, the editor last.
    std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return (a == "editor") < (b == "editor"); });
    return out;
}

namespace {
std::string defaultOutputDir(const BuildConfig& c) {
    const std::string source = cacheValue(c.buildDir, "CMAKE_HOME_DIRECTORY");
    const fs::path root = source.empty() ? fs::path(c.buildDir).parent_path() : fs::path(source);
    return (root / "dist" / (c.target + "-" + lower(c.config))).generic_string();
}

void beginRun(const std::string& title) {
    DialogState& d = dialog();
    d.log.clear();
    d.title = title;
    d.progress = -1.0f;
    d.scrollToEnd = true;
    d.reported = BuildRunner::State::Running;
}
} // namespace

bool startBuildCommand(Editor& ed, const std::vector<std::vector<std::string>>& commands, const std::string& title) {
    std::vector<BuildStep> steps;
    for (const auto& c : commands)
        if (!c.empty()) steps.push_back({c.front(), c, {}, {}});
    if (steps.empty() || buildRunner().running()) return false;
    beginRun(title);
    dialog().executable.clear();
    buildLogger()->info("{}", title);
    (void)ed;
    return buildRunner().start(std::move(steps));
}

bool startBuild(Editor& ed) {
    BuildConfig& c = buildConfig();
    if (buildRunner().running()) return false;
    std::error_code ec;
    if (c.buildDir.empty() || !fs::exists(fs::path(c.buildDir) / "CMakeCache.txt", ec)) {
        ed.notify("No CMake build folder (CMakeCache.txt) at " + (c.buildDir.empty() ? std::string("<none>") : c.buildDir), NotifyKind::Error);
        return false;
    }
    if (c.target.empty()) {
        ed.notify("Pick a target to build", NotifyKind::Warning);
        return false;
    }
    std::string cmake = cacheValue(c.buildDir, "CMAKE_COMMAND");
    if (cmake.empty()) cmake = "cmake";
    const std::string generator = cacheValue(c.buildDir, "CMAKE_GENERATOR");
    const std::string source = cacheValue(c.buildDir, "CMAKE_HOME_DIRECTORY");
    const std::string type = cacheValue(c.buildDir, "CMAKE_BUILD_TYPE");
    const bool multi = multiConfig(generator);

    std::vector<BuildStep> steps;
    std::string buildDir = c.buildDir;
    if (!multi && lower(type) != lower(c.config)) {
        // A single-config generator builds one config per folder: use (and configure once) a sibling folder.
        buildDir = c.buildDir + "-" + lower(c.config);
        if (!fs::exists(fs::path(buildDir) / "CMakeCache.txt", ec))
            steps.push_back({"Configure " + c.config, {cmake, "-S", source, "-B", buildDir, "-G", generator, "-DCMAKE_BUILD_TYPE=" + c.config,
                                                       "-DSD_BUILD_TESTS=OFF", "-DSD_BUILD_BENCH=OFF"}, {}, {}});
    }
    steps.push_back({"Build " + c.target + " (" + c.config + ")",
                     {cmake, "--build", buildDir, "--target", c.target, "--config", c.config, "--parallel"}, {}, {}});

    const fs::path bin = multi ? fs::path(buildDir) / "bin" / c.config : fs::path(buildDir) / "bin";
    const fs::path out = c.outputDir.empty() ? fs::path(defaultOutputDir(c)) : fs::path(c.outputDir);
    const std::string target = c.target, projectDir = ed.projectDir();
    const bool copyProject = c.copyProjectData, clean = c.cleanOutput;
    steps.push_back({"Copy files to " + out.generic_string(), {}, {},
                     [=](const std::function<void(const std::string&)>& log, const std::atomic<bool>& cancel) {
                         std::error_code e;
                         if (clean) fs::remove_all(out, e);
                         fs::create_directories(out, e);
                         const fs::path exe = bin / exeName(target);
                         if (!fs::exists(exe, e)) {
                             log("error: " + exe.generic_string() + " was not built");
                             return false;
                         }
                         fs::copy_file(exe, out / exeName(target), fs::copy_options::overwrite_existing, e);
                         if (e) {
                             log("error: could not copy the executable: " + e.message());
                             return false;
                         }
                         log("  " + exeName(target));
                         for (const char* dir : {"shaders", "fonts"}) {
                             if (std::string(dir) == "fonts" && target != "editor") continue;
                             if (fs::exists(bin / dir, e) && !copyTree(bin / dir, out / dir, log, cancel)) return false;
                         }
                         // The game reads its data from <exe>/assets (assets::root()): the build's own assets
                         // (copied there by the target's POST_BUILD step), then the project's data on top.
                         if (fs::exists(bin / "assets", e) && !copyTree(bin / "assets", out / "assets", log, cancel)) return false;
                         if (copyProject && fs::exists(projectDir, e) && !copyTree(projectDir, out / "assets", log, cancel)) return false;
                         log("Standalone folder ready: " + out.generic_string());
                         return true;
                     }});
    beginRun("Build " + c.target + " (" + c.config + ")");
    dialog().outputDir = out.generic_string();
    dialog().executable = (out / exeName(target)).generic_string();
    buildLogger()->info("Build {} ({}) -> {}", c.target, c.config, out.generic_string());
    return buildRunner().start(std::move(steps));
}

void updateBuild(Editor& ed) {
    DialogState& d = dialog();
    BuildRunner& r = buildRunner();
    for (std::string& line : r.takeLines()) {
        // Ninja progress "[12/670] Building ..." drives the progress bar.
        int a = 0, b = 0;
        if (std::sscanf(line.c_str(), "[%d/%d]", &a, &b) == 2 && b > 0) d.progress = static_cast<float>(a) / static_cast<float>(b);
        const std::string l = lower(line);
        auto logger = buildLogger();
        if (l.find("error") != std::string::npos && l.find("-werror") == std::string::npos) logger->error("{}", line);
        else if (l.find("warning") != std::string::npos) logger->warn("{}", line);
        else logger->info("{}", line);
        d.log.push_back(std::move(line));
        d.scrollToEnd = true;
    }
    if (d.log.size() > 20000) d.log.erase(d.log.begin(), d.log.begin() + static_cast<std::ptrdiff_t>(d.log.size() - 20000));
    const BuildRunner::State st = r.state();
    if (st != d.reported && st != BuildRunner::State::Running) {
        d.reported = st;
        char secs[32];
        std::snprintf(secs, sizeof(secs), "%.1f s", r.seconds());
        if (st == BuildRunner::State::Succeeded) {
            buildLogger()->info("{} succeeded in {}", d.title, secs);
            ed.notify(d.title + " succeeded (" + secs + ")", NotifyKind::Success);
            d.progress = 1.0f;
        } else if (st == BuildRunner::State::Failed) {
            buildLogger()->error("{} failed after {}", d.title, secs);
            ed.notify(d.title + " failed: see the Build window or the Console", NotifyKind::Error);
        } else if (st == BuildRunner::State::Cancelled) {
            buildLogger()->warn("{} cancelled", d.title);
            ed.notify(d.title + " cancelled", NotifyKind::Warning);
        }
    }
}

void shutdownBuild() {
    buildRunner().cancel();
    buildRunner().wait();
}

// ---------------------------------------------------------------------------
// Dialog
// ---------------------------------------------------------------------------

void drawBuildDialog(Editor& ed) {
    if (!ed.buildDialogVisible()) return;
    DialogState& d = dialog();
    BuildConfig& c = buildConfig();
    BuildRunner& r = buildRunner();
    const float s = uiScale();
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::round(720.0f * s), std::round(560.0f * s)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_FirstUseEver,
                            ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::Begin(kBuildWindow, &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        if (!open) ed.showBuildDialog(false);
        return;
    }
    if (!open) ed.showBuildDialog(false);

    if (d.targetsFor != c.buildDir) {
        d.targets = buildTargets(c.buildDir, d.includeTools);
        d.targetsFor = c.buildDir;
        if (c.target.empty() || std::find(d.targets.begin(), d.targets.end(), c.target) == d.targets.end())
            c.target = d.targets.empty() ? std::string() : d.targets.front();
    }
    const bool busy = r.running();
    const std::string generator = cacheValue(c.buildDir, "CMAKE_GENERATOR");
    const std::string type = cacheValue(c.buildDir, "CMAKE_BUILD_TYPE");

    // Settings
    ImGui::BeginDisabled(busy);
    if (ImGui::BeginTable("##buildcfg", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(120.0f * s));
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        auto row = [&](const char* name, const char* tip = nullptr) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name);
            if (tip) ImGui::SetItemTooltip("%s", tip);
            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-FLT_MIN);
        };
        row("Target", "Executable targets of the CMake build folder");
        ImGui::SetNextItemWidth(std::round(220.0f * s));
        if (ImGui::BeginCombo("##target", c.target.empty() ? "(none)" : c.target.c_str())) {
            for (const std::string& t : d.targets)
                if (ImGui::Selectable(t.c_str(), t == c.target)) c.target = t;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Show tools and tests", &d.includeTools)) d.targetsFor.clear();
        ImGui::SameLine();
        if (ImGui::SmallButton(icons ? ICON_FA_ARROWS_ROTATE : "Refresh")) d.targetsFor.clear();
        ImGui::SetItemTooltip("Read the target list again");

        row("Configuration");
        const char* configs[] = {"Debug", "RelWithDebInfo", "Release", "MinSizeRel"};
        for (int i = 0; i < 4; ++i) {
            if (i) ImGui::SameLine(0, 2.0f * s);
            if (ImGui::RadioButton(configs[i], c.config == configs[i])) c.config = configs[i];
        }
        if (!multiConfig(generator) && !type.empty() && lower(type) != lower(c.config)) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(p.warn, "%s builds %s only: %s builds in %s-%s (configured on first use, slow the first time).",
                               generator.c_str(), type.c_str(), c.config.c_str(), fs::path(c.buildDir).filename().string().c_str(),
                               lower(c.config).c_str());
            ImGui::PopTextWrapPos();
        }

        row("Build folder", "The CMake build folder (with CMakeCache.txt)");
        if (ImGui::InputText("##builddir", &c.buildDir, ImGuiInputTextFlags_EnterReturnsTrue)) d.targetsFor.clear();
        if (!generator.empty()) ImGui::TextDisabled("%s, %s", generator.c_str(), type.empty() ? "multi-config" : type.c_str());
        else ImGui::TextColored(p.error, "No CMakeCache.txt here");

        row("Output folder", "Where the standalone game goes: the executable, shaders/ and assets/");
        const std::string def = defaultOutputDir(c);
        ImGui::InputTextWithHint("##out", def.c_str(), &c.outputDir);

        row("Files");
        ImGui::Checkbox("Add the project's data to assets/", &c.copyProjectData);
        ImGui::SetItemTooltip("The build's own bin/assets folder is always copied. On: the project's scenes, data/, prefabs,\n"
                              "models and project.json from %s go on top of it.",
                              ed.projectDir().c_str());
        ImGui::SameLine(0, 16.0f * s);
        ImGui::Checkbox("Clean the output folder first", &c.cleanOutput);
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
    ImGui::Spacing();

    // Actions
    const ImVec2 bigBtn(std::round(120.0f * s), ImGui::GetFrameHeight() * 1.15f);
    if (!busy) {
        ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, p.accentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button(theme::label(ICON_FA_HAMMER, "Build").c_str(), bigBtn)) startBuild(ed);
        ImGui::PopStyleColor(4);
    } else if (ImGui::Button(theme::label(ICON_FA_STOP, "Cancel").c_str(), bigBtn)) {
        r.cancel();
    }
    ImGui::SameLine();
    std::error_code ec;
    const bool haveOut = !d.outputDir.empty() && fs::exists(d.outputDir, ec);
    ImGui::BeginDisabled(!haveOut);
    if (ImGui::Button(theme::label(ICON_FA_FOLDER_OPEN, "Open Output Folder").c_str(), ImVec2(0, bigBtn.y)))
        SDL_OpenURL(("file://" + d.outputDir).c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool haveExe = !busy && !d.executable.empty() && fs::exists(d.executable, ec);
    ImGui::BeginDisabled(!haveExe);
    if (ImGui::Button(theme::label(ICON_FA_PLAY, "Run").c_str(), ImVec2(0, bigBtn.y))) {
        const char* args[] = {d.executable.c_str(), nullptr};
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args));
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, d.outputDir.c_str());
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
        if (SDL_Process* proc = SDL_CreateProcessWithProperties(props)) {
            SDL_DestroyProcess(proc); // keeps running on its own
            ed.notify("Started " + fs::path(d.executable).filename().string(), NotifyKind::Info);
        } else {
            ed.notify(std::string("Could not start the game: ") + SDL_GetError(), NotifyKind::Error);
        }
        SDL_DestroyProperties(props);
    }
    ImGui::EndDisabled();
    if (!d.executable.empty()) ImGui::SetItemTooltip("%s", d.executable.c_str());

    // Status line: state, step, time, progress.
    ImGui::SameLine();
    {
        const BuildRunner::State st = r.state();
        const char* icon = st == BuildRunner::State::Running     ? ICON_FA_GEARS
                           : st == BuildRunner::State::Succeeded ? ICON_FA_CIRCLE_CHECK
                           : st == BuildRunner::State::Failed    ? ICON_FA_CIRCLE_XMARK
                           : st == BuildRunner::State::Cancelled ? ICON_FA_BAN
                                                                 : ICON_FA_HAMMER;
        const ImVec4 col = st == BuildRunner::State::Succeeded ? p.success
                           : st == BuildRunner::State::Failed  ? p.error
                           : st == BuildRunner::State::Running ? p.accent
                                                               : p.textDim;
        char text[256];
        if (st == BuildRunner::State::Idle) std::snprintf(text, sizeof(text), "Ready");
        else if (st == BuildRunner::State::Running) std::snprintf(text, sizeof(text), "%s  %.1f s", r.currentStep().c_str(), r.seconds());
        else
            std::snprintf(text, sizeof(text), "%s  %.1f s", st == BuildRunner::State::Succeeded ? "Succeeded" : st == BuildRunner::State::Failed ? "Failed" : "Cancelled",
                          r.seconds());
        const float y = ImGui::GetCursorPosY() + (bigBtn.y - ImGui::GetFontSize()) * 0.5f;
        ImGui::SetCursorPosY(y);
        if (icons) {
            ImGui::TextColored(col, "%s", icon);
            ImGui::SameLine();
            ImGui::SetCursorPosY(y);
        }
        ImGui::TextColored(st == BuildRunner::State::Idle ? p.textDim : p.text, "%s", text);
    }
    if (busy || d.progress >= 0.0f) {
        ImGui::ProgressBar(d.progress < 0.0f ? -1.0f * static_cast<float>(ImGui::GetTime()) : d.progress, ImVec2(-FLT_MIN, 4.0f * s), "");
    }

    // Log
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Output  (%zu lines, also in the Console as \"Build\")", d.log.size());
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - std::round(150.0f * s));
    ImGui::Checkbox("Auto-scroll", &d.autoScroll);
    ImGui::SameLine();
    if (ImGui::SmallButton(icons ? ICON_FA_COPY : "Copy")) {
        std::string all;
        for (const std::string& l : d.log) all += l + "\n";
        ImGui::SetClipboardText(all.c_str());
    }
    ImGui::SetItemTooltip("Copy the output");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::BeginChild("##buildlog", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    if (d.log.empty()) ImGui::TextDisabled("Build output shows up here while it runs.");
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(d.log.size()));
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const std::string& l = d.log[static_cast<size_t>(i)];
            const std::string low = lower(l);
            ImVec4 col = p.text;
            if (l.rfind("> ", 0) == 0) col = p.accent;
            else if (low.find("error") != std::string::npos) col = p.error;
            else if (low.find("warning") != std::string::npos) col = p.warn;
            else if (l.rfind("[", 0) == 0) col = p.textDim;
            ImGui::TextColored(col, "%s", l.c_str());
        }
    }
    if (d.autoScroll && d.scrollToEnd) ImGui::SetScrollHereY(1.0f);
    d.scrollToEnd = false;
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

} // namespace sd::editor
