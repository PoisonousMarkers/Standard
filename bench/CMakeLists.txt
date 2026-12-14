# CPU benchmarks for engine systems (no GPU or window needed).
#   cmake --build --preset ninja-release --target engine_bench
#   ./build/release/bin/engine_bench [--filter substr] [--json out.json] [--min-time 0.2]
# CI runs it in Release and posts the table on the run's summary page.
add_executable(engine_bench bench_main.cpp Bench.h)
target_link_libraries(engine_bench PRIVATE Standard::Engine)
target_compile_definitions(engine_bench PRIVATE SD_BENCH_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
