# WRACKLINE (working title): the movement and shooting test for the robot extraction shooter.
# The game is a library (everything but main) so the tests can link it too.
file(GLOB WL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
list(FILTER WL_SOURCES EXCLUDE REGEX "/main\\.cpp$")
add_library(wrackline_game STATIC ${WL_SOURCES})
target_include_directories(wrackline_game PUBLIC src)
target_link_libraries(wrackline_game PUBLIC Standard::Engine)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
add_executable(wrackline src/main.cpp)
target_link_libraries(wrackline PRIVATE wrackline_game)
if(WIN32)
  set_target_properties(wrackline PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Assets go to bin/wrackline_assets (main.cpp points the engine there): bin/ is shared by
# every app, and the sandbox already owns bin/assets.
add_custom_command(TARGET wrackline POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:wrackline>/wrackline_assets)

# "gameplay: wrackline": a scripted run through the real scene (needs SD_RENDER_TESTS).
sd_add_selftest(wrackline TARGET wrackline ARGS --selftest --hidden TIMEOUT 600)
endif()

if(SD_BUILD_TESTS)
  file(GLOB WL_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp)
  add_executable(wrackline_tests ${WL_TESTS})
  target_link_libraries(wrackline_tests PRIVATE wrackline_game doctest::doctest)
  target_compile_definitions(wrackline_tests PRIVATE WL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/data")
  include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
  doctest_discover_tests(wrackline_tests TEST_PREFIX "wrackline: " PROPERTIES LABELS unit ADD_LABELS 1)
endif()
