#include "SessionLog.h"
#include <SDL3/SDL_events.h>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>

using wl::SessionLog;

namespace {
struct TempLog {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "wrackline_test_session.log";
    TempLog() { std::filesystem::remove(path); }
    ~TempLog() { std::filesystem::remove(path); }
    std::string text() const {
        std::ifstream f(path, std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        return s.str();
    }
};
bool has(const std::string& text, const char* what) { return text.find(what) != std::string::npos; }
} // namespace

TEST_CASE("the session log says why the game closed") {
    TempLog t;
    {
        SessionLog log(t.path.string());
        CHECK(has(t.text(), "Started")); // there at once, in case nothing more comes
        CHECK_FALSE(has(t.text(), "Closed"));
        SessionLog::reason("Quit in the menu");
    }
    CHECK(has(t.text(), "Closed: Quit in the menu"));
    { SessionLog log(t.path.string()); }
    CHECK(has(t.text(), "Closed: no reason given")); // the last session's reason is not kept
    {
        SessionLog log(t.path.string());
        log.failed("no graphics card");
    }
    const std::string all = t.text();
    CHECK(has(all, "Stopped by an error: no graphics card"));
    CHECK(all.rfind("Closed") < all.rfind("Stopped"));
}

TEST_CASE("a session log without a path keeps nothing") {
    SessionLog log("");
    log.failed("x");
    CHECK(log.path().empty());
}
