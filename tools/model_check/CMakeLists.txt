# Lists what the engine makes of a model built from parts (scene/ModelParts.h): run it on a
# .glb before it goes into a game. "model_check rover.glb"
add_executable(model_check main.cpp)
target_link_libraries(model_check PRIVATE Standard::Engine)
