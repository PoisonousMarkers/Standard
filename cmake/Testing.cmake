# Test switches shared by every subdirectory. Included before engine/, sandbox/, editor/
# and games/, so their CMakeLists can register tests next to the code they test.
if(SD_BUILD_TESTS)
  enable_testing()
endif()

# Tests that open a window and render: sandbox golden images and app self-tests. They need a
# GPU (or Mesa lavapipe) and a display (or Xvfb), so they are opt-in.
option(SD_RENDER_TESTS "Add render and gameplay self-tests (need a GPU or lavapipe, and a display)" OFF)

# sd_add_selftest(<name> TARGET <app> [ARGS <arg>...] [TIMEOUT <seconds>])
#
# Registers "gameplay: <name>": runs <app> with ARGS in its own folder (where its assets are
# copied) and passes when it exits 0. Use it for an app's scripted self-test mode, e.g.
#   sd_add_selftest(relief-ending-b TARGET relief ARGS --selftest)
# Does nothing unless SD_BUILD_TESTS and SD_RENDER_TESTS are on.
function(sd_add_selftest name)
  cmake_parse_arguments(ARG "" "TARGET;TIMEOUT" "ARGS" ${ARGN})
  if(NOT SD_BUILD_TESTS OR NOT SD_RENDER_TESTS)
    return()
  endif()
  if(NOT ARG_TIMEOUT)
    set(ARG_TIMEOUT 600)
  endif()
  add_test(NAME "gameplay: ${name}"
    COMMAND $<TARGET_FILE:${ARG_TARGET}> ${ARG_ARGS} --novsync
    WORKING_DIRECTORY $<TARGET_FILE_DIR:${ARG_TARGET}>)
  set_tests_properties("gameplay: ${name}" PROPERTIES
    LABELS gameplay
    TIMEOUT ${ARG_TIMEOUT}
    RUN_SERIAL TRUE
    FAIL_REGULAR_EXPRESSION "FAILED")
endfunction()
