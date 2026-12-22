# Live settings panel for games: sliders for any reflected struct, over the running game. See
# "Tuning panel" in the README. Needs the editor's ImGui, so it is only there with SD_BUILD_EDITOR;
# games check `if(TARGET Standard::TuningPanel)`.
add_library(standard_tuning_panel STATIC src/TuningPanel.cpp src/TuningPanel.h)
add_library(Standard::TuningPanel ALIAS standard_tuning_panel)
target_include_directories(standard_tuning_panel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(standard_tuning_panel PUBLIC Standard::Engine PRIVATE Standard::Editor nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(standard_tuning_panel PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(standard_tuning_panel PRIVATE -Wall -Wextra)
endif()

# "gameplay: tuning-panel": the panel driven with real key and mouse events.
if(SD_RENDER_TESTS)
  add_executable(tuning_panel_selftest src/selftest.cpp)
  target_link_libraries(tuning_panel_selftest PRIVATE Standard::TuningPanel nlohmann_json::nlohmann_json)
  sd_add_selftest(tuning-panel TARGET tuning_panel_selftest ARGS --hidden TIMEOUT 120)
endif()
