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

add_library(lobengine_core
    src/core/order_book.cpp
    src/core/matching_engine.cpp
)
target_include_directories(lobengine_core PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_core PUBLIC lobengine_options)

find_package(Threads REQUIRED)

# Header-only: SPSCRingBuffer<T> is a template. Threads::Threads is here
# (not just on the tests target) since anything using this queue across
# threads needs it, not just the test binary.
add_library(lobengine_concurrency INTERFACE)
target_include_directories(lobengine_concurrency INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_concurrency INTERFACE lobengine_options Threads::Threads)

# protocol/ only needs core/types.hpp's type aliases (header-only, no link
# dependency on lobengine_core) — see CLAUDE.md's "core/ never depends on
# protocol/" convention; this is the reverse, always-fine direction.
add_library(lobengine_protocol
    src/protocol/fix_lite.cpp
    src/protocol/market_data.cpp
)
target_include_directories(lobengine_protocol PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_protocol PUBLIC lobengine_options)

add_library(lobengine_net
    src/net/udp_socket.cpp
)
target_include_directories(lobengine_net PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_net PUBLIC lobengine_options)

# Exchange side (M4): gateway, matching-engine thread loop, MD publisher —
# the "simulated exchange" boxes in CLAUDE.md's architecture diagram.
add_library(lobengine_exchange
    src/exchange/order_gateway.cpp
    src/exchange/matching_loop.cpp
    src/exchange/md_publisher.cpp
)
target_include_directories(lobengine_exchange PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_exchange PUBLIC
    lobengine_options
    lobengine_core
    lobengine_protocol
    lobengine_net
    lobengine_concurrency
)

# Client side (M4): feed handler (MarketDataBookView, header-only) +
# market-maker strategy client — the "feed handler -> strategy client"
# boxes in CLAUDE.md's architecture diagram.
add_library(lobengine_strategy
    src/strategy/market_maker.cpp
)
target_include_directories(lobengine_strategy PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lobengine_strategy PUBLIC lobengine_options lobengine_protocol lobengine_net)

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
