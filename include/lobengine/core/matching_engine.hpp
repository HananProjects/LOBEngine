#pragma once

#include <vector>

#include "lobengine/core/events.hpp"
#include "lobengine/core/order_book.hpp"

namespace lobengine {

enum class ModifyResult : std::uint8_t {
    Applied,              // quantity-decrease at the same price: time priority kept
    AppliedLostPriority,  // price change or quantity-increase: cancel + re-add at the back
    NotFound,
    Rejected,  // e.g. new_quantity <= 0, or new_price outside the book's configured range
};

// Single-threaded: add/cancel/modify, limit + market orders, strict
// price-time priority. Owns the only OrderBook instance, so no atomics are
// needed anywhere in here (see CLAUDE.md's concurrency section for why that
// stops being true once M3's SPSC queues feed multiple producer threads in).
class MatchingEngine {
public:
    MatchingEngine(Price min_price, Price max_price) : book_(min_price, max_price) {}

    // Matches against the resting book first; any unfilled remainder becomes a
    // resting limit order (Market orders never rest — unfilled remainder is
    // dropped, i.e. IOC semantics). Limit orders priced outside the book's
    // configured range are rejected outright (no fills, nothing rests).
    std::vector<Fill> submit(OrderId id, Side side, OrderType type, Price price, Qty quantity, SeqNum seq);

    CancelResult cancel(OrderId id) { return book_.cancel(id); }

    // Quantity-decrease at the same price mutates the order in place, keeping
    // its time priority. Price change or quantity-increase is cancel + re-add
    // at the back of the (possibly new) level's FIFO, losing time priority —
    // this asymmetry matches standard exchange behavior.
    ModifyResult modify(OrderId id, Price new_price, Qty new_quantity, SeqNum new_seq);

    Price best_bid() const noexcept { return book_.best(Side::Buy); }
    Price best_ask() const noexcept { return book_.best(Side::Sell); }

    const OrderBook& book() const noexcept { return book_; }

private:
    OrderBook book_;
};

}  // namespace lobengine
