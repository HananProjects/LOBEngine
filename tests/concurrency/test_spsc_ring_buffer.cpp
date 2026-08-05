#include "lobengine/concurrency/spsc_ring_buffer.hpp"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

using namespace lobengine::concurrency;

TEST(SPSCRingBuffer, CapacityRoundsUpToPowerOfTwo) {
    SPSCRingBuffer<int> buf(10);
    EXPECT_EQ(buf.capacity(), 16u);
}

TEST(SPSCRingBuffer, PushPopPreservesFifoOrder) {
    SPSCRingBuffer<int> buf(8);
    ASSERT_TRUE(buf.try_push(1));
    ASSERT_TRUE(buf.try_push(2));
    ASSERT_TRUE(buf.try_push(3));

    int out = 0;
    ASSERT_TRUE(buf.try_pop(out));
    EXPECT_EQ(out, 1);
    ASSERT_TRUE(buf.try_pop(out));
    EXPECT_EQ(out, 2);
    ASSERT_TRUE(buf.try_pop(out));
    EXPECT_EQ(out, 3);
}

TEST(SPSCRingBuffer, PopOnEmptyReturnsFalse) {
    SPSCRingBuffer<int> buf(4);
    int out = 0;
    EXPECT_FALSE(buf.try_pop(out));
}

TEST(SPSCRingBuffer, PushOnFullReturnsFalse) {
    SPSCRingBuffer<int> buf(4);  // rounds up to 4, already a power of 2
    for (int i = 0; i < 4; ++i) ASSERT_TRUE(buf.try_push(i));
    EXPECT_FALSE(buf.try_push(99));  // full

    int out = 0;
    ASSERT_TRUE(buf.try_pop(out));
    EXPECT_EQ(out, 0);
    EXPECT_TRUE(buf.try_push(4));  // one slot freed, push succeeds again
}

TEST(SPSCRingBuffer, WrapsAroundCorrectly) {
    SPSCRingBuffer<int> buf(4);
    int out = 0;
    // Push/pop past the wraparound point several times over.
    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 4; ++i) ASSERT_TRUE(buf.try_push(round * 4 + i));
        for (int i = 0; i < 4; ++i) {
            ASSERT_TRUE(buf.try_pop(out));
            EXPECT_EQ(out, round * 4 + i);
        }
    }
}

// The concurrency proof: one producer thread, one consumer thread, real
// std::thread objects (not simulated), pushing/popping concurrently with no
// external synchronization beyond the ring buffer itself. Correctness here
// (every value received exactly once, in order, none lost or duplicated)
// combined with a clean run under the debug-tsan preset (ThreadSanitizer)
// is what "TSan-verified concurrency test" in CLAUDE.md's M3 phase status
// means — this test is identical across all three presets; only the sanitizer
// underneath it changes.
TEST(SPSCRingBuffer, ConcurrentProducerConsumerPreservesEveryValueInOrder) {
    constexpr int kCount = 200'000;
    SPSCRingBuffer<int> buf(1024);

    std::vector<int> received;
    received.reserve(kCount);

    std::thread producer([&buf] {
        for (int i = 0; i < kCount; ++i) {
            while (!buf.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&buf, &received] {
        int value = 0;
        int count = 0;
        while (count < kCount) {
            if (buf.try_pop(value)) {
                received.push_back(value);
                ++count;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();

    ASSERT_EQ(received.size(), static_cast<std::size_t>(kCount));
    for (int i = 0; i < kCount; ++i) {
        ASSERT_EQ(received[static_cast<std::size_t>(i)], i) << "mismatch at index " << i;
    }
}
