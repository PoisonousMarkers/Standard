add_executable(engine_tests test_main.cpp test_math.cpp test_geometry.cpp test_timestep.cpp test_world.cpp test_input.cpp test_mesh.cpp test_audio.cpp test_gltf.cpp)
target_link_libraries(engine_tests PRIVATE Standard::Engine doctest::doctest)
target_compile_definitions(engine_tests PRIVATE SD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME engine_tests COMMAND engine_tests)
