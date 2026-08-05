cmake_minimum_required(VERSION 3.24)
project(LOBEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Sanitizers)

option(LOBENGINE_BUILD_TESTS "Build the GoogleTest suite" ON)
option(LOBENGINE_BUILD_BENCH "Build benchmark binaries" ON)

# Shared compile options (warnings + sanitizer flags) for every LOBEngine target.
add_library(lobengine_options INTERFACE)
lobengine_set_warnings(lobengine_options)
lobengine_enable_sanitizers(lobengine_options)

# Header-only interface library exposing include/. Gains real .cpp sources starting M1.
add_library(lobengine_core INTERFACE)
target_include_directories(lobengine_core INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_core INTERFACE lobengine_options)

if(LOBENGINE_BUILD_TESTS)
    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2
    )
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    add_subdirectory(tests)
endif()

if(LOBENGINE_BUILD_BENCH)
    add_subdirectory(bench)
endif()
