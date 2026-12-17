# sd_add_assets(<target> <source_dir> [FOLDER <name>])
#
# Copies <source_dir> next to the executable, into <exe dir>/<name> (default
# "<target>_assets"): when the target is built for the first time, after every link, and
# whenever a file under <source_dir> changes (building the target copies an edited
# script, model or picture even when no code changed). Every app builds into the same bin/
# folder, so apps that each copied to bin/assets would overwrite each other's files; give
# each its own folder and point the app at it:
#   sd_add_assets(mygame ${CMAKE_CURRENT_SOURCE_DIR}/assets)   # -> bin/mygame_assets
#   cfg.assetsFolder = "mygame_assets";                          // AppConfig, before Application
# (or sd::assets::setRoot(sd::assets::baseDir() + "mygame_assets/") before the Application).
# New files are picked up when CMake runs again (the build does that by itself: the file
# list is globbed with CONFIGURE_DEPENDS). Files deleted from <source_dir> stay in the copy.
# The sandbox keeps the default bin/assets.
function(sd_add_assets target source_dir)
  cmake_parse_arguments(ARG "" "FOLDER" "" ${ARGN})
  if(NOT ARG_FOLDER)
    set(ARG_FOLDER ${target}_assets)
  endif()
  file(GLOB_RECURSE asset_files CONFIGURE_DEPENDS ${source_dir}/*)
  set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${target}_${ARG_FOLDER}.stamp)
  set(copy ${CMAKE_COMMAND} -E copy_directory ${source_dir} $<TARGET_FILE_DIR:${target}>/${ARG_FOLDER})
  # Edited assets: a stamp that depends on every file, built before the target.
  add_custom_command(OUTPUT ${stamp}
    COMMAND ${copy}
    COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
    DEPENDS ${asset_files}
    COMMENT "Copying ${target} assets to ${ARG_FOLDER}"
    VERBATIM)
  add_custom_target(${target}_copy_assets DEPENDS ${stamp})
  add_dependencies(${target} ${target}_copy_assets)
  # A new executable (its folder may have been emptied since the stamp was made).
  add_custom_command(TARGET ${target} POST_BUILD COMMAND ${copy} VERBATIM)
endfunction()
