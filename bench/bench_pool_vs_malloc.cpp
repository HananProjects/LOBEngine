#include <cstdio>

#include "lobengine/bench/latency_histogram.hpp"
#include "lobengine/core/object_pool.hpp"
#include "lobengine/core/order.hpp"

using namespace lobengine;
using namespace lobengine::bench;

namespace {

constexpr std::size_t kIterations = 500'000;
// Small, steady-state pool — mirrors the resting-order churn OrderBook sees
// (orders come and go continuously; the book rarely holds anywhere near its
// full kOrderPoolCapacity at once).
constexpr std::size_t kPoolCapacity = 1024;

void print_row(const char* label, LatencyHistogram& hist) {
    std::printf("%-28s n=%-8zu p50=%-6llu p90=%-6llu p99=%-6llu p99.9=%-6llu max=%-8llu mean=%.1f ns\n", label,
                hist.count(), static_cast<unsigned long long>(hist.percentile(50)),
                static_cast<unsigned long long>(hist.percentile(90)),
                static_cast<unsigned long long>(hist.percentile(99)),
                static_cast<unsigned long long>(hist.percentile(99.9)),
                static_cast<unsigned long long>(hist.max()), hist.mean());
}

}  // namespace

int main() {
    {
        ObjectPool<Order, kPoolCapacity> pool;
        LatencyHistogram hist(kIterations);
        for (std::size_t i = 0; i < kIterations; ++i) {
            ScopedTimer timer(hist);
            Order* o = pool.acquire();
            pool.release(o);
        }
        print_row("ObjectPool acquire+release", hist);
    }

    {
        // What M1 did before the pool existed — same acquire+release-shaped
        // churn, plain new/delete instead.
        LatencyHistogram hist(kIterations);
        for (std::size_t i = 0; i < kIterations; ++i) {
            ScopedTimer timer(hist);
            auto* o = new Order{};
            delete o;
        }
        print_row("new/delete", hist);
    }

    return 0;
}
