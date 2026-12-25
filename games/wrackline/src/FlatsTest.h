#pragma once
// The self-test of a raid on the real Flats (--flats --selftest): from the start page to Cable Halls on foot, a case
// there, a machine that sees you, a stop in the middle, on to a skip and out; and then every other way out once, each
// at its own place. It presses real keys like LoopTest.h, only faster than time, and finds its way as a machine does.
#include "Campaign.h"
#include "app/Application.h"
#include <deque>

namespace wl {

class RaidScene;

class FlatsTest : public AppLayer {
public:
    // `pictures`: a folder for one of each stop; "": none.
    explicit FlatsTest(std::string pictures = {}) : m_pictures(std::move(pictures)) {}
    void onAttach(Application& app) override;
    void onFrame(float dt) override;
    int finish(); // after the app has closed: what to exit with

protected:
    struct Step {
        std::string what;          // for the log, once `done`
        std::function<void()> act; // may be empty
        std::function<bool()> done; // every frame, so this is also what walks
        std::function<void()> look; // checks after it; may be empty
    };
    virtual void script();
    void wayOut(const std::string& name, bool first); // a raid that ends there
    void check(bool ok, const std::string& what);
    void press(int key, bool down);
    void tap(int key);
    void picture(const std::string& name);
    RaidScene* raid() const; // whatever page it is on
    RaidScene* playing() const;
    size_t exit(const std::string& name) const;
    void face(const vec3& at);
    bool walk(const vec3& to, float near, bool straight = false); // true: there. Every frame until then; `straight`: where machines have no way
    bool swim(const vec3& to, float near); // straight ahead
    void letGo();

    Application* m_app = nullptr;
    std::string m_pictures;
    std::deque<Step> m_steps;
    std::vector<std::pair<int, int>> m_releases; // key, frame it is let go on
    double m_patience = 60.0; // seconds of drawn frames: what it waits for won't come
    bool m_lives = true;      // whatever hits you
    int m_frame = 0, m_next = 0, m_failures = 0, m_stuck = 0;
    bool m_acted = false, m_through = false, m_walking = false, m_seen = false;
    double m_since = 0.0;
    float m_walked = 0.0f, m_hurt = 0.0f, m_speed = 1.0f;
    float m_still = 0.0f; // seconds of the raid without getting on
    double m_clock = 0.0;
    vec3 m_last{0.0f}, m_goal{0.0f};
    int m_case = -1, m_found = 0;
    std::string m_way;
    Json m_was;
};

} // namespace wl
