# SECOND SHIFT: a RELIEF follow-up where a director (Claude, or offline rules) rewrites the
# house between visits from what the player did, and headless bots prove every version can
# be finished before the player sees it. See README.md.

# The house, the director and the bots: no window or GPU needed (the tests link this).
add_library(second_shift_core STATIC
  src/Plan.cpp src/Plan.h
  src/Builder.cpp src/Builder.h
  src/Telemetry.cpp src/Telemetry.h
  src/Bot.cpp src/Bot.h
  src/Director.cpp src/Director.h)
target_include_directories(second_shift_core PUBLIC src)
target_link_libraries(second_shift_core PUBLIC Standard::Engine)

add_executable(second_shift src/main.cpp src/SecondShift.cpp src/SecondShift.h)
target_link_libraries(second_shift PRIVATE second_shift_core)
if(WIN32)
  set_target_properties(second_shift PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# It borrows RELIEF's models and sounds. Its own folder, so RELIEF's assets/ stays RELIEF's.
set(RELIEF_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/../relief/assets)
add_custom_command(TARGET second_shift POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${RELIEF_ASSETS}/models $<TARGET_FILE_DIR:second_shift>/second_shift_assets/models
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${RELIEF_ASSETS}/sounds $<TARGET_FILE_DIR:second_shift>/second_shift_assets/sounds)

# Three nights by script with the offline director: screenshots of each night, exit 0 if all pass.
sd_add_selftest(second-shift-three-nights TARGET second_shift ARGS --selftest --offline TIMEOUT 1500)

if(SD_BUILD_TESTS)
  add_executable(second_shift_tests tests/test_director.cpp)
  target_link_libraries(second_shift_tests PRIVATE second_shift_core doctest::doctest)
  include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
  doctest_discover_tests(second_shift_tests
    TEST_PREFIX "unit: second_shift: "
    PROPERTIES LABELS unit
    ADD_LABELS 1)
endif()
