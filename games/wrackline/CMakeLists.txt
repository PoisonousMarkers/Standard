# WRACKLINE (working title): the movement and shooting test for the robot extraction shooter.
# The game is a library (everything but main) so the tests can link it too.
file(GLOB WL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
list(FILTER WL_SOURCES EXCLUDE REGEX "/main\\.cpp$")
add_library(wrackline_game STATIC ${WL_SOURCES})
target_include_directories(wrackline_game PUBLIC src)
target_link_libraries(wrackline_game PUBLIC Standard::Engine)

add_executable(wrackline src/main.cpp)
target_link_libraries(wrackline PRIVATE wrackline_game)
# The slider panel (F1) draws with the editor's ImGui and fonts: no editor, no panel.
if(TARGET Standard::TuningPanel)
  target_link_libraries(wrackline PRIVATE Standard::TuningPanel)
  target_compile_definitions(wrackline PRIVATE WL_TUNING_PANEL=1)
  add_custom_command(TARGET wrackline POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/editor/fonts $<TARGET_FILE_DIR:wrackline>/fonts)
endif()
if(WIN32)
  set_target_properties(wrackline PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()
sd_add_assets(wrackline ${CMAKE_CURRENT_SOURCE_DIR}/assets) # -> bin/wrackline_assets
sd_cook_textures(wrackline) # -> bin/wrackline_assets_cooked

# "gameplay: wrackline": a scripted run through the real scene (needs SD_RENDER_TESTS).
sd_add_selftest(wrackline TARGET wrackline ARGS --selftest --hidden TIMEOUT 600)
sd_add_selftest(wrackline_raid TARGET wrackline ARGS --raid --selftest --hidden TIMEOUT 600)
sd_add_selftest(wrackline_flats TARGET wrackline ARGS --flats --selftest --hidden --size 480 270 TIMEOUT 1800)
sd_add_selftest(wrackline_loot TARGET wrackline ARGS --loot --selftest --hidden TIMEOUT 600)
sd_add_selftest(wrackline_storage TARGET wrackline ARGS --storage --selftest --hidden TIMEOUT 600)
sd_add_selftest(wrackline_game TARGET wrackline ARGS --game --selftest --hidden TIMEOUT 900)
sd_add_selftest(wrackline_home TARGET wrackline ARGS --home --selftest --hidden TIMEOUT 600)

# Prints kill times for every gun mod and combination: wrackline_mod_table <data folder> [--design-scupper] [--csv]
add_executable(wrackline_mod_table tools/mod_table.cpp)
target_link_libraries(wrackline_mod_table PRIVATE wrackline_game)

# Watches the machines on the real map without a screen: wrackline_fight_lab <assets folder> --plan fight --site keelyard
add_executable(wrackline_fight_lab EXCLUDE_FROM_ALL tools/fight_lab.cpp)
target_link_libraries(wrackline_fight_lab PRIVATE wrackline_game)

if(SD_BUILD_TESTS)
  file(GLOB WL_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp)
  add_executable(wrackline_tests ${WL_TESTS})
  target_link_libraries(wrackline_tests PRIVATE wrackline_game doctest::doctest)
  target_compile_definitions(wrackline_tests PRIVATE WL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/data")
  include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
  doctest_discover_tests(wrackline_tests TEST_PREFIX "wrackline: " PROPERTIES LABELS unit ADD_LABELS 1)

  # Plays many raids in a row and reports how the prices of High Staithe hold up. Run by hand, not a test.
  add_executable(wrackline_market_sim tools/market_sim.cpp)
  target_link_libraries(wrackline_market_sim PRIVATE wrackline_game)
  target_compile_definitions(wrackline_market_sim PRIVATE WL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/data")

  # Checks and tries out what raids are dealt from (assets/data/deal_flats.json). Run by hand, not a test.
  add_executable(wrackline_deal_lab tools/deal_lab.cpp)
  target_link_libraries(wrackline_deal_lab PRIVATE wrackline_game)
  target_compile_definitions(wrackline_deal_lab PRIVATE WL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/data")
endif()

# A separate application sharing the game rig, render assets and editor UI backend.
if(TARGET Standard::Editor)
  add_executable(wrackline_viewer EXCLUDE_FROM_ALL tools/viewer/Viewer.cpp tools/viewer/Motion.cpp tools/viewer/Kit.cpp)
  target_link_libraries(wrackline_viewer PRIVATE wrackline_game Standard::Editor nlohmann_json::nlohmann_json)
  add_dependencies(wrackline_viewer wrackline)
  if(MSVC)
    target_compile_options(wrackline_viewer PRIVATE /utf-8 /permissive-)
  endif()
endif()

if(MSVC_VERSION EQUAL 1950 AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  # Avoid the MSVC 14.50 optimiser stall on the procedural rig in local review builds.
  set_property(SOURCE src/PlayerModel.cpp APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:RelWithDebInfo>:/Od;/Ob0>")
endif()
