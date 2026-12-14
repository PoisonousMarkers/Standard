#pragma once
#include "core/Log.h"
#include <cstdlib>

#if defined(_MSC_VER)
#define SD_DEBUGBREAK() __debugbreak()
#else
#define SD_DEBUGBREAK() __builtin_trap()
#endif

// SD_ASSERT is compiled out in release builds; SD_VERIFY always runs.
#define SD_VERIFY(cond, ...)                                                        \
    do {                                                                            \
        if (!(cond)) {                                                              \
            SD_ERROR("Assertion failed: {} ({}:{})", #cond, __FILE__, __LINE__);    \
            __VA_OPT__(SD_ERROR(__VA_ARGS__);)                                      \
            SD_DEBUGBREAK();                                                        \
        }                                                                           \
    } while (0)

#ifdef NDEBUG
#define SD_ASSERT(cond, ...) ((void)0)
#else
#define SD_ASSERT(cond, ...) SD_VERIFY(cond __VA_OPT__(, ) __VA_ARGS__)
#endif
