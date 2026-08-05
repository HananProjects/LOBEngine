include(GoogleTest)

# M0 smoke test only — real suites (core/, protocol/, concurrency/, integration/) land starting M1.
add_executable(lobengine_smoke_test smoke_test.cpp)
target_link_libraries(lobengine_smoke_test PRIVATE lobengine_core GTest::gtest_main)
gtest_discover_tests(lobengine_smoke_test)
