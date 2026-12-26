cmake_minimum_required(VERSION 3.18)
project(SingleDeck LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets OpenGL OpenGLWidgets)
find_package(SDL2 CONFIG REQUIRED)
include(xbrz.cmake)
add_executable(singledeck main.cpp backend.cpp actors.cpp model.cpp power_art.cpp spawn.cpp "${sd_xbrz_SOURCE_DIR}/xbrz/xbrz.cpp")
target_include_directories(singledeck PRIVATE "${sd_xbrz_SOURCE_DIR}")
target_link_libraries(singledeck PRIVATE Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets SDL2::SDL2 ${CMAKE_DL_LIBS})

# Optional cartridge-backed verification, never bundled with the launcher.
add_executable(material_catalog_test EXCLUDE_FROM_ALL tests/material_catalog.cpp)
target_include_directories(material_catalog_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(material_catalog_test PRIVATE Qt6::Core)

add_executable(course_index_test EXCLUDE_FROM_ALL tests/course_index.cpp)
target_include_directories(course_index_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(course_index_test PRIVATE Qt6::Core)
