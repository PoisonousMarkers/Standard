# The game as a library (everything but main), so an editor build can link it too.
add_library(relief_game STATIC src/Relief.cpp src/Relief.h)
target_include_directories(relief_game PUBLIC src)
target_link_libraries(relief_game PUBLIC Standard::Engine)

add_executable(relief src/main.cpp)
target_link_libraries(relief PRIVATE relief_game)
if(WIN32)
  set_target_properties(relief PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Copy assets next to the executable.
add_custom_command(TARGET relief POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:relief>/assets)

# The room-kit house takes ~10-11 min per ending under lavapipe; the 600 s default is too short.
sd_add_selftest(relief-ending-b TARGET relief ARGS --selftest TIMEOUT 1800)
sd_add_selftest(relief-ending-a TARGET relief ARGS --selftest-a TIMEOUT 1800)

# RELIEF in the editor: open the house, edit it and its data, press Play.
if(SD_BUILD_EDITOR)
  add_executable(relief_editor editor/main.cpp)
  target_link_libraries(relief_editor PRIVATE Standard::Editor relief_game)
  target_compile_definitions(relief_editor PRIVATE RELIEF_PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/")
  if(WIN32)
    set_target_properties(relief_editor PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
  endif()
endif()
