# sd_cook <assets folder>: compresses the pictures of the models in it (sd_cook_textures() in cmake/Assets.cmake).
add_executable(sd_cook main.cpp)
target_link_libraries(sd_cook PRIVATE Standard::Engine)
if(NOT MSVC)
  target_compile_options(sd_cook PRIVATE -Wall -Wextra)
endif()
