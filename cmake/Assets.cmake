# sd_add_assets(<target> <source_dir> [FOLDER <name>])
#
# Copies <source_dir> next to the executable after every build, into <exe dir>/<name>
# (default "<target>_assets"). Every app builds into the same bin/ folder, so apps that
# each copied to bin/assets would overwrite each other's files; give each its own folder
# and point the app at it:
#   sd_add_assets(mygame ${CMAKE_CURRENT_SOURCE_DIR}/assets)   # -> bin/mygame_assets
#   cfg.assetsFolder = "mygame_assets";                          // AppConfig, before Application
# (or sd::assets::setRoot(sd::assets::baseDir() + "mygame_assets/") before the Application).
# The sandbox keeps the default bin/assets.
function(sd_add_assets target source_dir)
  cmake_parse_arguments(ARG "" "FOLDER" "" ${ARGN})
  if(NOT ARG_FOLDER)
    set(ARG_FOLDER ${target}_assets)
  endif()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${source_dir} $<TARGET_FILE_DIR:${target}>/${ARG_FOLDER}
    VERBATIM)
endfunction()
