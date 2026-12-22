# Headless render tests: run the sandbox for a fixed number of frames (fixed timestep,
# so output is reproducible), capture the last frame and compare it with a golden PNG.
#
#   cmake --preset ninja-render && cmake --build --preset ninja-render
#   ctest --preset ninja-render -L render
#
# Update goldens after an intended visual change:  SD_BLESS=1 ctest --preset ninja-render -L render
# Captures and diff images land in <build>/render_out/.
add_executable(render_compare render_compare.cpp)
target_link_libraries(render_compare PRIVATE stb)

set(SD_RENDER_GOLDEN_DIR ${CMAKE_CURRENT_SOURCE_DIR}/golden CACHE PATH "Golden images for render tests")
set(SD_RENDER_OUT_DIR ${CMAKE_BINARY_DIR}/render_out)

# name:scene:frames   (scene is SD_SANDBOX_SCENE; "default" = the showcase)
set(SD_RENDER_CASES
  "showcase:default:60"
  "walk:walk:60"
  "title:title:90"
  "anim:anim:75"
  "particles:particles:120"
  "ui:ui:60"
  "terrain:terrain:60"
  "fluid:fluid:150"
  "storybook:storybook:40"
  "machines:machines:60")

foreach(case IN LISTS SD_RENDER_CASES)
  string(REPLACE ":" ";" _c "${case}")
  list(GET _c 0 name)
  list(GET _c 1 scene)
  list(GET _c 2 frames)
  if(scene STREQUAL "default")
    set(scene "")
  endif()
  add_test(NAME "render: ${name}"
    COMMAND ${CMAKE_COMMAND}
      -DSANDBOX=$<TARGET_FILE:sandbox>
      -DCOMPARE=$<TARGET_FILE:render_compare>
      -DNAME=${name} "-DSCENE=${scene}" -DFRAMES=${frames}
      -DGOLDEN_DIR=${SD_RENDER_GOLDEN_DIR}
      -DOUT_DIR=${SD_RENDER_OUT_DIR}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/RunRenderTest.cmake)
  set_tests_properties("render: ${name}" PROPERTIES LABELS render TIMEOUT 180 RUN_SERIAL TRUE)
endforeach()

# Ray tracing and DLSS look different on every GPU and driver, so no golden images: these only
# check that the frames render without an error. Without support the engine falls back to TAA.
set(SD_NATIVE_CASES
  "rt:gfx:--rt --dlss off"
  "rt skinned:anim:--rt --dlss off"
  "rt terrain:terrain:--rt --dlss off"
  "dlss:gfx:--dlss quality"
  "rt dlss:gfx:--rt --dlss quality"
  "rt dlss terrain:terrain:--rt --dlss performance"
  "rt dlss particles:particles:--rt --dlss dlaa"
  "rt dlss room:room:--rt --dlss performance"
  "rt dlss fluid:fluid:--rt --dlss quality")
foreach(case IN LISTS SD_NATIVE_CASES)
  string(REPLACE ":" ";" _c "${case}")
  list(GET _c 0 name)
  list(GET _c 1 scene)
  list(GET _c 2 args)
  separate_arguments(args)
  string(REPLACE " " "_" file "${name}")
  add_test(NAME "render native: ${name}"
    COMMAND sandbox --hidden --novsync --size 1280x720 --frames 40 ${args} --capture ${SD_RENDER_OUT_DIR}/native_${file}.png)
  set_tests_properties("render native: ${name}" PROPERTIES LABELS render TIMEOUT 180 RUN_SERIAL TRUE
    ENVIRONMENT "SD_SANDBOX_SCENE=${scene}" FAIL_REGULAR_EXPRESSION "\\[error\\]")
endforeach()
