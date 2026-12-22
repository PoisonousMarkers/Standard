#pragma once
// What every machine does about the tide (board 03, "They leave too"): when water reaches its
// hull it stops and heads for high ground. One of these per machine; it only decides, the
// machine does the driving:
//
//   switch (m_tide.step(position(), clock, nav, taken, dt)) {
//   case TideRetreat::State::Working:  break;                      // as if there were no tide
//   case TideRetreat::State::Leaving:  driveTo(m_tide.goal());     break;
//   case TideRetreat::State::Waiting:  break;                      // on high ground, until its post is dry
//   case TideRetreat::State::Stranded: stop();                     break; // hull in water, nowhere better
//   }
//
// The navmesh has to know the water too (Navigation::setFloodLevel, see floodLevelFor). Not for
// the Gantry, which goes the other way.
#include "Tide.h"
#include <Standard.h>
#include <nlohmann/json_fwd.hpp>
#include <span>

namespace wl {

struct RetreatNumbers {
    float hull = 0.7f;      // m from the ground to its underside: water this deep sends it away
    // s before the water is that high. 0 is the design's rule. A slow machine on level ground can
    // then be overtaken on its way: more gives it a start.
    float early = 0.0f;
    // PLACEHOLDERS, the design has no numbers for these:
    float staysDry = 240.0f; // s its hull should stay dry where it goes, so it doesn't move house all the time
    float apart = 4.0f;      // m between machines on the same high ground
    float reach = 1200.0f;   // m it looks around itself
};

// The undersides of the models: Drover, Picker and Bulwark as their source has them.
inline constexpr float kDroverHull = 0.70f, kPickerHull = 0.13f, kBulwarkHull = 0.86f;

// The level for Navigation::setFloodLevel. A band closes once all of it is deeper than the
// highest hull that uses the mesh: closing it any earlier would take the ground from under a
// machine that is still on its way out.
inline float floodLevelFor(float water, float highestHull) { return water - highestHull; }

class TideRetreat {
public:
    enum class State { Working, Leaving, Waiting, Stranded };

    explicit TideRetreat(const RetreatNumbers& numbers = {}) : m_numbers(numbers) {}

    // `taken`: where other machines stand or are going to (their goal()).
    State step(const sd::vec3& feet, const TideClock& tide, const sd::Navigation& nav, std::span<const sd::vec3> taken, float dt);

    State state() const { return m_state; }
    const sd::vec3& goal() const { return m_goal; }  // where it is going, or went to; its own place while working
    const sd::vec3& post() const { return m_post; }  // where the water caught it
    int moves() const { return m_moves; }            // times it chose a new place
    const RetreatNumbers& numbers() const { return m_numbers; }

    // For a save in the middle of a raid; the numbers are not in it. load() leaves the rule
    // alone and says false when the data is not one's.
    nlohmann::ordered_json save() const;
    bool load(const nlohmann::ordered_json& data);

private:
    float highEnough(const TideClock& tide) const; // m
    State look(const sd::vec3& feet, const TideClock& tide, const sd::Navigation& nav, std::span<const sd::vec3> taken);

    RetreatNumbers m_numbers;
    State m_state = State::Working;
    sd::vec3 m_goal{0.0f}, m_post{0.0f};
    float m_sinceLook = 0.0f, m_nearest = 0.0f, m_sinceNearer = 0.0f;
    int m_moves = 0;
};
const char* retreatName(TideRetreat::State s);

} // namespace wl
