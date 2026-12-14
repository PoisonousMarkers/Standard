#include "core/Log.h"
#include <spdlog/sinks/stdout_color_sinks.h>

namespace sd::log {

void init() {
    static bool initialized = false;
    if (initialized) return;
    initialized = true;
    auto logger = spdlog::stdout_color_mt("standard");
    logger->set_pattern("[%H:%M:%S.%e] [%^%l%$] %v");
#ifdef NDEBUG
    logger->set_level(spdlog::level::info);
#else
    logger->set_level(spdlog::level::debug);
#endif
    spdlog::set_default_logger(logger);
}

void shutdown() { spdlog::shutdown(); }

} // namespace sd::log
