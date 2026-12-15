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
  "terrain:terrain:60")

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
