#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lobengine::bench {

// Records raw per-operation latency samples (nanoseconds) during a timed
// benchmark loop, then reports exact percentiles. record() only appends to
// a pre-reserved vector, so recording itself stays allocation-free as long
// as the caller's iteration count doesn't exceed expected_samples; the O(N
// log N) sort behind percentile()/min()/max() runs once, lazily, on first
// query — never inside the timed region.
class LatencyHistogram {
public:
    explicit LatencyHistogram(std::size_t expected_samples) { samples_.reserve(expected_samples); }

    void record(std::chrono::nanoseconds latency) {
        samples_.push_back(static_cast<std::uint64_t>(latency.count()));
    }

    std::size_t count() const noexcept { return samples_.size(); }

    // p in [0, 100].
    std::uint64_t percentile(double p) {
        ensure_sorted();
        if (samples_.empty()) return 0;
        auto idx = static_cast<std::size_t>(p / 100.0 * static_cast<double>(samples_.size() - 1));
        return samples_[idx];
    }

    std::uint64_t min() {
        ensure_sorted();
        return samples_.empty() ? 0 : samples_.front();
    }

    std::uint64_t max() {
        ensure_sorted();
        return samples_.empty() ? 0 : samples_.back();
    }

    double mean() const noexcept {
        if (samples_.empty()) return 0.0;
        std::uint64_t sum = 0;
        for (auto s : samples_) sum += s;
        return static_cast<double>(sum) / static_cast<double>(samples_.size());
    }

private:
    void ensure_sorted() {
        if (!sorted_) {
            std::sort(samples_.begin(), samples_.end());
            sorted_ = true;
        }
    }

    std::vector<std::uint64_t> samples_;
    bool sorted_ = false;
};

// RAII scope timer: records the elapsed steady_clock duration into `hist`
// when the ScopedTimer goes out of scope. steady_clock, not rdtsc — see
// CLAUDE.md's Stack section for why (portable across the arm64 Mac this
// project started on and the x86_64 Linux this session builds on).
class ScopedTimer {
public:
    explicit ScopedTimer(LatencyHistogram& hist) : hist_(hist), start_(std::chrono::steady_clock::now()) {}
    ~ScopedTimer() { hist_.record(std::chrono::steady_clock::now() - start_); }

    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;

private:
    LatencyHistogram& hist_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace lobengine::bench
