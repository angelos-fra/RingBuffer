cmake_minimum_required(VERSION 3.13)
project(cyclic_buffer)
set(CMAKE_CXX_STANDARD 20)

enable_testing()

link_directories(/usr/local/lib)

add_executable(tests tests.cpp)

target_include_directories(tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(tests gtest gtest_main pthread)

