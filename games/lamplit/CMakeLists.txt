# LAMPLIT: an incremental / idle game on the Standard engine (see games/lamplit/DESIGN.md).
# The C++ side hosts the harbour diorama; the Luau game is assets/scripts/game.luau and
# assets/scripts/lamplit/*.luau.
add_executable(lamplit src/main.cpp)
target_link_libraries(lamplit PRIVATE Standard::Engine)
if(WIN32)
  set_target_properties(lamplit PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Assets go to bin/lamplit_assets (main.cpp: cfg.assetsFolder), copied again whenever one
# changes.
sd_add_assets(lamplit ${CMAKE_CURRENT_SOURCE_DIR}/assets)

# "gameplay: lamplit": simulates hours of play, buys, prestiges, migrates an old save,
# saves, reloads and checks offline progress; exits 0 on success (needs SD_RENDER_TESTS,
# like the render tests).
sd_add_selftest(lamplit TARGET lamplit ARGS --selftest)
