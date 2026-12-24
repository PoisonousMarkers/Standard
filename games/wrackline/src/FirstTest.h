#pragma once
// The self-test of the raids that teach the game (--game --first --selftest): all four on the real Flats, from the main
// menu to the report of the last, on foot and with real keys like FlatsTest.h, as somebody new would play them. Not
// always right, too: a hint is ignored, one raid is stopped in the middle, one ends with you on the ground, one without
// what it is about. It says when each hint came and went.
#include "FlatsTest.h"
#include <set>

namespace wl {

class HomeScene;

class FirstTest : public FlatsTest {
public:
    explicit FirstTest(std::string pictures = {}) : FlatsTest(std::move(pictures)) { m_patience = 300.0, m_lives = false; }
    void onFrame(float dt) override;

private:
    void script() override;
    void then(std::string what, std::function<void()> act, std::function<bool()> done, std::function<void()> look = {});
    void goOut(int number, const std::string& name); // from High Staithe
    void home(bool met, int next);                   // the report, and back
    void openCase(const char* item);                 // the one that is marked, and that out of it
    HomeScene* town() const;
    const std::string& hint() const { return m_hint; }
    bool to(const vec3& at, float near, bool low = false, bool straight = false);
    std::unique_ptr<Campaign> disk() const;

    std::string m_hint, m_line;
    std::set<std::string> m_taken; // pictures of hints
    Json m_said;
    double m_from = 0.0; // on the raid's clock
    double m_waits = 0.0;
};

} // namespace wl
