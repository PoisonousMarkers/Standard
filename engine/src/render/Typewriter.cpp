#include "render/Typewriter.h"
#include <utility>

namespace sd {

namespace {
bool isPunctuation(char c) {
    return c == '.' || c == ',' || c == '?' || c == '!' || c == ';' || c == ':';
}
} // namespace

void Typewriter::start(std::string text) {
    m_text = std::move(text);
    m_visible = 0;
    m_time = 0.0f;
}

void Typewriter::update(float dt) {
    if (done()) return;
    if (charsPerSecond <= 0.0f) {
        skip();
        return;
    }
    if (dt > 0.0f) m_time += dt;
    const float perChar = 1.0f / charsPerSecond;
    while (m_visible < m_text.size()) {
        // The pause after a punctuation mark delays the character that follows it.
        float cost = perChar;
        if (m_visible > 0 && punctuationPause > 0.0f && isPunctuation(m_text[m_visible - 1])) cost += punctuationPause;
        if (m_time + 1e-6f < cost) break;
        m_time -= cost;
        ++m_visible;
    }
    if (done()) m_time = 0.0f;
}

void Typewriter::skip() {
    m_visible = m_text.size();
    m_time = 0.0f;
}

} // namespace sd
