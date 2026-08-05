#include <gtest/gtest.h>

// Proves the CMake + GoogleTest toolchain works end-to-end. Deleted once
// M1's real test suites (core/, protocol/, concurrency/, integration/) exist.
TEST(Scaffold, ToolchainBuilds) {
    EXPECT_EQ(1 + 1, 2);
}
