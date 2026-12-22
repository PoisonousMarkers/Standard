# Model viewer: browse a game's glTF models in the engine's own renderer (painted look
# included) and play their animation clips. See "Model viewer" in the README.
add_executable(model_viewer src/main.cpp src/Viewer.cpp src/Viewer.h src/ViewerPanels.cpp
  src/ModelFiles.cpp src/ModelFiles.h src/Looks.cpp src/Looks.h)
target_link_libraries(model_viewer PRIVATE Standard::Editor nlohmann_json::nlohmann_json) # the editor's theme, fonts and ImGui
# The repository's games are offered in the Project list, wherever the program is started from.
target_compile_definitions(model_viewer PRIVATE SD_REPO_DIR="${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(model_viewer PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(model_viewer PRIVATE -Wall -Wextra)
endif()
if(WIN32)
  set_target_properties(model_viewer PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()
add_custom_command(TARGET model_viewer POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/editor/fonts $<TARGET_FILE_DIR:model_viewer>/fonts)

# "gameplay: model-viewer": opens the editor's example models, plays, scrubs and switches clips.
sd_add_selftest(model-viewer TARGET model_viewer ARGS --self-test --hidden TIMEOUT 300)
