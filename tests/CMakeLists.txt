add_executable(engine_tests test_main.cpp test_math.cpp test_geometry.cpp test_timestep.cpp test_world.cpp test_input.cpp test_mesh.cpp test_audio.cpp test_reflection.cpp test_scenefile.cpp)
target_link_libraries(engine_tests PRIVATE Standard::Engine doctest::doctest)
add_test(NAME engine_tests COMMAND engine_tests)
