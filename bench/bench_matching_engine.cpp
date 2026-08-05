#include <cstdio>
#include <random>

#include "lobengine/bench/latency_histogram.hpp"
#include "lobengine/core/matching_engine.hpp"

using namespace lobengine;
using namespace lobengine::bench;

namespace {

constexpr Price kMin = 0;
constexpr Price kMax = 100'000;
constexpr std::size_t kIterations = 500'000;
// Pre-populate a resting book before timing, so measured submits walk/match
// against realistic depth instead of an empty book.
constexpr std::size_t kWarmupOrders = 50'000;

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
    MatchingEngine engine(kMin, kMax);
    std::mt19937_64 rng(42);  // fixed seed — reproducible across runs
    std::uniform_int_distribution<Price> price_dist(kMin + 1, kMax - 1);
    std::uniform_int_distribution<Qty> qty_dist(1, 100);
    std::uniform_int_distribution<int> side_dist(0, 1);

    OrderId next_id = 1;
    SeqNum next_seq = 0;

    for (std::size_t i = 0; i < kWarmupOrders; ++i) {
        Side side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
        engine.submit(next_id++, side, OrderType::Limit, price_dist(rng), qty_dist(rng), next_seq++);
    }

    LatencyHistogram hist(kIterations);
    for (std::size_t i = 0; i < kIterations; ++i) {
        Side side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
        Price price = price_dist(rng);
        Qty qty = qty_dist(rng);
        OrderId id = next_id++;
        SeqNum seq = next_seq++;

        ScopedTimer timer(hist);
        engine.submit(id, side, OrderType::Limit, price, qty, seq);
    }

    print_row("MatchingEngine.submit()", hist);
    return 0;
}
