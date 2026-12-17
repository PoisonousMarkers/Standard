# LAMPLIT: an incremental / idle game on the Standard engine (see games/lamplit/DESIGN.md).
# The C++ side hosts the harbour diorama and the Luau game script (assets/scripts/game.luau).
add_executable(lamplit src/main.cpp)
target_link_libraries(lamplit PRIVATE Standard::Engine)
if(WIN32)
  set_target_properties(lamplit PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Copy assets next to the executable. Every app shares bin/, so the game's assets go to
# bin/lamplit_assets (main.cpp points sd::assets::setRoot there) instead of bin/assets.
add_custom_command(TARGET lamplit POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:lamplit>/lamplit_assets)

# "gameplay: lamplit": simulates hours of play, buys, prestiges, saves, reloads and checks
# offline progress; exits 0 on success (needs SD_RENDER_TESTS, like the render tests).
sd_add_selftest(lamplit TARGET lamplit ARGS --selftest)
