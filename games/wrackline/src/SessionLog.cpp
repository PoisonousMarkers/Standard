#include "SessionLog.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_time.h>
#include <cstdio>

namespace wl {

namespace {
std::string g_reason;

// Sees every event as it is queued, whoever handles it later. What the player asked for in the
// menu is already known by then, so these only fill the gap.
bool SDLCALL watch(void*, SDL_Event* e) {
    const char* why = e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ? "the window was closed (its X, Alt+F4 or the taskbar)"
                      : e->type == SDL_EVENT_TERMINATING          ? "the system ended it"
                      : e->type == SDL_EVENT_QUIT                 ? "the system or another program asked it to quit"
                                                                  : nullptr;
    if (why && g_reason.empty()) g_reason = why;
    return true;
}
} // namespace

SessionLog::SessionLog(std::string path) : m_path(std::move(path)), m_started(std::chrono::steady_clock::now()) {
    g_reason.clear();
    if (m_path.empty()) return;
    SDL_PathInfo info{};
    if (SDL_GetPathInfo(m_path.c_str(), &info) && info.size > 64 * 1024) SDL_RemovePath(m_path.c_str());
    SDL_AddEventWatch(watch, nullptr);
    line("Started");
}

SessionLog::~SessionLog() {
    if (m_path.empty()) return;
    SDL_RemoveEventWatch(watch, nullptr);
    if (m_open) line("Closed: " + (g_reason.empty() ? std::string("no reason given") : g_reason));
}

void SessionLog::failed(const std::string& what) {
    line("Stopped by an error: " + what);
    m_open = false;
}

void SessionLog::reason(const std::string& why) { g_reason = why; }

void SessionLog::line(const std::string& text) const {
    if (m_path.empty()) return;
    SDL_IOStream* f = SDL_IOFromFile(m_path.c_str(), "ab");
    if (!f) return;
    char stamp[64] = "";
    SDL_Time now = 0;
    SDL_DateTime d{};
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &d, true))
        std::snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d  ", d.year, d.month, d.day, d.hour, d.minute, d.second);
    std::string out = stamp + text;
    if (text != "Started") out += " (after " + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_started).count()) + " s)";
    out += "\r\n";
    SDL_WriteIO(f, out.data(), out.size());
    SDL_CloseIO(f);
}

} // namespace wl
