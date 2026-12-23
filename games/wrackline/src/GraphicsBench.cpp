#include "GraphicsBench.h"
#include "RaidScene.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <numeric>

namespace wl {

namespace {

struct Moment {
    const char* name;
    int shot;
    bool raid;
};
constexpr Moment kMoments[] = {
    {"Yard, firing down the sight", 2, false},
    {"Yard, wading in the tank", 5, false},
    {"Raid, down the Flats at low water", 3, true},
    {"Raid, swimming at the bell buoy", 5, true},
    {"Raid, the Locker's rockets", 20, true},
    {"Raid, high water at the embankment", 24, true},
};
constexpr int kStill = 2, kAiming = 0; // the moments the single features are measured on

struct Feature {
    const char* name;
    int moment;
    void (*player)(GraphicsSettings&);  // what the menu can change
    void (*engine)(RenderSettings&);    // what only the engine has
};
const Feature kFeatures[] = {
    {"Everything as it is", kStill, nullptr, nullptr},
    {"No bloom", kStill, [](GraphicsSettings& g) { g.bloom = false; }, nullptr},
    {"No light shafts", kStill, [](GraphicsSettings& g) { g.lightShafts = false; }, nullptr},
    {"No rain and wet ground", kStill, [](GraphicsSettings& g) { g.weather = false; }, nullptr},
    {"A quarter of the effects", kStill, [](GraphicsSettings& g) { g.effects = 0.25f; }, nullptr},
    {"No sun shadows", kStill, nullptr, [](RenderSettings& s) { s.sunShadows = false; }},
    {"No contact shadows", kStill, nullptr, [](RenderSettings& s) { s.contactShadows = false; }},
    {"No ambient occlusion", kStill, nullptr, [](RenderSettings& s) { s.ssao = false; }},
    {"No screen reflections", kStill, nullptr, [](RenderSettings& s) { s.ssr = false; }},
    {"No reflection probe", kStill, nullptr, [](RenderSettings& s) { s.reflectionProbe = false; }},
    {"No crisp filters", kStill, nullptr, [](RenderSettings& s) { s.crisp = false; }},
    {"Motion blur on", kStill, [](GraphicsSettings& g) { g.motionBlur = true; }, nullptr},
    {"Picture size 75%", kStill, [](GraphicsSettings& g) { g.renderScale = 0.75f; }, nullptr},
    {"Picture size 50%", kStill, [](GraphicsSettings& g) { g.renderScale = 0.5f; }, nullptr},
    {"Everything as it is, again", kStill, nullptr, nullptr}, // how far the machine drifted meanwhile
    {"Aiming, as it is", kAiming, nullptr, nullptr},
    {"Aiming, focus blur on", kAiming, [](GraphicsSettings& g) { g.focusBlur = true; }, nullptr},
};

struct Job {
    int moment = 0;
    Quality quality = Quality::High;
    const Feature* feature = nullptr;
};

std::vector<Job> jobsFor(const BenchOptions& o) {
    std::vector<Quality> qualities = o.qualities;
    if (qualities.empty()) qualities = {Quality::Low, Quality::Medium, Quality::High, Quality::Ultra};
    std::vector<Job> jobs;
    for (const Quality q : qualities)
        for (int m = 0; m < static_cast<int>(std::size(kMoments)); ++m) jobs.push_back({m, q, nullptr});
    if (o.features) { // at High, or at the only one asked for
        const Quality q = qualities.size() == 1 ? qualities.front() : Quality::High;
        for (const Feature& f : kFeatures) jobs.push_back({f.moment, q, &f});
    }
    return jobs;
}

std::unique_ptr<Scene> sceneOf(const Job& job) {
    const Moment& m = kMoments[job.moment];
    const GraphicsSettings g = withQuality({}, job.quality);
    if (m.raid) return std::make_unique<RaidScene>(RaidOptions{.shot = m.shot, .graphics = g});
    return std::make_unique<YardScene>(Options{.shot = m.shot, .graphics = g});
}

std::string line(const char* format, auto... values) {
    char text[256];
    std::snprintf(text, sizeof(text), format, values...);
    return text;
}
double wide(float v) { return static_cast<double>(v); }
float perSecond(float ms) { return ms > 0.0f ? 1000.0f / ms : 0.0f; }
double rounded(float ms) { return std::round(static_cast<double>(ms) * 1000.0) / 1000.0; }

class GraphicsBench : public AppLayer {
public:
    explicit GraphicsBench(BenchOptions o) : m_options(std::move(o)), m_jobs(jobsFor(m_options)) {}

    void onAttach(Application& app) override { m_app = &app; }

    // Nobody plays: only closing the window, or Esc, gets through, and what there is so far is written.
    bool onEvent(SDL_Event& e) override {
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) m_stop = true;
        if (e.type == SDL_EVENT_QUIT && !m_done) finish(true); // no frame follows
        return true;
    }

    void onFrame(float) override {
        const u64 now = SDL_GetPerformanceCounter();
        const float ms = static_cast<float>(static_cast<double>(now - m_last) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()));
        m_last = now;
        if (m_done) return;
        if (m_stop) return finish(true);
        if (m_waiting) { // the scene changes at the end of a frame
            m_waiting = false;
            return;
        }
        const int at = m_frame++;
        if (at == 0) return begin();
        if (at == m_options.warmUp && m_jobs[m_job].feature) m_app->setSimulationPaused(true); // from here on only the feature may change
        Renderer& r = m_app->renderer();
        const int plain = m_options.warmUp + m_options.frames, settle = 8;
        if (at > m_options.warmUp && at <= plain) m_times.ms.push_back(ms); // the frame before this one was drawn all by itself
        if (at == plain) {
            if (r.stats().renderSize.x <= 0) {
                SD_ERROR("bench-graphics: nothing is drawn. The window has to be there and may not be minimised (no --hidden).");
                m_done = true;
                return m_app->quit(1);
            }
            result().frameMs = m_times.average();
            result().lowMs = m_times.low();
            result().stats = r.stats();
            r.setGpuTiming(timesPasses()); // from here on the frames themselves are a little slower
        }
        if (at >= plain && software()) {
            if (!timesPasses()) return next();
            SDL_WaitForGPUIdle(m_app->gpu().handle());
        }
        if (at > plain + settle) {
            const GpuFrameTiming& gpu = r.gpuFrameTiming();
            if (gpu.frame != 0 && gpu.frame != m_gpuFrame) {
                m_gpuFrame = gpu.frame;
                ++m_gpuFrames;
                result().gpuMs += gpu.gpuMs;
                for (const auto& pass : gpu.passes) {
                    auto& all = result().passes;
                    const auto same = std::find_if(all.begin(), all.end(), [&](const auto& p) { return p.first == pass.name; });
                    if (same == all.end()) all.emplace_back(pass.name, pass.gpuMs);
                    else same->second += pass.gpuMs;
                }
            }
        }
        if (at >= plain + settle + std::max(m_options.frames / 2, 1)) next();
    }

private:
    BenchResult& result() { return m_results.back(); }

    // The scene of the job is there.
    void begin() {
        const Job& job = m_jobs[m_job];
        const Feature* f = job.feature;
        m_results.push_back({.moment = kMoments[job.moment].name, .feature = f ? f->name : "", .quality = job.quality});
        m_times.ms.clear();
        m_gpuFrames = 0;
        auto* scene = dynamic_cast<YardScene*>(m_app->scene());
        if (!scene) return;
        GraphicsSettings g = withQuality({}, job.quality);
        if (f && f->player) f->player(g);
        scene->setGraphics(g);
        if (f && f->engine) f->engine(m_app->renderer().settings());
        const std::string what = line("WRACKLINE measures: %d of %d, ", static_cast<int>(m_job) + 1, static_cast<int>(m_jobs.size())) + qualityName(job.quality) + ", " + result().moment + (f ? std::string(", ") + f->name : "");
        m_app->window().setTitle(what);
        SD_INFO("{}", what);
    }

    void next() {
        Renderer& r = m_app->renderer();
        const float n = static_cast<float>(std::max(m_gpuFrames, 1));
        result().gpuMs /= n;
        for (auto& pass : result().passes) pass.second /= n;
        r.setGpuTiming(false);
        m_gpuFrame = 0;
        m_frame = 0;
        const Job before = m_jobs[m_job];
        if (++m_job == m_jobs.size()) return finish(false);
        write(true); // as far as it is: a driver that gives up later takes nothing away
        const Job& now = m_jobs[m_job];
        const bool same = before.feature && now.feature && before.moment == now.moment;
        if (same) return;
        if (fullUp()) {
            SD_WARN("bench-graphics: the processor's Vulkan has no room for another scene. Measure one --quality at a time here.");
            return finish(true);
        }
        m_app->setSimulationPaused(false);
        m_app->setScene(sceneOf(now));
        m_waiting = true;
    }

    std::string gpuText(const char* key) const { return SDL_GetStringProperty(SDL_GetGPUDeviceProperties(m_app->gpu().handle()), key, ""); }
    bool software() const {
        const std::string gpu = gpuText(SDL_PROP_GPU_DEVICE_NAME_STRING);
        return gpu.find("llvmpipe") != std::string::npos || gpu.find("SwiftShader") != std::string::npos || gpu.find("Basic Render") != std::string::npos;
    }

    // SDL keeps every descriptor set a submission ever needed. That is nothing to a graphics card, but the processor's
    // Vulkan maps each into memory, Linux allows a program 65530 of those, and beyond that it crashes. So there only
    // the single features, which come last, are timed by pass (each pass is a submission of its own then) ...
    bool timesPasses() const { return m_jobs[m_job].feature || !software(); }
    // ... and it ends in time: another scene takes up to ten thousand.
    bool fullUp() const {
        if (!software()) return false;
        std::ifstream maps("/proc/self/maps"); // not there on other systems
        return std::count(std::istreambuf_iterator<char>(maps), std::istreambuf_iterator<char>(), '\n') > 54000;
    }

    // The table and the JSON of what there is so far.
    bool write(bool stopped) {
        BenchMachine m;
        m.gpu = gpuText(SDL_PROP_GPU_DEVICE_NAME_STRING);
        m.driver = gpuText(SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING);
        for (const char* key : {SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING})
            if (const std::string more = gpuText(key); !more.empty()) m.driver += (m.driver.empty() ? "" : ", ") + more;
        m.backend = m_app->gpu().backendName();
        m.system = std::string(SDL_GetPlatform()) + line(", %d GB of memory", SDL_GetSystemRAM() / 1024);
        m.cores = SDL_GetNumLogicalCPUCores();
        m.width = m_app->renderer().frameSize().x;
        m.height = m_app->renderer().frameSize().y;
        m.frames = m_options.frames;
        m.software = software();
        m.stopped = stopped;

        m_table = benchTable(m, m_results);
        const std::string json = benchJson(m, m_results).dump(2) + "\n";
        const auto save = [&](const std::string& to) {
            return SDL_SaveFile(to.c_str(), m_table.data(), m_table.size()) && SDL_SaveFile(beside(to).c_str(), json.data(), json.size());
        };
        if (save(m_options.file)) return true;
        char* pref = SDL_GetPrefPath(m_app->config().orgName.c_str(), m_app->config().appName.c_str()); // that was a folder nobody may write to
        if (!pref) return false;
        const std::string instead = std::string(pref) + "wrackline-bench.txt";
        SDL_free(pref);
        if (!save(instead)) return false;
        m_options.file = instead;
        return true;
    }
    static std::string beside(const std::string& name) {
        const size_t dot = name.find_last_of('.'), slash = name.find_last_of("/\\");
        return (dot == std::string::npos || (slash != std::string::npos && dot < slash) ? name : name.substr(0, dot)) + ".json";
    }

    void finish(bool stopped) {
        m_done = true;
        if (stopped && !m_results.empty() && result().frameMs <= 0.0f) m_results.pop_back();
        else if (stopped && m_frame > 0 && !m_results.empty()) result().gpuMs = 0.0f, result().passes.clear(); // half measured
        const bool ok = write(stopped);
        SD_INFO("\n{}", m_table);
        if (ok) SD_INFO("bench-graphics: written to {} and {}", m_options.file, beside(m_options.file));
        else SD_ERROR("bench-graphics: {} can't be written: {}", m_options.file, SDL_GetError());
        m_app->quit(ok ? 0 : 1);
    }

    BenchOptions m_options;
    std::vector<Job> m_jobs;
    std::vector<BenchResult> m_results;
    FrameTimes m_times;
    std::string m_table;
    Application* m_app = nullptr;
    size_t m_job = 0;
    int m_frame = 0, m_gpuFrames = 0;
    u64 m_last = 0, m_gpuFrame = 0;
    bool m_waiting = false, m_stop = false, m_done = false;
};

} // namespace

float FrameTimes::average() const { return ms.empty() ? 0.0f : static_cast<float>(std::accumulate(ms.begin(), ms.end(), 0.0) / static_cast<double>(ms.size())); }

float FrameTimes::low() const {
    if (ms.empty()) return 0.0f;
    std::vector<float> slowest = ms;
    std::sort(slowest.begin(), slowest.end(), std::greater<>());
    slowest.resize(std::max<size_t>((slowest.size() + 50) / 100, 1));
    return static_cast<float>(std::accumulate(slowest.begin(), slowest.end(), 0.0) / static_cast<double>(slowest.size()));
}

std::string benchTable(const BenchMachine& m, const std::vector<BenchResult>& results) {
    std::string t = "WRACKLINE, what a frame costs\n\n";
    t += "Graphics card  " + (m.gpu.empty() ? "unknown" : m.gpu) + "\nDriver         " + m.driver + "\nThrough        " + m.backend + "\nMachine        " + m.system + line(", %d threads", m.cores) + "\n";
    t += line("Window         %d x %d, no vsync, %d frame%s each\n", m.width, m.height, m.frames, m.frames == 1 ? "" : "s");
    if (m.software) t += "\nNO GRAPHICS CARD: the processor drew this. Only how the numbers compare means anything.\n";
    if (m.stopped) t += m.software ? "\nStopped before its end. Without a graphics card, measure one --quality at a time.\n" : "\nStopped before its end.\n";
    t += "\nms: thousandths of a second; 16.7 is 60 frames a second. \"1% low\": the slowest hundredth of the frames.\n"
         "\"Card\": the graphics card alone. Where it is far below the frame, the processor or the screen sets the pace.\n";

    const auto passes = [&](const std::vector<const BenchResult*>& rows) { // one line per pass, one column per row
        std::vector<std::string> names;
        for (const BenchResult* r : rows)
            for (const auto& p : r->passes)
                if (std::find(names.begin(), names.end(), p.first) == names.end()) names.push_back(p.first);
        if (names.empty()) return;
        t += "\n  Card, ms a pass   ";
        for (size_t i = 0; i < rows.size(); ++i) t += line("%9s", line("(%d)", static_cast<int>(i) + 1).c_str());
        t += "\n";
        for (const std::string& name : names) {
            t += line("  %-18s", name.c_str());
            for (const BenchResult* r : rows) {
                const auto p = std::find_if(r->passes.begin(), r->passes.end(), [&](const auto& v) { return v.first == name; });
                t += p == r->passes.end() ? line("%9s", "-") : line("%9.3f", wide(p->second));
            }
            t += "\n";
        }
    };
    for (int q = 0; q < kQualities; ++q) {
        std::vector<const BenchResult*> rows;
        for (const BenchResult& r : results)
            if (r.feature.empty() && static_cast<int>(r.quality) == q) rows.push_back(&r);
        if (rows.empty()) continue;
        t += std::string("\n\n") + qualityName(static_cast<Quality>(q)) + line(", drawn at %d x %d\n", rows.front()->stats.renderSize.x, rows.front()->stats.renderSize.y);
        t += line("  %-40s%9s%9s%9s%9s%8s%8s%8s%11s%10s\n", "", "frame ms", "1% low", "a second", "card ms", "draws", "shadow", "probe", "triangles", "particles");
        for (size_t i = 0; i < rows.size(); ++i) {
            const BenchResult& r = *rows[i];
            t += line("  %-40s%9.2f%9.2f%9.0f%9s%8u%8u%8u%11u%10u\n", (line("(%d) ", static_cast<int>(i) + 1) + r.moment).c_str(), wide(r.frameMs), wide(r.lowMs), wide(perSecond(r.frameMs)), r.gpuMs > 0.0f ? line("%.2f", wide(r.gpuMs)).c_str() : "-", r.stats.drawCalls,
                      r.stats.shadowDraws, r.stats.probeDraws, r.stats.triangles, r.stats.particles);
        }
        passes(rows);
    }
    const BenchResult* as = nullptr;
    for (const BenchResult& r : results) {
        if (r.feature.empty()) continue;
        if (!as || as->moment != r.moment) {
            as = &r;
            t += "\n\nOne thing changed at a time, " + std::string(qualityName(r.quality)) + ": " + r.moment + ", held still\n";
            t += line("  %-30s%9s%9s%9s%12s%12s\n", "", "frame ms", "1% low", "card ms", "frame +/-", "card +/-");
        }
        t += line("  %-30s%9.2f%9.2f%9.2f%+12.2f%+12.2f\n", r.feature.c_str(), wide(r.frameMs), wide(r.lowMs), wide(r.gpuMs), wide(r.frameMs - as->frameMs), wide(r.gpuMs - as->gpuMs));
    }
    if (m.software) { // the moments above have none there
        std::vector<const BenchResult*> rows;
        std::string names;
        for (const BenchResult& r : results)
            if (!r.feature.empty() && (rows.empty() || rows.back()->moment != r.moment)) rows.push_back(&r), names += line("\n  (%d) ", static_cast<int>(rows.size())) + r.moment;
        if (!rows.empty()) t += "\n" + names + "\n";
        passes(rows);
    }
    return t;
}

Json benchJson(const BenchMachine& m, const std::vector<BenchResult>& results) {
    Json j;
    j["version"] = 1;
    j["gpu"] = m.gpu, j["driver"] = m.driver, j["backend"] = m.backend, j["system"] = m.system, j["threads"] = m.cores;
    j["width"] = m.width, j["height"] = m.height, j["frames"] = m.frames, j["software"] = m.software, j["stopped"] = m.stopped;
    j["results"] = Json::array();
    for (const BenchResult& r : results) {
        Json o;
        o["moment"] = r.moment;
        if (!r.feature.empty()) o["feature"] = r.feature;
        o["quality"] = qualityName(r.quality);
        o["frameMs"] = rounded(r.frameMs), o["low1Ms"] = rounded(r.lowMs), o["cardMs"] = rounded(r.gpuMs);
        o["renderWidth"] = r.stats.renderSize.x, o["renderHeight"] = r.stats.renderSize.y;
        o["draws"] = r.stats.drawCalls, o["shadowDraws"] = r.stats.shadowDraws, o["probeDraws"] = r.stats.probeDraws;
        o["triangles"] = r.stats.triangles, o["instances"] = r.stats.instances, o["particles"] = r.stats.particles, o["particleDraws"] = r.stats.particleDraws;
        o["passes"] = Json::object();
        for (const auto& [name, ms] : r.passes) o["passes"][name] = rounded(ms);
        j["results"].push_back(std::move(o));
    }
    return j;
}

std::unique_ptr<AppLayer> makeGraphicsBench(BenchOptions options) { return std::make_unique<GraphicsBench>(std::move(options)); }
std::unique_ptr<Scene> firstBenchScene(const BenchOptions& options) { return sceneOf(jobsFor(options).front()); }

} // namespace wl
