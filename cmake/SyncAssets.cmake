# cmake -DSRC=<folder> -DDST=<folder> -P SyncAssets.cmake
#
# Makes DST a mirror of SRC (sd_add_assets runs it): files that are new or changed are
# copied (unchanged ones are left alone, so a running game's hot reload only sees real
# edits) and files that are no longer in SRC are deleted from DST, so a script, model or
# picture removed from the sources can't keep being loaded from the copy.
if(NOT SRC OR NOT DST)
  message(FATAL_ERROR "SyncAssets.cmake: pass -DSRC=<folder> -DDST=<folder>")
endif()
file(GLOB_RECURSE src_files LIST_DIRECTORIES false RELATIVE "${SRC}" "${SRC}/*")
foreach(f IN LISTS src_files)
  get_filename_component(dir "${DST}/${f}" DIRECTORY)
  file(MAKE_DIRECTORY "${dir}")
  file(COPY_FILE "${SRC}/${f}" "${DST}/${f}" ONLY_IF_DIFFERENT)
endforeach()
if(IS_DIRECTORY "${DST}")
  file(GLOB_RECURSE dst_files LIST_DIRECTORIES false RELATIVE "${DST}" "${DST}/*")
  foreach(f IN LISTS dst_files)
    if(NOT EXISTS "${SRC}/${f}")
      file(REMOVE "${DST}/${f}")
    endif()
  endforeach()
  # Folders left empty by those deletions.
  file(GLOB_RECURSE dst_dirs LIST_DIRECTORIES true RELATIVE "${DST}" "${DST}/*")
  list(SORT dst_dirs ORDER DESCENDING) # deepest first
  foreach(d IN LISTS dst_dirs)
    if(IS_DIRECTORY "${DST}/${d}" AND NOT IS_DIRECTORY "${SRC}/${d}")
      file(GLOB left "${DST}/${d}/*")
      if(NOT left)
        file(REMOVE_RECURSE "${DST}/${d}") # empty: only the folder goes
      endif()
    endif()
  endforeach()
endif()
