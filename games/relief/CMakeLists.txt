add_executable(relief src/main.cpp)
target_link_libraries(relief PRIVATE Standard::Engine)
if(WIN32)
  set_target_properties(relief PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()

# Copy assets next to the executable.
add_custom_command(TARGET relief POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:relief>/assets)

sd_add_selftest(relief-ending-b TARGET relief ARGS --selftest)
sd_add_selftest(relief-ending-a TARGET relief ARGS --selftest-a)
