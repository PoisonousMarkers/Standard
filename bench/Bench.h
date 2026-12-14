#pragma once
// Minimal benchmark harness. A benchmark is a function that runs `iters` iterations of
// its workload; the harness doubles iters until a batch takes --min-time, repeats the
// batch five times and reports the median time per iteration (and per item when the
// benchmark sets items, e.g. entities touched per iteration).
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bench {

struct State {
    std::uint64_t iters = 1;
    std::uint64_t items = 0; // work items per iteration, for a per-item time
};

using Fn = std::function<void(State&)>;

struct Entry {
    std::string name;
    Fn fn;
};

inline std::vector<Entry>& registry() {
    static std::vector<Entry> r;
    return r;
}

struct Registrar {
    Registrar(const char* name, Fn fn) { registry().push_back({name, std::move(fn)}); }
};

// Keep the optimizer from deleting a result.
template <typename T> inline void keep(T const& value) {
#if defined(__GNUC__) || defined(__clang__)
    asm volatile("" : : "r,m"(value) : "memory");
#else
    static volatile const void* sink;
    sink = &value;
#endif
}

} // namespace bench

#define SD_BENCH_CONCAT2(a, b) a##b
#define SD_BENCH_CONCAT(a, b) SD_BENCH_CONCAT2(a, b)
#define BENCH(name)                                                                                  \
    static void SD_BENCH_CONCAT(bench_fn_, __LINE__)(bench::State&);                                 \
    static bench::Registrar SD_BENCH_CONCAT(bench_reg_, __LINE__)(name, SD_BENCH_CONCAT(bench_fn_, __LINE__)); \
    static void SD_BENCH_CONCAT(bench_fn_, __LINE__)(bench::State & state)
