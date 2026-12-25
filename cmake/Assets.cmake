# sd_add_assets(<target> <source_dir> [FOLDER <name>])
#
# Mirrors <source_dir> next to the executable, into <exe dir>/<name> (default
# "<target>_assets"): when the target is built for the first time, after every link, and
# whenever a file under <source_dir> is added, edited or deleted (building the target
# updates the copy even when no code changed). Only changed files are rewritten, and
# files deleted from <source_dir> are deleted from the copy (cmake/SyncAssets.cmake), so
# don't keep anything else in that folder. Every app builds into the same bin/
# folder, so apps that each copied to bin/assets would overwrite each other's files; give
# each its own folder and point the app at it:
#   sd_add_assets(mygame ${CMAKE_CURRENT_SOURCE_DIR}/assets)   # -> bin/mygame_assets
#   cfg.assetsFolder = "mygame_assets";                          // AppConfig, before Application
# (or sd::assets::setRoot(sd::assets::baseDir() + "mygame_assets/") before the Application).
# New and deleted files are picked up when CMake runs again (the build does that by
# itself: the file list is globbed with CONFIGURE_DEPENDS, and its hash is part of the
# copy command, so a changed list reruns it). The sandbox keeps the default bin/assets.

# With SD_LINK_ASSETS the folder next to the executable is a link to <source_dir> instead of a copy, and nothing is
# compressed (sd_cook_textures): over 2 GB less, for machines without a graphics card and with a small disk (the `cloud`
# preset). Not on Windows, where making a link needs special rights.
option(SD_LINK_ASSETS "Link the assets next to the executables instead of copying them, and don't compress pictures" OFF)

function(sd_add_assets target source_dir)
  cmake_parse_arguments(ARG "" "FOLDER" "" ${ARGN})
  # Resolved here, not at include time: include() variables are scoped to the directory
  # that included this file (engine/), and games call this from their own directories.
  set(SD_SYNC_ASSETS_SCRIPT ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/SyncAssets.cmake)
  if(NOT ARG_FOLDER)
    set(ARG_FOLDER ${target}_assets)
  endif()
  if(SD_LINK_ASSETS)
    set(link ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${ARG_FOLDER})
    if(IS_DIRECTORY ${link} AND NOT IS_SYMLINK ${link})
      message(FATAL_ERROR "SD_LINK_ASSETS: ${link} is a copy from an earlier build. Use a new build folder.")
    endif()
    file(MAKE_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
    file(CREATE_LINK ${source_dir} ${link} SYMBOLIC)
    return()
  endif()
  file(GLOB_RECURSE asset_files CONFIGURE_DEPENDS ${source_dir}/*)
  set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${target}_${ARG_FOLDER}.stamp)
  string(MD5 list_hash "${asset_files}") # in the command: adding or deleting a file reruns it
  set(copy ${CMAKE_COMMAND} -DSRC=${source_dir} -DDST=$<TARGET_FILE_DIR:${target}>/${ARG_FOLDER}
      -DFILES=${list_hash} -P ${SD_SYNC_ASSETS_SCRIPT})
  # Edited assets: a stamp that depends on every file, built before the target.
  add_custom_command(OUTPUT ${stamp}
    COMMAND ${copy}
    COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
    DEPENDS ${asset_files} ${SD_SYNC_ASSETS_SCRIPT}
    COMMENT "Copying ${target} assets to ${ARG_FOLDER}"
    VERBATIM)
  add_custom_target(${target}_copy_assets DEPENDS ${stamp})
  add_dependencies(${target} ${target}_copy_assets)
  # A new executable (its folder may have been emptied since the stamp was made).
  add_custom_command(TARGET ${target} POST_BUILD COMMAND ${copy} VERBATIM)
endfunction()

# sd_cook_textures(<target> [FOLDER <name>])
#
# After sd_add_assets(), in the same CMakeLists: compresses the pictures of the models in that folder for the graphics
# card, into <exe dir>/<name>_cooked (render/CookedImage.h), after every link and whenever an asset changed. A quarter of
# the memory, and loading has nothing to decode. Only pictures that have no file yet are done; files that no model needs
# any more go. A game runs without the folder, too: it decodes the originals then. So Debug and sanitizer builds don't
# cook: without the optimiser it takes many minutes.
function(sd_cook_textures target)
  cmake_parse_arguments(ARG "" "FOLDER" "" ${ARGN})
  if(NOT ARG_FOLDER)
    set(ARG_FOLDER ${target}_assets)
  endif()
  if(SD_SANITIZE OR SD_LINK_ASSETS)
    return()
  endif()
  set(cook "$<IF:$<CONFIG:Debug>,${CMAKE_COMMAND};-E;true,$<TARGET_FILE:sd_cook>;$<TARGET_FILE_DIR:${target}>/${ARG_FOLDER}>")
  set(copied ${CMAKE_CURRENT_BINARY_DIR}/${target}_${ARG_FOLDER}.stamp) # sd_add_assets()'s
  set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${target}_${ARG_FOLDER}_cooked.stamp)
  add_custom_command(OUTPUT ${stamp}
    COMMAND "${cook}"
    COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
    DEPENDS ${copied} sd_cook
    COMMENT "Compressing the pictures of ${target}"
    COMMAND_EXPAND_LISTS VERBATIM)
  add_custom_target(${target}_cook_assets DEPENDS ${stamp})
  add_dependencies(${target}_cook_assets ${target}_copy_assets sd_cook)
  add_dependencies(${target} ${target}_cook_assets)
  # A new executable, or another configuration's folder.
  add_custom_command(TARGET ${target} POST_BUILD COMMAND "${cook}" COMMAND_EXPAND_LISTS VERBATIM)
endfunction()
