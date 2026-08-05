#pragma once

#include <chrono>
#include <thread>

namespace lobengine::test_support {

// Polls `condition` every `interval` until it returns true or `timeout`
// elapses. Used by the M4 cross-thread tests to wait for async state
// (a message arriving on another thread, a socket becoming readable)
// without hanging indefinitely if something's actually broken — a bounded
// wait converts a real bug into a timely test failure instead of a stuck
// CI job.
template <typename Condition>
bool poll_until(Condition condition, std::chrono::milliseconds timeout = std::chrono::seconds(2),
                 std::chrono::milliseconds interval = std::chrono::milliseconds(2)) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(interval);
    }
    return condition();
}

}  // namespace lobengine::test_support
