# Shader build: HLSL sources in shaders/ are compiled to
#   - DXIL  (D3D12 backend) with dxc, found in the Windows SDK or Vulkan SDK
#   - SPIR-V (Vulkan backend) with glslangValidator or a SPIR-V capable dxc
# When no SPIR-V compiler is found, the prebuilt .spv files in shaders/prebuilt are used.
# Output goes to <bin>/shaders/<name>.<stage>.{dxil,spv}.

set(SD_SHADER_SOURCE_DIR ${CMAKE_SOURCE_DIR}/shaders)
# Multi-config generators (Visual Studio) put executables in bin/<Config>/.
get_property(_sd_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_sd_multi)
  set(SD_SHADER_OUTPUT_DIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>/shaders)
else()
  set(SD_SHADER_OUTPUT_DIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/shaders)
endif()

# Windows SDK ships dxc.exe under "Windows Kits/10/bin/<version>/x64".
set(_sd_dxc_hints)
if(WIN32)
  file(GLOB _sd_sdk_bins "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/10.*/x64")
  list(SORT _sd_sdk_bins ORDER DESCENDING)
  list(APPEND _sd_dxc_hints ${_sd_sdk_bins})
endif()
if(DEFINED ENV{VULKAN_SDK})
  list(PREPEND _sd_dxc_hints "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
endif()

find_program(SD_DXC NAMES dxc HINTS ${_sd_dxc_hints})
find_program(SD_GLSLANG NAMES glslangValidator glslang HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

# Does this dxc know how to emit SPIR-V? (the Windows SDK build does not, although
# it lists -spirv in --help). Find out by compiling a tiny shader.
set(SD_DXC_SPIRV OFF)
if(SD_DXC)
  set(_sd_probe_dir ${CMAKE_BINARY_DIR}/shader_probe)
  file(MAKE_DIRECTORY ${_sd_probe_dir})
  file(WRITE ${_sd_probe_dir}/probe.hlsl "float4 main() : SV_Target0 { return 1.0; }\n")
  execute_process(
    COMMAND ${SD_DXC} -spirv -T ps_6_0 -E main -Fo ${_sd_probe_dir}/probe.spv ${_sd_probe_dir}/probe.hlsl
    RESULT_VARIABLE _sd_probe_result OUTPUT_QUIET ERROR_QUIET)
  if(_sd_probe_result EQUAL 0 AND EXISTS ${_sd_probe_dir}/probe.spv)
    set(SD_DXC_SPIRV ON)
  endif()
endif()

set(SD_HAVE_DXIL OFF)
if(SD_DXC AND WIN32)
  set(SD_HAVE_DXIL ON)
endif()

message(STATUS "Shaders: dxc=${SD_DXC} (spirv=${SD_DXC_SPIRV}) glslang=${SD_GLSLANG} dxil=${SD_HAVE_DXIL}")

# sd_add_shaders(<target> <name> ...) where each name has <name>.vert.hlsl and <name>.frag.hlsl
function(sd_add_shaders target)
  set(outputs)
  foreach(name IN LISTS ARGN)
    foreach(stage vert frag)
      set(src ${SD_SHADER_SOURCE_DIR}/${name}.${stage}.hlsl)
      if(stage STREQUAL "vert")
        set(profile vs_6_0)
        set(gstage vert)
      else()
        set(profile ps_6_0)
        set(gstage frag)
      endif()
      set(spv ${SD_SHADER_OUTPUT_DIR}/${name}.${stage}.spv)
      set(dxil ${SD_SHADER_OUTPUT_DIR}/${name}.${stage}.dxil)
      set(common ${SD_SHADER_SOURCE_DIR}/common.hlsli)

      if(SD_GLSLANG)
        add_custom_command(OUTPUT ${spv}
          COMMAND ${CMAKE_COMMAND} -E make_directory ${SD_SHADER_OUTPUT_DIR}
          COMMAND ${SD_GLSLANG} -D -V -S ${gstage} -e main --target-env vulkan1.0 --auto-sampled-textures -o ${spv} ${src}
          DEPENDS ${src} ${common} VERBATIM)
      elseif(SD_DXC_SPIRV)
        add_custom_command(OUTPUT ${spv}
          COMMAND ${CMAKE_COMMAND} -E make_directory ${SD_SHADER_OUTPUT_DIR}
          COMMAND ${SD_DXC} -spirv -T ${profile} -E main -fspv-preserve-bindings -DSD_DXC_SPIRV=1 -Fo ${spv} ${src}
          DEPENDS ${src} ${common} VERBATIM)
      else()
        add_custom_command(OUTPUT ${spv}
          COMMAND ${CMAKE_COMMAND} -E copy ${SD_SHADER_SOURCE_DIR}/prebuilt/${name}.${stage}.spv ${spv}
          DEPENDS ${SD_SHADER_SOURCE_DIR}/prebuilt/${name}.${stage}.spv VERBATIM)
      endif()
      list(APPEND outputs ${spv})

      if(SD_HAVE_DXIL)
        add_custom_command(OUTPUT ${dxil}
          COMMAND ${CMAKE_COMMAND} -E make_directory ${SD_SHADER_OUTPUT_DIR}
          COMMAND ${SD_DXC} -T ${profile} -E main -Fo ${dxil} ${src}
          DEPENDS ${src} ${common} VERBATIM)
        list(APPEND outputs ${dxil})
      endif()
    endforeach()
  endforeach()
  add_custom_target(${target} ALL DEPENDS ${outputs})
endfunction()
