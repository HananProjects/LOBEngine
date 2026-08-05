#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

namespace lobengine::concurrency {

// Lock-free single-producer/single-consumer ring buffer. Exactly one thread
// may call try_push(); exactly one (possibly different) thread may call
// try_pop() — concurrently, with no locks and no compare-exchange loop, the
// property that makes this safe being that each cursor has exactly one
// writer (see CLAUDE.md's concurrency section: N of these feed the matching
// engine thread, rather than one MPSC queue with N producers contending on
// a single write cursor).
//
// head_ (producer-owned) and tail_ (consumer-owned) are alignas(64) so the
// line the producer writes every push and the line the consumer writes
// every pop never land on the same cache line — each thread's cursor write
// only ever invalidates the *other* thread's read-only cache of that line,
// never a line the other thread is itself writing to.
//
// cached_tail_/cached_head_ are each written and read by exactly one thread
// (the same thread that owns the cursor they mirror), so they never race;
// they exist purely to avoid re-reading the other side's atomic (a
// cross-core cache-line fetch) on every single push/pop — only when the
// locally cached value suggests the buffer might actually be full/empty.
template <typename T>
class SPSCRingBuffer {
public:
    explicit SPSCRingBuffer(std::size_t min_capacity)
        : mask_(round_up_pow2(min_capacity) - 1), buffer_(mask_ + 1) {}

    SPSCRingBuffer(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer& operator=(const SPSCRingBuffer&) = delete;

    std::size_t capacity() const noexcept { return mask_ + 1; }

    // Producer-only. Returns false without blocking if the buffer is full.
    bool try_push(const T& value) {
        std::size_t head = head_.load(std::memory_order_relaxed);
        if (head - cached_tail_ >= capacity()) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (head - cached_tail_ >= capacity()) return false;  // actually full
        }
        buffer_[head & mask_] = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Consumer-only. Returns false without blocking if the buffer is empty.
    bool try_pop(T& out) {
        std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == cached_head_) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (tail == cached_head_) return false;  // actually empty
        }
        out = std::move(buffer_[tail & mask_]);
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    static std::size_t round_up_pow2(std::size_t n) {
        std::size_t p = 1;
        while (p < n) p <<= 1;
        return p;
    }

    alignas(64) std::atomic<std::size_t> head_{0};
    std::size_t cached_tail_ = 0;

    alignas(64) std::atomic<std::size_t> tail_{0};
    std::size_t cached_head_ = 0;

    std::size_t mask_;
    std::vector<T> buffer_;
};

}  // namespace lobengine::concurrency
