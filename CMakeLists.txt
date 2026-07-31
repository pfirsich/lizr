cmake_minimum_required(VERSION 3.12.4...4.2.3)

project(lizr)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_EXPORT_COMPILE_COMMANDS on)

add_library(lizr src/lizr.cpp src/delta.cpp)
target_include_directories(lizr PUBLIC include/)

if ((CMAKE_CXX_COMPILER_ID STREQUAL "GNU") OR (CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
    target_compile_options(lizr PRIVATE -Wall -Wextra -pedantic -Wconversion)
    # According to the docs, gcc should not warn about designated initializers, but sadly it does:
    # https://gcc.gnu.org/bugzilla/show_bug.cgi?id=96868
    target_compile_options(lizr PRIVATE -Wno-missing-field-initializers)
    target_compile_options(lizr PRIVATE -fno-rtti -fno-exceptions)
endif()

option(LIZR_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
if(LIZR_BUILD_TESTS)
  add_executable(lizr-test test/main.cpp)
  target_link_libraries(lizr-test PRIVATE lizr)

  add_executable(lizr-delta-test test/delta.cpp)
  target_link_libraries(lizr-delta-test PRIVATE lizr)
endif()
