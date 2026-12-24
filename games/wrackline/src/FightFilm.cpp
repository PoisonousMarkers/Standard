#include "FightFilm.h"
#include "RaidScene.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace wl {

namespace {
constexpr float kFrom = 17.0f;      // m from the machine at the beginning
constexpr float kMinute = 9.0f;     // of the raid: the sea is out
constexpr int kSettles = 40;        // frames before the first picture

class FightFilm : public AppLayer {
public:
    explicit FightFilm(FightFilmOptions o) : m_o(std::move(o)) {}
    void onAttach(Application& app) override { m_app = &app; }

    void onFrame(float) override {
        auto* scene = dynamic_cast<RaidScene*>(m_app->scene());
        if (!scene || !scene->playing() || m_done) return;
        if (m_frame == 0 && !begin(*scene)) return;
        Sim& sim = scene->game().sim();
        const float t = static_cast<float>(m_frame - kSettles) / 60.0f;
        sim.setHealth(100.0f);
        play(sim, t);
        if (!m_o.eyes) {
            follow(sim);
            scene->watch = [this](Camera& camera) {
                camera.position = m_middle + vec3(0.35f, 0.7f, 0.6f) * (0.7f * m_wide + 4.0f);
                camera.fovY = math::radians(50.0f);
                camera.lookAt(m_middle);
            };
        }
        if (m_frame >= kSettles && (m_frame - kSettles) % m_o.every == 0) {
            char name[32];
            std::snprintf(name, sizeof(name), "%05d.png", m_picture++);
            m_app->renderer().requestCapture((std::filesystem::path(m_o.folder) / name).string());
        }
        if (++m_frame > kSettles + static_cast<int>(m_o.seconds * 60.0f)) m_done = true, m_app->quit(0);
    }

private:
    bool begin(RaidScene& scene) {
        RaidGame& g = scene.game();
        std::error_code ec;
        std::filesystem::create_directories(m_o.folder, ec);
        g.skipAhead(kMinute * 60.0f - static_cast<float>(g.raid()->seconds()));
        const auto& robots = g.sim().robots();
        const Robot* foe = nullptr;
        long most = -1;
        for (const auto& a : robots) {
            if (a->dead() || a->kind() == RobotKind::Lark || a->kind() == RobotKind::Gantry) continue;
            const std::string at = g.ground().siteAt(a->position());
            if (!m_o.site.empty() && at.find(m_o.site) == std::string::npos) continue;
            const long company = std::count_if(robots.begin(), robots.end(), [&](const auto& b) { return glm::distance(a->position(), b->position()) < 45.0f; });
            if (company > most) foe = a.get(), most = company;
        }
        if (!foe) {
            std::string where;
            for (const RaidSite& at : RaidGround::sites())
                if (std::any_of(robots.begin(), robots.end(), [&](const auto& r) { return !r->dead() && r->kind() != RobotKind::Lark && g.ground().siteAt(r->position()) == std::string(at.name); }))
                    where += where.empty() ? at.name : std::string(", ") + at.name;
            SD_ERROR("fight-film: nothing on wheels at {} in this raid; there is at: {}", m_o.site, where);
            m_done = true;
            m_app->quit(1);
            return false;
        }
        // Somewhere it can see: the first of the directions round it that has nothing in between.
        const vec3 eye = foe->position() + vec3(0, 1.4f, 0);
        vec3 at = foe->position() + vec3(0, 0, kFrom);
        for (int i = 0; i < 24; ++i) {
            const vec3 to = yawForward(foe->yaw() + math::radians(15.0f * static_cast<float>((i + 1) / 2 * (i % 2 ? 1 : -1))));
            const auto on = scene.navigation().nearestPoint(foe->position() + to * kFrom, vec3(1.5f, 2.0f, 1.5f));
            if (!on) continue;
            const vec3 way = *on + vec3(0, 1.4f, 0) - eye;
            const float length = glm::length(way);
            if (scene.physics().raycast(Ray{eye, way / length}, length, kLayerWorld)) continue;
            at = *on;
            break;
        }
        g.sim().motor().teleport(at + vec3(0, 0.05f, 0));
        m_middle = at;
        return true;
    }

    void press(int key, bool down) {
        bool& is = m_keys[static_cast<size_t>(key)];
        if (is == down) return;
        is = down;
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = static_cast<SDL_Scancode>(key);
        e.key.down = down;
        SDL_PushEvent(&e);
    }
    void trigger(bool down) {
        if (m_fires == down) return;
        m_fires = down;
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = down;
        SDL_PushEvent(&e);
    }

    // Aside and back, with a burst now and then. "hide": after some seconds away from them, and it sits down there.
    void play(Sim& sim, float t) {
        const vec3 me = sim.motor().feet();
        const Robot* foe = nullptr;
        for (const auto& r : sim.robots())
            if (!r->dead() && (!foe || glm::distance(r->position(), me) < glm::distance(foe->position(), me))) foe = r.get();
        const bool runs = m_o.plan == "hide" && t > 5.0f;
        if (foe) {
            vec3 to = foe->position() + vec3(0, 0.8f, 0) - (me + vec3(0, 1.6f, 0));
            if (runs && t < 10.0f) to = vec3(-to.x, 0.0f, -to.z);
            if (!runs || t < 10.0f) sim.setLook(std::atan2(-to.x, -to.z), std::atan2(to.y, glm::length(vec2(to.x, to.z))));
        }
        const float beat = std::fmod(std::max(t, 0.0f), 6.0f);
        press(SDL_SCANCODE_A, t > 0.0f && !runs && beat > 0.5f && beat < 2.3f);
        press(SDL_SCANCODE_D, t > 0.0f && !runs && beat > 3.5f && beat < 5.3f);
        press(SDL_SCANCODE_W, runs && t < 10.0f);
        press(SDL_SCANCODE_LSHIFT, runs && t < 10.0f);
        press(SDL_SCANCODE_LCTRL, runs && t > 10.2f && t < 10.3f);
        trigger(t > 1.0f && !runs && std::fmod(t, 1.6f) < 0.4f);
    }

    // From above and beside: you and whoever is after you in one picture.
    void follow(const Sim& sim) {
        const vec3 me = sim.motor().feet();
        vec3 low = me, high = me;
        for (const auto& r : sim.robots()) {
            if (r->dead() || r->mood() == Mood::Working || r->kind() == RobotKind::Lark || glm::distance(r->position(), me) > 24.0f) continue;
            low = glm::min(low, r->position()), high = glm::max(high, r->position());
        }
        const vec3 middle = me + 0.3f * (0.5f * (low + high) - me); // you stay in the picture
        const float wide = std::max(glm::length(vec2(high.x - low.x, high.z - low.z)), 12.0f);
        const float ease = m_frame < kSettles ? 1.0f : 0.02f; // slowly, so that what moves is the machines
        m_middle += (middle - m_middle) * ease;
        m_wide += (wide - m_wide) * ease;
    }

    FightFilmOptions m_o;
    Application* m_app = nullptr;
    std::array<bool, SDL_SCANCODE_COUNT> m_keys{};
    vec3 m_middle{0.0f};
    float m_wide = 14.0f;
    int m_frame = 0, m_picture = 0;
    bool m_fires = false, m_done = false;
};
} // namespace

std::unique_ptr<AppLayer> makeFightFilm(FightFilmOptions options) { return std::make_unique<FightFilm>(std::move(options)); }

} // namespace wl
