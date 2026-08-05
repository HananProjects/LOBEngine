include(GoogleTest)

add_executable(lobengine_core_tests
    core/test_order_book.cpp
    core/test_matching_engine.cpp
    core/test_object_pool.cpp
    concurrency/test_spsc_ring_buffer.cpp
    protocol/test_fix_lite.cpp
    protocol/test_market_data.cpp
    net/test_udp_socket.cpp
    strategy/test_market_data_book_view.cpp
    exchange/test_order_gateway.cpp
    exchange/test_matching_loop.cpp
    exchange/test_md_publisher.cpp
    integration/test_end_to_end.cpp
)
target_include_directories(lobengine_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(lobengine_core_tests PRIVATE
    lobengine_core
    lobengine_concurrency
    lobengine_protocol
    lobengine_net
    lobengine_exchange
    lobengine_strategy
    GTest::gtest_main
)
gtest_discover_tests(lobengine_core_tests)
