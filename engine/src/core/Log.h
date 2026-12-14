#pragma once
// Engine logging. Thin wrapper over spdlog so the rest of the engine
// does not depend on it directly.
#include <spdlog/spdlog.h>

namespace sd::log {
void init();      // call once at startup; safe to call again
void shutdown();
} // namespace sd::log

// Each line carries the file and line it was logged from (spdlog::source_loc), so a
// sink such as the editor's console can show where a message came from.
#define SD_LOG_AT(level, ...)                                                                                         \
    ::spdlog::default_logger_raw()->log(::spdlog::source_loc{__FILE__, __LINE__, static_cast<const char*>(SPDLOG_FUNCTION)}, \
                                        level, __VA_ARGS__)
#define SD_TRACE(...) SD_LOG_AT(::spdlog::level::trace, __VA_ARGS__)
#define SD_DEBUG(...) SD_LOG_AT(::spdlog::level::debug, __VA_ARGS__)
#define SD_INFO(...)  SD_LOG_AT(::spdlog::level::info, __VA_ARGS__)
#define SD_WARN(...)  SD_LOG_AT(::spdlog::level::warn, __VA_ARGS__)
#define SD_ERROR(...) SD_LOG_AT(::spdlog::level::err, __VA_ARGS__)
