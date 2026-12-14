# Runs one render test case. Called by CTest with -D SANDBOX, COMPARE, NAME, SCENE,
# FRAMES, GOLDEN_DIR, OUT_DIR. Set the environment variable SD_BLESS=1 to write the
# capture over the golden instead of comparing.
file(MAKE_DIRECTORY ${OUT_DIR})
set(capture ${OUT_DIR}/${NAME}.png)
file(REMOVE ${capture})

if(SCENE)
  set(ENV{SD_SANDBOX_SCENE} ${SCENE})
else()
  unset(ENV{SD_SANDBOX_SCENE})
endif()
get_filename_component(bin_dir ${SANDBOX} DIRECTORY)
execute_process(
  COMMAND ${SANDBOX} --frames ${FRAMES} --capture ${capture} --novsync
  WORKING_DIRECTORY ${bin_dir}
  RESULT_VARIABLE rc
  OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(NOT rc EQUAL 0 OR NOT EXISTS ${capture})
  message(FATAL_ERROR "sandbox (scene '${SCENE}') exited with ${rc} and wrote no capture:\n${out}")
endif()

set(golden ${GOLDEN_DIR}/${NAME}.png)
if("$ENV{SD_BLESS}" STREQUAL "1")
  file(COPY_FILE ${capture} ${golden})
  message(STATUS "Blessed ${golden}")
  return()
endif()
if(NOT EXISTS ${golden})
  message(FATAL_ERROR "No golden image ${golden}. Check ${capture} by eye, then run with SD_BLESS=1 to accept it.")
endif()

execute_process(
  COMMAND ${COMPARE} ${golden} ${capture} ${OUT_DIR}/${NAME}.diff.png
  RESULT_VARIABLE rc OUTPUT_VARIABLE cmp ERROR_VARIABLE cmp)
message(STATUS "${cmp}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "'${NAME}' differs from its golden image. Capture: ${capture}  Diff: ${OUT_DIR}/${NAME}.diff.png\n"
                      "If the change is intended, run: SD_BLESS=1 ctest -L render")
endif()
