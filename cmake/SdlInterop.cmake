# Two changes to SDL's Direct3D 12 backend, made in the fetched source at every configure (older
# copies of them are replaced):
# - Ray tracing and DLSS need the Direct3D 12 objects behind SDL's GPU API, which SDL keeps to
#   itself: a few accessor functions are appended (cmake/patches/sdl_d3d12_interop.c).
# - SDL writes past the end of its descriptor heaps in frames with many materials, which crashes
#   the graphics driver: the room is made before each draw (cmake/patches/sdl_d3d12_heaps.c;
#   tests/test_gpu_descriptors.cpp tries it). Still so in SDL's main branch of December 2026;
#   when it is repaired there, drop this part.
set(_sd_sdl_d3d12 ${sdl3_SOURCE_DIR}/src/gpu/d3d12/SDL_gpu_d3d12.c)

# Puts `text` before the only place where `anchor` stands in _sd_patched.
macro(_sd_insert_before anchor text)
  string(FIND "${_sd_patched}" "${anchor}" _sd_at)
  string(FIND "${_sd_patched}" "${anchor}" _sd_last REVERSE)
  if(_sd_at EQUAL -1 OR NOT _sd_at EQUAL _sd_last)
    message(FATAL_ERROR "SDL's Direct3D 12 backend has changed: '${anchor}' is not there exactly once. "
                        "See whether it still needs cmake/patches/sdl_d3d12_heaps.c.")
  endif()
  string(SUBSTRING "${_sd_patched}" 0 ${_sd_at} _sd_before)
  string(SUBSTRING "${_sd_patched}" ${_sd_at} -1 _sd_after)
  set(_sd_patched "${_sd_before}${text}${_sd_after}")
endmacro()

set(SD_D3D12_INTEROP OFF)
if(WIN32 AND EXISTS ${_sd_sdl_d3d12})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/patches/sdl_d3d12_interop.c ${CMAKE_CURRENT_LIST_DIR}/patches/sdl_d3d12_heaps.c)
  file(READ ${_sd_sdl_d3d12} _sd_source)
  file(READ ${CMAKE_CURRENT_LIST_DIR}/patches/sdl_d3d12_interop.c _sd_patch)
  file(READ ${CMAKE_CURRENT_LIST_DIR}/patches/sdl_d3d12_heaps.c _sd_heaps)
  foreach(_sd_text _sd_source _sd_patch _sd_heaps) # a checkout may have Windows line ends
    string(REPLACE "\r\n" "\n" ${_sd_text} "${${_sd_text}}")
  endforeach()
  set(_sd_patched "${_sd_source}")

  # Back to SDL's own text.
  string(FIND "${_sd_patched}" "\n/* STANDARD_ENGINE_INTEROP" _sd_at)
  if(NOT _sd_at EQUAL -1)
    string(SUBSTRING "${_sd_patched}" 0 ${_sd_at} _sd_patched)
  endif()
  set(_sd_end "/* STANDARD_ENGINE_HEAPS end */\n")
  string(LENGTH "${_sd_end}" _sd_end_length)
  while(TRUE)
    string(FIND "${_sd_patched}" "/* STANDARD_ENGINE_HEAPS begin" _sd_at)
    if(_sd_at EQUAL -1)
      break()
    endif()
    string(SUBSTRING "${_sd_patched}" 0 ${_sd_at} _sd_before)
    string(SUBSTRING "${_sd_patched}" ${_sd_at} -1 _sd_after)
    string(FIND "${_sd_after}" "${_sd_end}" _sd_at)
    math(EXPR _sd_at "${_sd_at} + ${_sd_end_length}")
    string(SUBSTRING "${_sd_after}" ${_sd_at} -1 _sd_after)
    set(_sd_patched "${_sd_before}${_sd_after}")
  endwhile()

  set(_sd_call "/* STANDARD_ENGINE_HEAPS begin */\n")
  _sd_insert_before("static void D3D12_INTERNAL_BindGraphicsResources(\n" "${_sd_heaps}")
  _sd_insert_before("    if (commandBuffer->needVertexBufferBind) {\n"
    "${_sd_call}    StandardD3D12_ReserveForDraw(commandBuffer);\n${_sd_end}")
  _sd_insert_before("    // Bind write-only resources after setting root signature\n"
    "${_sd_call}    StandardD3D12_ReserveForComputePipeline(d3d12CommandBuffer);\n${_sd_end}")
  _sd_insert_before("    if (commandBuffer->needComputeSamplerBind) {\n"
    "${_sd_call}    StandardD3D12_ReserveForDispatch(commandBuffer);\n${_sd_end}")
  set(_sd_patched "${_sd_patched}${_sd_patch}")

  if(NOT _sd_patched STREQUAL _sd_source)
    file(WRITE ${_sd_sdl_d3d12} "${_sd_patched}")
    message(STATUS "SDL: added the Direct3D 12 interop functions and the repair of its descriptor heaps")
  endif()
  set(SD_D3D12_INTEROP ON)
endif()
