#pragma once
// Build dialog: builds a CMake game target in a background process, streams its output
// into the dialog and the Console (source "Build"), and copies what the game needs to
// run (the executable, shaders/, the project's data as assets/) into an output folder.
//
// The process runs on a worker thread (SDL's process API, stdout + stderr through one
// pipe); the UI polls it once per frame, so the editor never waits for it.
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct SDL_Process;

namespace sd::editor {

class Editor;

// One step of a build: a process to run (args[0] is the program), or work done in the
// editor process on the worker thread (copying files). `work` gets a log function and
// the cancel flag, and returns false on failure.
struct BuildStep {
    std::string title;
    std::vector<std::string> args = {};
    std::string workingDir = {};
    std::function<bool(const std::function<void(const std::string&)>& log, const std::atomic<bool>& cancel)> work = {};
};

class BuildRunner {
public:
    enum class State { Idle, Running, Succeeded, Failed, Cancelled };
    ~BuildRunner();

    // Starts the steps on a worker thread; false if a build is already running.
    bool start(std::vector<BuildStep> steps);
    void cancel();   // kills the running process; the remaining steps are skipped
    void wait();     // joins the worker (shutdown, tests)
    State state() const { return m_state.load(); }
    bool running() const { return state() == State::Running; }
    // Output lines since the last call (main thread).
    std::vector<std::string> takeLines();
    int exitCode() const { return m_exitCode.load(); }
    std::string currentStep() const;
    double seconds() const; // since start (until finished)

private:
    void run(std::vector<BuildStep> steps);
    void push(const std::string& line);
    bool runProcess(const BuildStep& step);

    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::vector<std::string> m_lines;
    std::string m_step;
    SDL_Process* m_process = nullptr; // guarded by m_mutex (cancel kills it)
    std::atomic<State> m_state{State::Idle};
    std::atomic<bool> m_cancel{false};
    std::atomic<int> m_exitCode{0};
    double m_start = 0.0, m_end = 0.0;
};

// What the dialog builds.
struct BuildConfig {
    std::string buildDir;    // the CMake build folder (default: the one the editor was built in)
    std::string target;      // "sandbox", "editor"...
    std::string config = "Debug";
    std::string outputDir;   // "" = <source>/dist/<target>-<config>
    bool copyProjectData = true; // also the project folder (scenes, data, project.json...) into <output>/assets
    bool cleanOutput = false;
};

BuildRunner& buildRunner();
BuildConfig& buildConfig();
// Executable targets of the build folder (from build.ninja; a fixed list for other generators).
std::vector<std::string> buildTargets(const std::string& buildDir, bool includeTools = false);
// Starts the configured build (configure if needed, build, copy). False if it can't start.
bool startBuild(Editor& ed);
// Runs any command through the dialog (shown in it and the Console), e.g. for tests.
bool startBuildCommand(Editor& ed, const std::vector<std::vector<std::string>>& commands, const std::string& title);
// Every frame: moves new output into the dialog's log and the Console, toasts the result.
void updateBuild(Editor& ed);
void shutdownBuild();
// The dialog's log as it shows it (for tests).
const std::vector<std::string>& buildLog();

} // namespace sd::editor
