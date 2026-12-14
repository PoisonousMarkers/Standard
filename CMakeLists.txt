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
option(SD_BUILD_DEMOS "Build the demo games" ON)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(Dependencies)
include(Shaders)

add_subdirectory(engine)

if(SD_BUILD_SANDBOX)
  add_subdirectory(sandbox)
endif()

if(SD_BUILD_DEMOS)
  add_subdirectory(demos/lantern_drift)
endif()

if(SD_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
