# HOLLOW ORCHARD: a first-person orchard sim with something underneath (GDD in Figma; see
# README.md). The game is a library (everything but main) so tests and an editor build can
# link it too.
add_library(hollow_orchard_game STATIC
  src/OrchardUi.h src/OrchardUi.cpp src/OrchardMenu.cpp src/PlayerSettings.h src/PlayerSettings.cpp
  src/Calendar.h src/TreeSim.cpp src/TreeSim.h src/TreeMesh.cpp src/TreeMesh.h
  src/Orchard.h src/Orchard.cpp src/OrchardPlay.cpp src/OrchardBurr.cpp src/OrchardHints.cpp
  src/OrchardHud.cpp src/OrchardSave.cpp
  src/OrchardScenery.cpp src/OrchardLod.cpp src/Tuning.h src/Tuning.cpp)
target_include_directories(hollow_orchard_game PUBLIC src)
target_link_libraries(hollow_orchard_game PUBLIC Standard::Engine)

add_executable(hollow_orchard src/main.cpp)
target_link_libraries(hollow_orchard PRIVATE hollow_orchard_game)
# The settings panel (F1) draws with the editor's ImGui and fonts: no editor, no panel.
if(TARGET Standard::TuningPanel)
  target_link_libraries(hollow_orchard PRIVATE Standard::TuningPanel)
  target_compile_definitions(hollow_orchard PRIVATE HO_TUNING_PANEL=1)
  add_custom_command(TARGET hollow_orchard POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/editor/fonts $<TARGET_FILE_DIR:hollow_orchard>/fonts)
endif()
if(WIN32)
  set_target_properties(hollow_orchard PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Assets go to bin/hollow_orchard_assets (main.cpp points the engine there): bin/ is shared
# by every app, and the sandbox already owns bin/assets.
add_custom_command(TARGET hollow_orchard POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:hollow_orchard>/hollow_orchard_assets)

# "gameplay: hollow-orchard": a scripted first year through the real scene (needs
# SD_RENDER_TESTS, like the render tests).
sd_add_selftest(hollow-orchard TARGET hollow_orchard ARGS --selftest --hidden TIMEOUT 900)

if(SD_BUILD_TESTS)
  add_executable(hollow_orchard_tests tests/test_treesim.cpp tests/test_settings.cpp)
  target_link_libraries(hollow_orchard_tests PRIVATE hollow_orchard_game doctest::doctest)
  include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
  doctest_discover_tests(hollow_orchard_tests TEST_PREFIX "hollow orchard: " PROPERTIES LABELS unit ADD_LABELS 1)
endif()
