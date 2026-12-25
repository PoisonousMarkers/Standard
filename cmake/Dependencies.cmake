# Third-party dependencies, fetched at configure time (no package manager needed).
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- SDL3: window, input, timing, filesystem, GPU API ---------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.22
  GIT_SHALLOW TRUE)

# --- GLM: vector / matrix math ---------------------------------------------------
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_ENABLE_CXX_20 ON CACHE BOOL "" FORCE)
FetchContent_Declare(glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG 1.0.3
  GIT_SHALLOW TRUE)

# --- EnTT: entity component system ---------------------------------------------
FetchContent_Declare(EnTT
  GIT_REPOSITORY https://github.com/skypjack/entt.git
  GIT_TAG v4.0.0
  GIT_SHALLOW TRUE)

# --- spdlog: logging --------------------------------------------------------------
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog.git
  GIT_TAG v1.17.0
  GIT_SHALLOW TRUE)

# --- stb: stb_easy_font (debug text), stb_image, stb_image_write ----------------
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG master
  GIT_SHALLOW TRUE)

# --- nlohmann/json: scene files ---------------------------------------------------
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.12.0
  GIT_SHALLOW TRUE)

# --- fastgltf: glTF 2.0 / GLB model loading (Blender exports) -------------------
set(FASTGLTF_COMPILE_AS_CPP20 ON CACHE BOOL "" FORCE)
FetchContent_Declare(fastgltf
  GIT_REPOSITORY https://github.com/spnda/fastgltf.git
  GIT_TAG v1.0.2
  GIT_SHALLOW TRUE)

# --- Jolt Physics: rigid bodies, queries, character controller (MIT) -------------
# Its CMake project lives in Build/. Samples, tests and the viewer are only built
# when Jolt is the top-level project, so nothing else needs switching off.
option(SD_PHYSICS_AVX2 "Compile Jolt (and the engine) for AVX2/FMA CPUs instead of the SSE4.2 baseline" OFF)
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE) # /MD like every other target
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)    # LTO objects would not link with ours
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)             # no -Werror on a dependency
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)          # the build type decides
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)                 # the engine derives from Jolt classes with RTTI on
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)                    # GPU compute backends: unused
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
foreach(isa USE_AVX USE_AVX2 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD)
  set(${isa} ${SD_PHYSICS_AVX2} CACHE BOOL "" FORCE)
endforeach()
set(USE_AVX512 OFF CACHE BOOL "" FORCE)
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG v5.7.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR Build
  SYSTEM)

# --- Luau: gameplay scripting (MIT). Only the VM, compiler and AST libraries -------
# Luau's own CMake project also defines the analyzer, native codegen, CLI and tests.
# It is added EXCLUDE_FROM_ALL, so only what the engine links (Luau.VM, Luau.Compiler
# and their dependencies Luau.Ast / Luau.Common) is ever built, and SYSTEM, so its
# headers raise no warnings in our code.
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_WEB OFF CACHE BOOL "" FORCE)
set(LUAU_WERROR OFF CACHE BOOL "" FORCE)      # no warnings-as-errors on a dependency
set(LUAU_STATIC_CRT OFF CACHE BOOL "" FORCE)  # /MD like every other target
set(LUAU_EXTERN_C OFF CACHE BOOL "" FORCE)    # C++ linkage: script errors are C++ exceptions
FetchContent_Declare(luau
  GIT_REPOSITORY https://github.com/luau-lang/luau.git
  GIT_TAG 0.750
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake) # added by hand below, to pass EXCLUDE_FROM_ALL

# --- Recast & Detour: navmesh build, path queries, crowds (zlib) -----------------
# Added EXCLUDE_FROM_ALL so only the libraries the engine links (Recast, Detour,
# DetourCrowd) are built, and SYSTEM so their headers raise no warnings in our code.
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(recastnavigation
  GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
  GIT_TAG v1.6.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake) # added by hand below, to pass EXCLUDE_FROM_ALL

# --- bc7enc: compresses pictures for the graphics card (MIT / public domain) ------
FetchContent_Declare(bc7enc
  GIT_REPOSITORY https://github.com/richgel999/bc7enc_rdo.git
  GIT_TAG b9438627eef73a1157e84201b6fa6eb2ffd6d9f0
  SOURCE_SUBDIR no-cmake) # only one file of it is wanted, see below

FetchContent_MakeAvailable(SDL3 glm EnTT spdlog stb fastgltf nlohmann_json JoltPhysics luau recastnavigation bc7enc)
include(${CMAKE_CURRENT_LIST_DIR}/SdlInterop.cmake)
add_subdirectory(${luau_SOURCE_DIR} ${luau_BINARY_DIR} EXCLUDE_FROM_ALL SYSTEM)
# Its CMakeLists still asks for CMake 3.0 policies, which CMake 4 refuses without this.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(${recastnavigation_SOURCE_DIR} ${recastnavigation_BINARY_DIR} EXCLUDE_FROM_ALL SYSTEM)
if(NOT MSVC)
  # Its grid hashes a place by letting an int wrap round: make that defined, and no matter for the sanitizer.
  target_compile_options(DetourCrowd PRIVATE -fwrapv -fno-sanitize=signed-integer-overflow)
endif()
unset(CMAKE_POLICY_VERSION_MINIMUM)

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

add_library(bc7enc STATIC ${bc7enc_SOURCE_DIR}/bc7enc.cpp ${bc7enc_SOURCE_DIR}/bc7decomp.cpp)
target_include_directories(bc7enc SYSTEM PUBLIC ${bc7enc_SOURCE_DIR})

if(SD_PROFILE)
  # --- Tracy: frame profiler client (only with SD_PROFILE=ON; zero cost otherwise) ---
  set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
  set(TRACY_ON_DEMAND ON CACHE BOOL "Only collect while the Tracy GUI is connected")
  FetchContent_Declare(tracy
    GIT_REPOSITORY https://github.com/wolfpld/tracy.git
    GIT_TAG v0.15.0
    GIT_SHALLOW TRUE
    SYSTEM)
  FetchContent_MakeAvailable(tracy)
endif()

if(SD_BUILD_TESTS)
  FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.5.3
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(doctest)
endif()

if(SD_BUILD_EDITOR)
  # --- Dear ImGui (docking branch) and ImGuizmo: editor UI only -------------------
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake) # no CMake project; the target is defined below
  FetchContent_Declare(imguizmo
    GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
    GIT_TAG 5b473bc30438dc128520b90b688745bca85c4a91
    SOURCE_SUBDIR no-cmake)
  FetchContent_MakeAvailable(imgui imguizmo)

  add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp
    ${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp)
  target_include_directories(imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp ${imguizmo_SOURCE_DIR}/src)
  target_link_libraries(imgui PUBLIC SDL3::SDL3)
endif()
