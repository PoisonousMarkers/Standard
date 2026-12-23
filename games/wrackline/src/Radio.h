#pragma once
// High Staithe on the radio: one voice at a time, between two clicks, and only while it reaches you.
// Past Pumphouse Nine it does not: a line that is being said breaks up, and nothing new is said.
#include "SoundBank.h"
#include <algorithm>
#include <deque>

namespace wl {

class Radio {
public:
    // Queues a line from the bank. `important` ones (the horns) go to the front and cut chatter short.
    // False when it will not be said: out of reach, unknown, or too much waiting already.
    bool say(const std::string& line, bool important = false);
    // Said at most once until reset(), for hints that would get tiresome.
    bool sayOnce(const std::string& line, bool important = false);
    bool said(const std::string& line) const { return std::find(m_said.begin(), m_said.end(), line) != m_said.end(); }
    void leaveOut(const std::string& line) { m_said.push_back(line); } // as if it had been said: it is old news
    bool has(const std::string& line) const;                          // being said, or waiting
    void setInReach(bool reach) { m_reach = reach; }
    bool inReach() const { return m_reach; }
    void setVolume(float v) { m_volume = v; }

    // Shots are flying: a line that is not important waits until it can be understood, but not for ever.
    static constexpr float kAfterShots = 1.2f, kWaitsLongest = 8.0f; // seconds. Placeholders.
    void shots() { m_shots = kAfterShots; }

    void update(Audio& audio, SoundBank& bank, float dt); // dt: 0 while the game is paused
    void silence(Audio& audio);                           // stops at once and forgets what was waiting
    void reset() { m_said.clear(); }

    bool talking() const { return m_state != State::Quiet; }
    const std::string& line() const { return m_line; } // the one being said, or ""
    size_t waiting() const { return m_queue.size(); }

private:
    enum class State { Quiet, Opening, Speaking, Closing };
    struct Item { std::string line; bool important = false; };
    float start(Audio& audio, SoundBank& bank, const std::string& name); // seconds, 0 when there is none
    void to(State s, float seconds) { m_state = s, m_left = seconds; }

    std::deque<Item> m_queue;
    std::vector<std::string> m_said;
    std::string m_line;
    State m_state = State::Quiet;
    bool m_important = false, m_reach = true;
    float m_left = 0.0f, m_pause = 0.0f, m_volume = 0.8f, m_shots = 0.0f, m_held = 0.0f;
    VoiceId m_voice = kNoVoice;
};

} // namespace wl
