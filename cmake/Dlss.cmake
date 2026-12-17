# NVIDIA DLSS (Super Resolution, DLAA, Ray Reconstruction). Optional: without the SDK the engine
# builds the same and falls back to TAA.
#
# The SDK is not in the repository: its license (NVIDIA RTX SDKs) has to be accepted by whoever
# downloads it, from https://github.com/NVIDIA/DLSS. Unpack it into build/nvidia-dlss-<version>,
# or point SD_DLSS_SDK_DIR at it. Never commit it.
set(SD_HAVE_DLSS OFF)
if(WIN32 AND SD_D3D12_INTEROP AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  file(GLOB _sd_dlss_dirs ${CMAKE_SOURCE_DIR}/build/nvidia-dlss-*)
  list(SORT _sd_dlss_dirs ORDER DESCENDING)
  find_path(SD_DLSS_SDK_DIR NAMES include/nvsdk_ngx.h HINTS ${_sd_dlss_dirs} NO_DEFAULT_PATH
            DOC "Folder of NVIDIA's DLSS SDK (optional)")
  if(SD_DLSS_SDK_DIR)
    set(SD_HAVE_DLSS ON)
  endif()
endif()
message(STATUS "DLSS: ${SD_HAVE_DLSS} (${SD_DLSS_SDK_DIR})")

# Links DLSS into <target> and puts its DLLs next to the executables.
function(sd_add_dlss target)
  if(NOT SD_HAVE_DLSS)
    return()
  endif()
  set(_lib ${SD_DLSS_SDK_DIR}/lib/Windows_x86_64)
  # nvsdk_ngx_helpers.h includes the CUDA helpers, which a copy of only the Direct3D files lacks.
  # The SDK's own file, where there is one, is found first.
  file(WRITE ${CMAKE_BINARY_DIR}/ngx_stub/nvsdk_ngx_helpers_cuda.h "// Not used.\n")
  target_include_directories(${target} PRIVATE ${CMAKE_BINARY_DIR}/ngx_stub)
  target_include_directories(${target} SYSTEM PRIVATE ${SD_DLSS_SDK_DIR}/include)
  target_compile_definitions(${target} PRIVATE SD_HAVE_DLSS=1)
  target_link_libraries(${target} PRIVATE
    $<IF:$<CONFIG:Debug>,${_lib}/x64/nvsdk_ngx_d_dbg.lib,${_lib}/x64/nvsdk_ngx_d.lib>)
  get_property(_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  set(_bin ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
  if(_multi)
    set(_bin ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>)
  endif()
  add_custom_target(${target}_dlss ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_bin}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_lib}/rel/nvngx_dlss.dll ${_lib}/rel/nvngx_dlssd.dll ${_bin}
    VERBATIM)
  add_dependencies(${target} ${target}_dlss)
endfunction()
