#pragma once
// Engine logging. Thin wrapper over spdlog so the rest of the engine
// does not depend on it directly.
#include <spdlog/spdlog.h>

namespace sd::log {
void init();      // call once at startup; safe to call again
void shutdown();
} // namespace sd::log

#define SD_TRACE(...) ::spdlog::trace(__VA_ARGS__)
#define SD_DEBUG(...) ::spdlog::debug(__VA_ARGS__)
#define SD_INFO(...)  ::spdlog::info(__VA_ARGS__)
#define SD_WARN(...)  ::spdlog::warn(__VA_ARGS__)
#define SD_ERROR(...) ::spdlog::error(__VA_ARGS__)
