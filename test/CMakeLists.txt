cmake_minimum_required(VERSION 4.0)

project(Test LANGUAGES CXX)

add_executable(demo demo.cpp)
target_link_libraries(demo yuri_lib)

include(../cmake/compiler_options.cmake)

add_executable(mouse_dispatch_test mouse_dispatch_test.cpp)
target_link_libraries(mouse_dispatch_test PRIVATE yuri_lib)
add_test(NAME mouse_dispatch_test COMMAND mouse_dispatch_test)
