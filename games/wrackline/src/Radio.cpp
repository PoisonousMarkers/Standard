#include "Radio.h"
#include <algorithm>

namespace wl {

namespace {
constexpr size_t kMostWaiting = 3;      // more would be old news by the time it is said
constexpr float kBetweenLines = 1.2f;   // seconds of quiet after a line
constexpr float kCutFade = 0.06f;
} // namespace

bool Radio::say(const std::string& line, bool important) {
    if (!m_reach || line.empty()) return false;
    if (important) {
        // Chatter that is waiting gives way; another important line keeps its place.
        m_queue.erase(std::remove_if(m_queue.begin(), m_queue.end(), [](const Item& i) { return !i.important; }), m_queue.end());
        if (talking() && !m_important) m_left = 0.0f;
        m_pause = 0.0f;
    } else if (m_queue.size() >= kMostWaiting) {
        return false;
    }
    m_queue.push_back({line, important});
    return true;
}

bool Radio::sayOnce(const std::string& line, bool important) {
    if (said(line) || !say(line, important)) return false;
    m_said.push_back(line);
    return true;
}

bool Radio::has(const std::string& line) const {
    return m_line == line || std::any_of(m_queue.begin(), m_queue.end(), [&](const Item& i) { return i.line == line; });
}

float Radio::start(Audio& audio, SoundBank& bank, const std::string& name) {
    const SoundGroup& g = bank.group(name);
    if (g.empty()) return 0.0f;
    const SoundSpec* spec = bank.find(name);
    PlayParams p;
    p.volume = spec->volume * m_volume;
    p.bus = Bus::Voice;
    p.spatial = false; // in your ear
    p.priority = 245;
    m_voice = audio.play(g, p);
    return g.variants.front()->durationSeconds();
}

void Radio::silence(Audio& audio) {
    audio.stop(m_voice, kCutFade);
    m_voice = kNoVoice;
    m_queue.clear();
    m_line.clear();
    to(State::Quiet, 0.0f);
    m_pause = m_shots = m_held = 0.0f;
}

void Radio::update(Audio& audio, SoundBank& bank, float dt) {
    if (!m_reach) {
        // Lost: whatever was being said breaks up.
        m_queue.clear();
        if (m_state == State::Opening || m_state == State::Speaking) {
            audio.stop(m_voice, kCutFade);
            m_line.clear();
            to(State::Closing, start(audio, bank, "radio_lost"));
        }
    }
    if (dt <= 0.0f) return;
    m_left = std::max(m_left - dt, 0.0f);
    m_shots = std::max(m_shots - dt, 0.0f);
    if (m_state == State::Quiet) {
        m_pause = std::max(m_pause - dt, 0.0f);
        // A line without a recording is passed over.
        while (!m_queue.empty() && bank.group(m_queue.front().line).empty()) m_queue.pop_front();
        if (m_queue.empty()) m_held = 0.0f;
        if (m_queue.empty() || m_pause > 0.0f) return;
        if (m_shots > 0.0f && !m_queue.front().important && (m_held += dt) < kWaitsLongest) return;
        m_held = 0.0f;
        m_line = m_queue.front().line;
        m_important = m_queue.front().important;
        m_queue.pop_front();
        to(State::Opening, start(audio, bank, "radio_open"));
        return;
    }
    if (m_left > 0.0f) return;
    if (m_state == State::Opening) {
        to(State::Speaking, start(audio, bank, m_line));
    } else if (m_state == State::Speaking) {
        audio.stop(m_voice, kCutFade); // already over, unless something important cut in
        m_line.clear();
        to(State::Closing, start(audio, bank, "radio_close"));
    } else {
        m_pause = m_queue.empty() || !m_queue.front().important ? kBetweenLines : 0.0f;
        to(State::Quiet, 0.0f);
    }
}

} // namespace wl
