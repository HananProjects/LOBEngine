include(GoogleTest)

add_executable(lobengine_core_tests
    core/test_order_book.cpp
    core/test_matching_engine.cpp
    core/test_object_pool.cpp
)
target_link_libraries(lobengine_core_tests PRIVATE lobengine_core GTest::gtest_main)
gtest_discover_tests(lobengine_core_tests)
