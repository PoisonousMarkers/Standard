add_executable(sandbox src/main.cpp src/GraphicsScene.cpp src/AnimationScene.cpp src/ParticleScene.cpp src/NavScene.cpp src/AudioScene.cpp src/UiScene.cpp src/StreamScene.cpp src/TerrainScene.cpp src/ReadingRoomScene.cpp src/RoomMaterials.cpp src/FluidScene.cpp src/StorybookScene.cpp src/MachineScene.cpp)
target_link_libraries(sandbox PRIVATE Standard::Engine)
if(WIN32)
  set_target_properties(sandbox PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT sandbox)
endif()

# Copy assets next to the executable.
add_custom_command(TARGET sandbox POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:sandbox>/assets)
