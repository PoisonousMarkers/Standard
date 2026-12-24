#pragma once
// Who in the town has a word for you as you walk about, and for how long. Without a screen: HomeScene shows it, the
// words are Story's. Come near somebody and they say one line. It stays while you are with them and a little after;
// another one comes when you have been away and are back, or have stood there for a good while.
#include "Staithe.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace wl {

// Somebody of the town, from where you stand.
struct Neighbour {
    size_t who = 0;     // of StaitheFile::folk
    float far = 0.0f;   // m; in front of their stall or workshop you are near, however far inside they are
    float ahead = 1.0f; // cosine: 1 is the middle of the picture
    bool clear = true;  // no wall between you
};
// `at`: where they are now. `eye`: the camera's, behind you.
Neighbour neighbour(const StaitheFile& file, size_t who, const vec3& at, const StaitheNow& now, const vec3& feet, const vec3& eye, float yaw);

class StaitheTalk {
public:
    // PLACEHOLDERS, by feel. m, cosines and seconds.
    static constexpr float kNear = 2.5f, kLeave = 3.5f; // they begin; you are still with them
    static constexpr float kCloser = 0.6f;              // so much nearer has another to be to take over
    static constexpr float kFacing = 0.7f, kBeside = 0.2f; // the same two for where you look
    static constexpr float kRead = 3.0f;                // nobody takes over before that
    static constexpr float kLinger = 3.0f;              // it stays that long after you have left
    static constexpr float kAway = 4.0f;                // gone that long, you have come anew
    static constexpr float kAnew = 45.0f;               // and somebody you stay with says another then

    // Gives the next line of somebody. Empty: they have none now, and somebody else may.
    using Say = std::function<std::string(size_t who)>;

    void step(const std::vector<Neighbour>& near, float dt, const Say& say); // while you walk
    void rest(float dt); // while a page is open: nobody speaks, but time goes by

    std::optional<size_t> who() const { return m_who; }
    const std::string& line() const { return m_line; } // of who()

private:
    struct Heard { // on this visit to them
        size_t who;
        std::string line;
        float age = 0.0f, away = 0.0f;
    };
    std::vector<Heard> m_heard;
    std::optional<size_t> m_who;
    std::string m_line;
    float m_shown = 0.0f, m_left = 0.0f;
};

// Where the words stand, in units of the screen: over the head, or beside it where there is no room above. Never off the
// screen, and clear of the strip at the top and of what stands at the bottom.
vec2 captionAt(vec2 head, vec2 size, vec2 screen);

} // namespace wl
