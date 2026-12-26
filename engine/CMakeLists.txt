include(Assets) # sd_add_assets() for apps and games (cmake/Assets.cmake)

file(GLOB_RECURSE SD_ENGINE_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)

add_library(standard_engine STATIC ${SD_ENGINE_SOURCES})
add_library(Standard::Engine ALIAS standard_engine)

target_include_directories(standard_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(standard_engine PUBLIC SDL3::SDL3 glm::glm EnTT::EnTT spdlog::spdlog nlohmann_json::nlohmann_json PRIVATE stb bc7enc fastgltf::fastgltf Jolt Luau.VM Luau.Compiler
  RecastNavigation::Recast RecastNavigation::Detour RecastNavigation::DetourCrowd)
# Jolt, Luau and Recast/Detour are PRIVATE: their headers stay out of game code
# (see physics/PhysicsWorld.h, scripting/ScriptEngine.h, navigation/Navigation.h).
target_compile_definitions(standard_engine PUBLIC
  GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL
  $<$<NOT:$<CONFIG:Debug>>:GLM_FORCE_INLINE> # else a product of two matrices is 28 calls: a third of the processor's frame
  SD_HAVE_DXIL=$<BOOL:${SD_HAVE_DXIL}>)
if(WIN32)
  target_link_libraries(standard_engine PUBLIC ws2_32) # net/LocalSocket
  if(MSVC)
    # Paths are UTF-8 strings (SDL's too). Programs that link the engine also get them read as
    # UTF-8 by the C++ library, so saves work for a player whose user name isn't ASCII.
    target_sources(standard_engine INTERFACE
      "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:${CMAKE_CURRENT_SOURCE_DIR}/platform/utf8.manifest>")
  endif()
endif()
if(SD_PROFILE)
  target_link_libraries(standard_engine PUBLIC Tracy::TracyClient) # brings TRACY_ENABLE
  target_compile_definitions(standard_engine PUBLIC SD_PROFILE_TRACY=1)
endif()

if(MSVC)
  target_compile_options(standard_engine PRIVATE /W4 /permissive- /utf-8)
  target_compile_options(standard_engine PUBLIC /Zc:preprocessor) # needed for __VA_OPT__
else()
  target_compile_options(standard_engine PRIVATE -Wall -Wextra)
endif()

sd_add_shaders(standard_shaders
  mesh mesh_skinned prepass shadow overlay fullscreen
  ssao ssao_blur fog fog_blur fog_over probe probe_filter sun_shadow sky taa motion motion_skinned motion_tiles camerafx dof_coc dof_prefilter dof_gather
  skymap skylight bloom_down bloom_up lum lum_down exposure composite stylize particle decal lines ui
  terrain terrain_prepass terrain_probe foliage foliage_prepass
  paintmask paint_tensor paint_guide paint_flat paint_dabs painterly)
# Liquids (render/FluidRenderer.cpp): water volumes and particle liquids.
sd_add_shaders(standard_fluid_shaders
  water water_under fluid_particle fluid_depth fluid_thickness fluid_blur fluid_smooth fluid_composite)
add_dependencies(standard_engine standard_shaders standard_fluid_shaders)

# Ray tracing and DLSS (render/RayTracing.h, render/Dlss.h): native Direct3D 12.
sd_add_native_shaders(standard_native_shaders
  gbuffer.vert gbuffer_skinned.vert gbuffer.frag terrain_gbuffer.frag foliage_gbuffer.frag
  rt_sky.comp rt_skin.comp rt_motion.comp rt_trace.comp rt_composite.comp rt_temporal.comp rt_atrous.comp)
add_dependencies(standard_engine standard_native_shaders)
target_compile_definitions(standard_engine PRIVATE SD_D3D12_INTEROP=$<BOOL:${SD_D3D12_INTEROP}>)
sd_add_dlss(standard_engine)
