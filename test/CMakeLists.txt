cmake_minimum_required(VERSION 3.16)
project(cyclic_buffer)
set(CMAKE_CXX_STANDARD 20)

enable_testing()

find_package(Threads REQUIRED)
find_package(GTest REQUIRED)

add_executable(tests tests.cpp)

target_include_directories(tests
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)

target_link_libraries(tests
  PRIVATE
    gtest
    gtest_main
    pthread
)
