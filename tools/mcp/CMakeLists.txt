# standard_mcp: MCP server (stdio) that connects Claude to a running editor.
# Its defaults (this checkout, this build folder, the editor next to it) are baked
# in, so a copy installed elsewhere still finds them. See README.md.
add_executable(standard_mcp
  standard_mcp.cpp
  Tools.inc
  ${PROJECT_SOURCE_DIR}/engine/src/net/LocalSocket.cpp)
target_include_directories(standard_mcp PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
target_link_libraries(standard_mcp PRIVATE nlohmann_json::nlohmann_json stb)
target_compile_definitions(standard_mcp PRIVATE
  SD_MCP_REPO_DIR="${PROJECT_SOURCE_DIR}"
  SD_MCP_BUILD_DIR="${CMAKE_BINARY_DIR}"
  SD_MCP_CONFIG="$<CONFIG>"
  SD_MCP_EDITOR_PATH="$<TARGET_FILE:editor>"
  SD_MCP_CMAKE="${CMAKE_COMMAND}"
  SD_MCP_CTEST="${CMAKE_CTEST_COMMAND}")
if(WIN32)
  target_link_libraries(standard_mcp PRIVATE ws2_32)
endif()
if(MSVC)
  target_compile_options(standard_mcp PRIVATE /W4 /permissive- /utf-8 /wd4996)
else()
  target_compile_options(standard_mcp PRIVATE -Wall -Wextra)
endif()
