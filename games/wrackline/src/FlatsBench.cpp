#include "FlatsBench.h"
#include "RaidScene.h"
#include "core/Profile.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

namespace wl {

namespace {
constexpr Uint16 kOurs = 0xBE7C;   // the keys and the button this presses itself
constexpr float kHitch = 2.0f;      // times the usual frame: you see it,
constexpr float kMinute = 9.0f; // of the raid: the sea is out, and every site can be walked
constexpr float kFightFrom = 16.0f; // m from the Locker
constexpr float kHitchLeast = 4.0f; // and at least so many ms more

double msNow() { return static_cast<double>(SDL_GetTicksNS()) * 1e-6; } // since the program started
std::string line(const char* format, auto... values) {
    char text[256];
    std::snprintf(text, sizeof(text), format, values...);
    return text;
}
double wide(float v) { return static_cast<double>(v); }
double rounded(double v) { return std::round(v * 1000.0) / 1000.0; }

// Waiting for the screen or the card is no work of the processor's.
bool waiting(const char* name) { return !std::strcmp(name, "Acquire swapchain"); }

struct Hitch {
    std::string where;
    int frame = 0;
    float ms = 0.0f;
    std::vector<std::pair<std::string, float>> scopes;
};

struct Stop {
    std::string name;
    vec3 at{0.0f};
    float yaw = 0.0f;
    int frames = 0;
    bool fight = false;
    std::vector<float> settling, ms, work;
    std::map<std::string, std::pair<double, float>> scopes; // sum, worst
    double draws = 0, shadows = 0, probes = 0, triangles = 0, instances = 0;
    u32 worstDraws = 0;
    float gpuMs = 0.0f;
    int gpuFrames = 0;
    std::vector<std::pair<std::string, float>> passes;
};

float middle(std::vector<float> v) {
    if (v.empty()) return 0.0f;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    return v[v.size() / 2];
}

class FlatsBench : public AppLayer {
public:
    explicit FlatsBench(FlatsBenchOptions o) : m_options(std::move(o)) {}
    void onAttach(Application& app) override { m_app = &app; }

    bool onEvent(SDL_Event& e) override {
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) m_stop = true;
        const bool key = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP;
        const bool button = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP;
        const bool ours = (key && e.key.raw == kOurs) || (button && e.button.which == kOurs);
        return e.type != SDL_EVENT_QUIT && e.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED && !ours; // nobody else plays
    }

    void onFrame(float) override {
        const double now = msNow();
        const float ms = static_cast<float>(ProfileStats::global().lastFrameMs()); // the same frame as its scopes' times
        if (m_done) return;
        auto* scene = dynamic_cast<RaidScene*>(m_app->scene());
        if (!scene) return;
        if (m_firstFrame <= 0.0 && m_frame == 1) { // this comes before a frame is drawn
            m_firstFrame = now;
            m_atFirstFrame = processMemory();
        }
        if (!m_playing) {
            if (m_frame > 0) m_loadWorst = std::max(m_loadWorst, ms);
            ++m_frame;
            if (!scene->playing()) return;
            m_playing = true;
            m_ready = now;
            m_atReady = processMemory();
            plan(*scene);
            m_frame = 0;
            enter(*scene);
            return;
        }
        if (m_stop || m_at >= m_stops.size()) return finish();
        drive(*scene);
        Stop& s = m_stops[m_at];
        const int at = m_frame++;
        const int plain = m_options.settle + s.frames;
        Renderer& r = m_app->renderer();
        if (at > 0 && at <= m_options.settle) s.settling.push_back(ms);
        if (at > m_options.settle && at <= plain) take(s, ms, at - m_options.settle);
        if (at == plain && m_options.passes) r.setGpuTiming(true);
        if (at > plain + 8) {
            const GpuFrameTiming& gpu = r.gpuFrameTiming();
            if (gpu.frame != 0 && gpu.frame != m_gpuFrame) {
                m_gpuFrame = gpu.frame;
                ++s.gpuFrames;
                s.gpuMs += gpu.gpuMs;
                for (const auto& pass : gpu.passes) {
                    const auto same = std::find_if(s.passes.begin(), s.passes.end(), [&](const auto& p) { return p.first == pass.name; });
                    if (same == s.passes.end()) s.passes.emplace_back(pass.name, pass.gpuMs);
                    else same->second += pass.gpuMs;
                }
            }
        }
        if (at < plain + (m_options.passes ? m_options.frames / 2 : 0)) return;
        r.setGpuTiming(false);
        m_frame = 0;
        ++m_at;
        if (m_at < m_stops.size()) enter(*scene);
    }

private:
    // One stop at every site: before one of its supply cases, where there is surely room to stand. And one on the open land.
    void plan(RaidScene& scene) {
        RaidGame& g = scene.game();
        g.skipAhead(kMinute * 60.0f - static_cast<float>(g.raid()->seconds()));
        const Spot start = g.ground().start();
        m_stops.push_back({.name = "Start", .at = start.position, .yaw = start.yaw});
        std::set<std::string> seen;
        for (const auto& c : g.loot().cases()) {
            const std::string site = g.ground().siteAt(c.spot.position);
            if (site.empty() || !seen.insert(site).second) continue;
            const vec3 front = glm::angleAxis(c.spot.yaw, math::kUp) * vec3(0, 0, -1);
            m_stops.push_back({.name = site, .at = c.spot.position + front * 1.5f + vec3(0, 0.05f, 0), .yaw = std::atan2(-front.x, -front.z)});
        }
        const float x = 40.0f, z = 60.0f;
        m_stops.push_back({.name = "Open land", .at = {x, g.ground().height(x, z) + 0.05f, z}, .yaw = 0.0f});
        // The Locker with the most company: rockets, blasts, smoke and pieces are what a frame has to be able to take.
        const auto& robots = scene.game().sim().robots();
        const Robot* foe = nullptr;
        size_t most = 0;
        for (const auto& a : robots) {
            if (a->kind() != RobotKind::Locker || a->dead()) continue;
            const size_t company = static_cast<size_t>(std::count_if(robots.begin(), robots.end(), [&](const auto& b) { return glm::distance(a->position(), b->position()) < 60.0f; }));
            if (company > most) foe = a.get(), most = company;
        }
        if (foe) {
            const vec3 to = foe->position() + glm::angleAxis(foe->yaw(), math::kUp) * math::kForward * kFightFrom;
            const vec3 at{to.x, g.ground().height(to.x, to.z) + 0.05f, to.z};
            m_stops.push_back({.name = "Fight", .at = at, .yaw = foe->yaw() + math::kPi, .frames = m_options.frames * 5, .fight = true});
        }
        if (!m_options.only.empty()) std::erase_if(m_stops, [&](const Stop& s) { return s.name.find(m_options.only) == std::string::npos; });
        for (Stop& s : m_stops)
            if (!s.frames) s.frames = m_options.frames;
        if (m_options.stops > 0 && m_stops.size() > static_cast<size_t>(m_options.stops)) m_stops.resize(static_cast<size_t>(m_options.stops));
    }

    void press(int key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = static_cast<SDL_Scancode>(key);
        e.key.down = down;
        e.key.raw = kOurs;
        SDL_PushEvent(&e);
    }

    void trigger(bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.which = kOurs;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = down;
        SDL_PushEvent(&e);
    }

    void enter(RaidScene& scene) {
        const Stop& s = m_stops[m_at];
        scene.game().sim().motor().teleport(s.at);
        scene.game().sim().setLook(s.yaw, -0.05f);
        const std::string what = line("WRACKLINE measures: %d of %d, ", static_cast<int>(m_at) + 1, static_cast<int>(m_stops.size())) + s.name;
        m_app->window().setTitle(what);
        SD_INFO("{}", what);
    }

    // Once round, walking on: whatever lies about comes into the picture and goes out of it.
    void drive(RaidScene& scene) {
        Sim& sim = scene.game().sim();
        sim.setHealth(100.0f);
        const Stop& s = m_stops[m_at];
        if (s.fight) return fight(sim, s);
        const float round = std::max(0.0f, static_cast<float>(m_frame - m_options.settle)) / static_cast<float>(s.frames);
        sim.setLook(s.yaw + round * math::kTau, -0.05f);
        if (m_frame == m_options.settle) press(SDL_SCANCODE_W, true);
        if (m_frame == m_options.settle + s.frames) press(SDL_SCANCODE_W, false);
    }

    // Stands and shoots at the nearest machine, always with rounds in the gun. The shots bring the others.
    void fight(Sim& sim, const Stop& s) {
        const vec3 eye = s.at + vec3(0, 1.6f, 0);
        const Robot* foe = nullptr;
        for (const auto& r : sim.robots())
            if (!r->dead() && (!foe || glm::distance(r->position(), eye) < glm::distance(foe->position(), eye))) foe = r.get();
        if (foe) {
            const vec3 to = foe->position() + vec3(0, 1.2f, 0) - eye;
            sim.setLook(std::atan2(-to.x, -to.z), std::atan2(to.y, glm::length(vec2(to.x, to.z))));
        }
        // Told in the table: a fight without shots would measure nothing.
        const int rounds = sim.guns().ammo(sim.guns().current());
        m_shots += std::max(m_rounds - rounds, 0);
        const int at = m_frame - m_options.settle;
        if (at % 180 == 0) {
            Sim::Supplies all = sim.supplies();
            for (int& n : all.guns.rounds)
                if (n > 0) n = 999;
            sim.supply(all);
            sim.takeGun(sim.guns().current());
        }
        m_rounds = sim.guns().ammo(sim.guns().current());
        if (at >= 0 && at % 12 == 0) trigger(at < s.frames);
        if (at % 12 == 9 || at == s.frames) trigger(false);
    }

    // The frame before this one: how long it took, and what its scopes took.
    void take(Stop& s, float ms, int frame) {
        const std::vector<ProfileStats::Entry> scopes = ProfileStats::global().top();
        float wait = 0.0f;
        for (const auto& e : scopes) {
            if (e.lastMs <= 0.0) continue;
            auto& [sum, worst] = s.scopes[e.name];
            sum += e.lastMs;
            worst = std::max(worst, static_cast<float>(e.lastMs));
            if (waiting(e.name)) wait += static_cast<float>(e.lastMs);
        }
        const float usual = middle(s.ms.size() < 20 ? s.settling : s.ms);
        s.ms.push_back(ms);
        s.work.push_back(std::max(ms - wait, 0.0f));
        if (usual > 0.0f && ms > usual * kHitch && ms > usual + kHitchLeast) {
            Hitch h{s.name, frame, ms, {}};
            for (const auto& e : scopes)
                if (static_cast<float>(e.lastMs) > 0.15f * ms) h.scopes.emplace_back(e.name, static_cast<float>(e.lastMs));
            std::sort(h.scopes.begin(), h.scopes.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
            m_hitches.push_back(std::move(h));
        }
        const RenderStats& r = m_app->renderer().stats();
        s.draws += r.drawCalls, s.shadows += r.shadowDraws, s.probes += r.probeDraws, s.triangles += r.triangles, s.instances += r.instances;
        s.worstDraws = std::max(s.worstDraws, r.drawCalls);
    }

    void finish() {
        m_done = true;
        FlatsBenchTotals total;
        for (Stop& s : m_stops) {
            total.add(s.ms);
            const float n = static_cast<float>(std::max(s.gpuFrames, 1));
            s.gpuMs /= n;
            for (auto& p : s.passes) p.second /= n;
        }
        std::erase_if(m_stops, [](const Stop& s) { return s.ms.empty(); });
        const std::string text = table(total);
        SD_INFO("\n{}", text);
        const Json all = json(total);
        const std::string js = all.dump(2) + "\n";
        const size_t dot = m_options.file.find_last_of('.');
        const std::string beside = m_options.file.substr(0, dot) + ".json";
        const bool ok = SDL_SaveFile(m_options.file.c_str(), text.data(), text.size()) && SDL_SaveFile(beside.c_str(), js.data(), js.size());
        if (ok) SD_INFO("bench-flats: written to {} and {}", m_options.file, beside);
        else SD_ERROR("bench-flats: {} can't be written: {}", m_options.file, SDL_GetError());
        m_app->quit(ok ? 0 : 1);
    }

    std::string gpuText(const char* key) const { return SDL_GetStringProperty(SDL_GetGPUDeviceProperties(m_app->gpu().handle()), key, ""); }

    // What the processor does in a frame, over all stops: name, mean, worst.
    std::vector<std::tuple<std::string, double, float>> work() const {
        std::map<std::string, std::pair<double, float>> all;
        double frames = 0;
        for (const Stop& s : m_stops) {
            frames += static_cast<double>(s.ms.size());
            for (const auto& [name, v] : s.scopes) all[name].first += v.first, all[name].second = std::max(all[name].second, v.second);
        }
        std::vector<std::tuple<std::string, double, float>> out;
        for (const auto& [name, v] : all) out.emplace_back(name, v.first / std::max(frames, 1.0), v.second);
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return std::get<1>(a) > std::get<1>(b); });
        return out;
    }

    std::string table(const FlatsBenchTotals& total) const {
        const Renderer& r = m_app->renderer();
        const ProcessMemory end = processMemory();
        std::string t = "WRACKLINE, a raid on the real Flats\n\n";
        t += "Graphics card  " + gpuText(SDL_PROP_GPU_DEVICE_NAME_STRING) + ", through " + m_app->gpu().backendName() + "\n";
        t += line("Machine        %s, %d GB of memory, %d threads\n", SDL_GetPlatform(), SDL_GetSystemRAM() / 1024, SDL_GetNumLogicalCPUCores());
        t += line("Window         %d x %d, drawn at %d x %d, ", r.frameSize().x, r.frameSize().y, r.stats().renderSize.x, r.stats().renderSize.y);
        t += std::string(qualityName(r.settings().quality)) + "\n";
        t += line("Measured       %zu frames in %.3f s, %.2f FPS overall\n", total.frames, total.ms * 1e-3, total.fps());
        t += line("\nLoading        first picture after %.1f s, you can play after %.1f s; slowest frame until then %.0f ms\n", m_firstFrame * 1e-3, m_ready * 1e-3, wide(m_loadWorst));
        t += line("Memory         %.0f MB at the first picture, %.0f MB when you can play, %.0f MB at the end; most ever %.0f MB\n", wide(m_atFirstFrame.now), wide(m_atReady.now), wide(end.now), wide(end.peak));
        const GpuMemory g = GpuMemory::now();
        const auto mb = [](u64 b) { return static_cast<double>(b) / 1048576.0; };
        t += line("On the card    %.0f MB: pictures %.0f, meshes %.0f, what frames are drawn in %.0f\n", mb(g.total()), mb(g.textures), mb(g.buffers), mb(g.targets));
        t += "\nms: thousandths of a second; 16.7 is 60 frames a second. \"1% low\": the slowest hundredth of the frames. \"work\": without waiting\n"
             "for the card or the screen. A hitch is a frame that takes twice as long as the usual one, and 4 ms more.\n\n";
        t += line("  %-18s%8s%8s%8s%8s%8s%8s%8s%9s%8s%8s%8s%8s%10s\n", "", "frames", "median", "mean", "1% low", "worst", "work", "card", "hitches", "draws", "most", "shadow", "probe", "triangles");
        for (const Stop& s : m_stops) {
            const double n = static_cast<double>(s.ms.size());
            const FrameTimes f{s.ms}, w{s.work};
            const auto hitches = std::count_if(m_hitches.begin(), m_hitches.end(), [&](const Hitch& h) { return h.where == s.name; });
            t += line("  %-18s%8zu%8.2f%8.2f%8.2f%8.2f%8.2f%8.2f%9d%8.0f%8u%8.0f%8.0f%10.0f\n", s.name.c_str(), s.ms.size(), wide(middle(s.ms)), wide(f.average()), wide(f.low()), wide(*std::max_element(s.ms.begin(), s.ms.end())), wide(middle(s.work)), wide(s.gpuMs),
                      static_cast<int>(hitches), s.draws / n, s.worstDraws, s.shadows / n, s.probes / n, s.triangles / n);
        }
        t += "\nWhat the processor does in a frame, ms (they lie within each other)\n";
        t += line("  %-36s%9s%9s\n", "", "mean", "worst");
        for (const auto& [name, mean, worst] : work())
            if (mean >= 0.02) t += line("  %-36s%9.3f%9.2f\n", name.c_str(), mean, wide(worst));
        t += "\nPasses on the card, ms\n";
        std::vector<std::string> names;
        for (const Stop& s : m_stops)
            for (const auto& p : s.passes)
                if (std::find(names.begin(), names.end(), p.first) == names.end()) names.push_back(p.first);
        for (const std::string& name : names) {
            t += line("  %-24s", name.c_str());
            for (const Stop& s : m_stops) {
                const auto p = std::find_if(s.passes.begin(), s.passes.end(), [&](const auto& v) { return v.first == name; });
                t += p == s.passes.end() ? line("%8s", "-") : line("%8.2f", wide(p->second));
            }
            t += "\n";
        }
        if (m_shots > 0) t += line("\nIn the fight  %d shots\n", m_shots);
        t += "\nHitches\n";
        std::vector<const Hitch*> worst;
        for (const Hitch& h : m_hitches) worst.push_back(&h);
        std::sort(worst.begin(), worst.end(), [](const Hitch* a, const Hitch* b) { return a->ms > b->ms; });
        if (worst.empty()) t += "  none\n";
        for (size_t i = 0; i < std::min<size_t>(worst.size(), 25); ++i) {
            t += line("  %7.1f ms  ", wide(worst[i]->ms)) + worst[i]->where + line(", frame %d:", worst[i]->frame);
            for (size_t k = 0; k < std::min<size_t>(worst[i]->scopes.size(), 5); ++k) t += (k ? ", " : " ") + worst[i]->scopes[k].first + line(" %.1f", wide(worst[i]->scopes[k].second));
            t += "\n";
        }
        return t;
    }

    Json json(const FlatsBenchTotals& total) const {
        const ProcessMemory end = processMemory();
        const GpuMemory g = GpuMemory::now();
        Json j;
        j["version"] = 1;
        j["gpu"] = gpuText(SDL_PROP_GPU_DEVICE_NAME_STRING), j["backend"] = m_app->gpu().backendName(), j["quality"] = qualityName(m_app->renderer().settings().quality);
        j["width"] = m_app->renderer().frameSize().x, j["height"] = m_app->renderer().frameSize().y;
        j["firstPictureS"] = rounded(m_firstFrame * 1e-3), j["playS"] = rounded(m_ready * 1e-3), j["loadWorstMs"] = rounded(wide(m_loadWorst));
        j["memoryMB"] = {{"first", rounded(wide(m_atFirstFrame.now))}, {"play", rounded(wide(m_atReady.now))}, {"end", rounded(wide(end.now))}, {"peak", rounded(wide(end.peak))}};
        j["cardMB"] = {{"textures", g.textures / 1048576}, {"meshes", g.buffers / 1048576}, {"targets", g.targets / 1048576}};
        j["measured"] = {{"frames", total.frames}, {"ms", rounded(total.ms)}, {"fps", rounded(total.fps())}};
        j["stops"] = Json::array();
        for (const Stop& s : m_stops) {
            const double n = static_cast<double>(s.ms.size());
            Json o;
            o["name"] = s.name, o["frames"] = s.ms.size(), o["medianMs"] = rounded(wide(middle(s.ms))), o["meanMs"] = rounded(wide(FrameTimes{s.ms}.average())), o["low1Ms"] = rounded(wide(FrameTimes{s.ms}.low()));
            o["worstMs"] = rounded(wide(*std::max_element(s.ms.begin(), s.ms.end()))), o["workMs"] = rounded(wide(middle(s.work))), o["cardMs"] = rounded(wide(s.gpuMs));
            o["draws"] = rounded(s.draws / n), o["mostDraws"] = s.worstDraws, o["shadowDraws"] = rounded(s.shadows / n), o["probeDraws"] = rounded(s.probes / n), o["triangles"] = rounded(s.triangles / n);
            o["passes"] = Json::object();
            for (const auto& [name, ms] : s.passes) o["passes"][name] = rounded(wide(ms));
            j["stops"].push_back(std::move(o));
        }
        j["work"] = Json::object();
        for (const auto& [name, mean, worst] : work()) j["work"][name] = {rounded(mean), rounded(wide(worst))};
        j["fight"] = {{"shots", m_shots}};
        j["hitches"] = Json::array();
        for (const Hitch& h : m_hitches) {
            Json o{{"where", h.where}, {"frame", h.frame}, {"ms", rounded(wide(h.ms))}, {"scopes", Json::object()}};
            for (const auto& [name, ms] : h.scopes) o["scopes"][name] = rounded(wide(ms));
            j["hitches"].push_back(std::move(o));
        }
        return j;
    }

    FlatsBenchOptions m_options;
    Application* m_app = nullptr;
    std::vector<Stop> m_stops;
    std::vector<Hitch> m_hitches;
    int m_shots = 0, m_rounds = 0;
    size_t m_at = 0;
    int m_frame = 0;
    u64 m_gpuFrame = 0;
    double m_firstFrame = 0.0, m_ready = 0.0;
    float m_loadWorst = 0.0f;
    ProcessMemory m_atFirstFrame, m_atReady;
    bool m_playing = false, m_stop = false, m_done = false;
};

} // namespace

ProcessMemory processMemory() {
    ProcessMemory m;
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS c{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof(c))) m.now = static_cast<float>(c.WorkingSetSize) / 1048576.0f, m.peak = static_cast<float>(c.PeakWorkingSetSize) / 1048576.0f;
#else
    std::ifstream status("/proc/self/status"); // Linux
    for (std::string l; std::getline(status, l);) {
        if (l.starts_with("VmRSS:")) m.now = std::stof(l.substr(6)) / 1024.0f;
        if (l.starts_with("VmHWM:")) m.peak = std::stof(l.substr(6)) / 1024.0f;
    }
#endif
    return m;
}

std::unique_ptr<AppLayer> makeFlatsBench(FlatsBenchOptions options) { return std::make_unique<FlatsBench>(std::move(options)); }

} // namespace wl
