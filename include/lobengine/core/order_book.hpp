#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "lobengine/core/object_pool.hpp"
#include "lobengine/core/price_level.hpp"

namespace lobengine {

enum class CancelResult : std::uint8_t { Cancelled, NotFound };

// Compile-time bound on orders resting in a single OrderBook at once. Sized
// generously for both realistic single-instrument order counts and the
// bench/ binaries (bench_matching_engine, bench_pool_vs_malloc); exhausting
// it is a capacity-planning error, not a normal runtime condition (see
// ObjectPool::acquire()'s doc comment).
inline constexpr std::size_t kOrderPoolCapacity = 1u << 20;  // 1,048,576

// Direct-indexed array of price levels + an occupied-level bitmap, covering a
// bounded, configured [min_price, max_price] tick range per instrument. See
// CLAUDE.md for why this beats std::map/a skip list on this hot path, and for
// the bounded-range tradeoff this implies.
class OrderBook {
public:
    OrderBook(Price min_price, Price max_price);

    bool in_range(Price price) const noexcept { return price >= min_price_ && price <= max_price_; }

    // O(1): array indexing.
    PriceLevel& level(Side side, Price price) noexcept;
    const PriceLevel& level(Side side, Price price) const noexcept;

    // O(1): returns a cached value, only rescanned when the cached level empties.
    // Sentinel (min_price()-1 for Buy, max_price()+1 for Sell) means no liquidity.
    Price best(Side side) const noexcept { return side == Side::Buy ? cached_best_bid_ : cached_best_ask_; }

    // Inserts a new resting order. Precondition: in_range(price). Returns
    // nullptr, inserting nothing, if the order pool is exhausted
    // (kOrderPoolCapacity orders already resting).
    Order* add(OrderId id, Price price, Qty quantity, Side side, SeqNum seq);

    // O(1) given a valid, currently-resting Order* (e.g. one returned by add()).
    // Frees `order`; the pointer is invalid after this call.
    void remove(Order* order);

    // O(1) amortized via an unordered_map lookup — deliberately not the hottest
    // path (see CLAUDE.md); real callers that already hold an Order* should
    // prefer remove(Order*) directly.
    CancelResult cancel(OrderId id);

    // Partial fill / quantity-decrease modify: shrinks the order in place.
    // Does not remove the order even if its quantity reaches zero — the caller
    // (MatchingEngine) is responsible for calling remove() in that case.
    void reduce(Order* order, Qty amount);

    Order* find(OrderId id) const;

    Price min_price() const noexcept { return min_price_; }
    Price max_price() const noexcept { return max_price_; }

private:
    std::size_t index_of(Price price) const noexcept { return static_cast<std::size_t>(price - min_price_); }
    void set_occupied(Side side, Price price, bool occupied) noexcept;

    // Bit-trick best-price rescan, used only when the cached best level just
    // emptied. Scans downward/upward from a bitmap word at a time via
    // std::countl_zero/countr_zero rather than a per-price linear scan.
    Price scan_down(std::size_t hi_idx_inclusive) const noexcept;
    Price scan_up(std::size_t lo_idx_inclusive) const noexcept;

    Price min_price_;
    Price max_price_;
    std::vector<PriceLevel> bid_levels_;
    std::vector<PriceLevel> ask_levels_;
    std::vector<std::uint64_t> bid_occupied_;
    std::vector<std::uint64_t> ask_occupied_;
    std::unordered_map<OrderId, Order*> id_index_;
    Price cached_best_bid_;
    Price cached_best_ask_;
    ObjectPool<Order, kOrderPoolCapacity> pool_;
};

}  // namespace lobengine
