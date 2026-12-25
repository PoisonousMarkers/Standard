cmake_minimum_required(VERSION 3.25)
project(Standard VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Put every executable in one folder so assets/ and shaders/ sit next to them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(SD_BUILD_SANDBOX "Build the sandbox app" ON)
option(SD_BUILD_TESTS "Build unit tests" ON)
option(SD_BUILD_EDITOR "Build the editor" ON)
option(SD_BUILD_BENCH "Build the engine CPU benchmarks (bench/)" ON)
option(SD_BUILD_GAMES "Build the games in games/" ON)
option(SD_PROFILE "Build with the Tracy profiler client (connect the Tracy GUI to a running game)" OFF)
set(SD_SANITIZE "" CACHE STRING "Sanitizers for engine, sandbox and tests, e.g. address,undefined (GCC/Clang) or address (MSVC)")

if(SD_SANITIZE)
  if(MSVC)
    add_compile_options(/fsanitize=${SD_SANITIZE} /Zi)
  else()
    add_compile_options(-fsanitize=${SD_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=${SD_SANITIZE})
  endif()
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(Dependencies)
include(Shaders)
include(Dlss)
include(Testing)

add_subdirectory(engine)
add_subdirectory(tools/cook) # makes a game's pictures ready for the graphics card

if(SD_BUILD_SANDBOX)
  add_subdirectory(sandbox)
endif()

if(SD_BUILD_EDITOR)
  add_subdirectory(editor)
  add_subdirectory(tools/mcp) # MCP server that connects Claude to the editor
  add_subdirectory(tools/model_viewer) # look at a game's models and play their animations
  add_subdirectory(tools/tuning_panel) # live settings panel that games can attach
endif()

if(SD_BUILD_GAMES)
  add_subdirectory(games/hollow_orchard) # HOLLOW ORCHARD, the orchard sim
  add_subdirectory(games/wrackline)      # WRACKLINE, the robot shooter: movement and shooting test
endif()

if(SD_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(SD_BUILD_BENCH)
  add_subdirectory(bench)
endif()

if(SD_BUILD_GAMES)
  add_subdirectory(games/lamplit) # LAMPLIT, an idle game that stress-tests the engine
endif()
