# Unit tests (doctest). Every tests/test_*.cpp is picked up automatically, so a new
# test file needs no edit here (re-run CMake configure after adding one).
file(GLOB SD_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp)

add_executable(engine_tests ${SD_TEST_SOURCES})
target_link_libraries(engine_tests PRIVATE Standard::Engine doctest::doctest)
target_compile_definitions(engine_tests PRIVATE SD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

# One CTest entry per doctest TEST_CASE, so CI reports name the failing case.
# Older branches append target_sources(engine_tests PRIVATE test_x.cpp) lines; CMake
# ignores a source listed twice, so those still merge cleanly.
include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(engine_tests
  TEST_PREFIX "unit: "
  PROPERTIES LABELS unit
  ADD_LABELS 1)

# Render tests: run the sandbox headless, capture frames, compare against golden
# images. They need a GPU (or a software Vulkan driver such as lavapipe) and a
# display, so they are opt-in: configure with -DSD_RENDER_TESTS=ON.
option(SD_RENDER_TESTS "Add headless render smoke and golden-image tests (needs a GPU or lavapipe)" OFF)
if(SD_RENDER_TESTS AND TARGET sandbox)
  add_subdirectory(render)
endif()
