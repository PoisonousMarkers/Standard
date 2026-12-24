#pragma once
// The self-test of the whole game (--game --selftest): from the main menu through a new game, the town, raids that
// end well and badly, a stop in the middle, and going on. It presses real keys and stays while the scenes change,
// which a scene's own self-test can't.
#include "Campaign.h"
#include "app/Application.h"
#include <deque>

namespace wl {

class HomeScene;
class RaidScene;
class YardScene;

class LoopTest : public AppLayer {
public:
    void onAttach(Application& app) override;
    void onFrame(float dt) override;
    int finish(); // after the app has closed: the last look at the file, and what to exit with

private:
    struct Step {
        std::string what;            // for the log, once `done`
        std::function<void()> act;   // may be empty
        std::function<bool()> done;
        std::function<void()> look;  // checks after it; may be empty
    };
    void script();
    void check(bool ok, const std::string& what);
    void press(int key, bool down);
    void tap(int key);
    void click(vec2 pixel);
    HomeScene* home() const;
    RaidScene* raid() const; // while you play
    YardScene* menu() const; // while it is open
    bool page(const char* name) const;
    const Loot::Case& lightshipCase() const; // the supply case of the first raid
    void walkOut();
    std::unique_ptr<Campaign> disk() const; // what the file says

    Application* m_app = nullptr;
    std::deque<Step> m_steps;
    std::vector<std::pair<int, int>> m_releases; // key, frame it is let go on
    int m_frame = 0, m_next = 0, m_failures = 0, m_presses = 0;
    bool m_acted = false, m_through = false;
    double m_since = 0.0, m_seconds = 0.0;
    i64 m_money = 0;
    vec3 m_feet{0.0f};
    Json m_was;
};

} // namespace wl
