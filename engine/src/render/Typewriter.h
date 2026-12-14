#pragma once
// Reveals text a character at a time for dialogue, to pair with Overlay2D::textBlock:
//   tw.start("Hello there.");                  // once
//   tw.update(dt);                             // every frame
//   overlay.textBlock(pos, tw.text(), width, style, tw.visibleChars());
// Counts bytes (the overlay font is ASCII-only); spaces and newlines take time like any character.
#include <cstddef>
#include <string>

namespace sd {

class Typewriter {
public:
    float charsPerSecond = 40.0f;   // <= 0 reveals everything on the next update
    float punctuationPause = 0.12f; // extra seconds after . , ? ! ; : is revealed (0 disables)

    /// Starts revealing a new text from the beginning.
    void start(std::string text);
    /// Advances the reveal by dt seconds.
    void update(float dt);
    /// Reveals the whole text immediately.
    void skip();
    /// True once every character is visible (also true for empty text).
    bool done() const { return m_visible >= m_text.size(); }
    /// Number of leading bytes of text() that are visible.
    size_t visibleChars() const { return m_visible; }
    const std::string& text() const { return m_text; }

private:
    std::string m_text;
    size_t m_visible = 0;
    float m_time = 0.0f; // unspent reveal time in seconds
};

} // namespace sd
