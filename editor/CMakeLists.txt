# Editor library: games can link Standard::Editor and attach sd::editor::Editor
# to their own Application, so their components and scenes show up in it.
file(GLOB SD_EDITOR_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
add_library(standard_editor STATIC ${SD_EDITOR_SOURCES})
add_library(Standard::Editor ALIAS standard_editor)
target_include_directories(standard_editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(standard_editor PUBLIC Standard::Engine imgui PRIVATE stb nlohmann_json::nlohmann_json)
# UI fonts (Inter, Font Awesome 6 Free Solid; SIL OFL 1.1, see editor/fonts/LICENSE-*.txt).
# Loaded at runtime from <exe dir>/fonts, falling back to the source tree, then to ImGui's default font.
target_compile_definitions(standard_editor PRIVATE SD_EDITOR_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts")
if(MSVC)
  target_compile_options(standard_editor PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(standard_editor PRIVATE -Wall -Wextra)
endif()

# The editor app, with a small example game (Spin / Bob components, WASD player).
add_executable(editor app/main.cpp)
target_link_libraries(editor PRIVATE Standard::Editor)
# Scenes are saved into the source tree (editor/assets) so they can be committed.
target_compile_definitions(editor PRIVATE SD_EDITOR_PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
if(WIN32)
  set_target_properties(editor PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()
add_custom_command(TARGET editor POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:editor>/fonts)

# Scripted checks of the editor's commands (create, undo/redo, duplicate, play/stop, save).
sd_add_selftest(editor TARGET editor ARGS --self-test TIMEOUT 300)
