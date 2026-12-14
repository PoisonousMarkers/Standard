add_executable(lantern_drift src/main.cpp)
target_link_libraries(lantern_drift PRIVATE Standard::Engine)
if(WIN32)
  set_target_properties(lantern_drift PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Copy assets next to the executable.
add_custom_command(TARGET lantern_drift POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:lantern_drift>/assets)
