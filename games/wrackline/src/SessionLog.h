#pragma once
// A few lines in the player's folder about each time the game ran and why it closed. A start with
// no end under it means the game was stopped from outside or crashed.
#include <chrono>
#include <string>

namespace wl {

class SessionLog {
public:
    // An empty path keeps nothing. A file that has grown past 64 KB starts over.
    explicit SessionLog(std::string path);
    ~SessionLog(); // writes "Closed", unless failed() already did

    void failed(const std::string& what);
    const std::string& path() const { return m_path; }

    // The reason that "Closed" gives; the last one said wins.
    static void reason(const std::string& why);

private:
    void line(const std::string& text) const;
    std::string m_path;
    std::chrono::steady_clock::time_point m_started;
    bool m_open = true;
};

} // namespace wl
