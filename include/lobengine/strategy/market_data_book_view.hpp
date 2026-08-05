#pragma once

#include <limits>
#include <type_traits>
#include <unordered_map>

#include "lobengine/protocol/market_data.hpp"

namespace lobengine::strategy {

// Reconstructs a view of the book's visible state purely from the
// market-data feed (Add/Trade/Delete events) — the "feed handler... decodes
// MD, rebuilds book view" box in CLAUDE.md's architecture diagram. This is
// intentionally independent of core::OrderBook: a real feed handler has no
// access to the matching engine's internal state, only what the wire tells
// it, which is exactly what this class consumes. A Trade's resting-side
// quantity reduction needs no separate "Update" message — the same way
// real ITCH-style feeds work, the subscriber is expected to subtract the
// traded quantity from its own tracked copy of the resting order.
//
// best_bid()/best_ask() are recomputed by scanning on every apply() — O(n)
// in the number of currently-resting orders this view knows about. Fine
// for a monitoring/strategy component; the actual latency-critical book
// lives in core::OrderBook's array+bitmap structure, not here.
class MarketDataBookView {
public:
    void apply(const protocol::MarketDataMessage& msg) {
        std::visit(
            [this](const auto& m) {
                using T = std::decay_t<decltype(m)>;
                if constexpr (std::is_same_v<T, protocol::AddOrderMd>) {
                    orders_[m.id] = RestingOrder{m.side, m.price, m.quantity};
                } else if constexpr (std::is_same_v<T, protocol::TradeMd>) {
                    reduce_or_erase(m.resting_id, m.quantity);
                } else {
                    static_assert(std::is_same_v<T, protocol::DeleteOrderMd>);
                    orders_.erase(m.id);
                }
            },
            msg);
        recompute_best();
    }

    Price best_bid() const noexcept { return best_bid_; }
    Price best_ask() const noexcept { return best_ask_; }
    std::size_t resting_order_count() const noexcept { return orders_.size(); }

private:
    struct RestingOrder {
        Side side;
        Price price;
        Qty quantity;
    };

    void reduce_or_erase(OrderId id, Qty traded_quantity) {
        auto it = orders_.find(id);
        if (it == orders_.end()) return;  // this view never saw an Add for this id
        it->second.quantity -= traded_quantity;
        if (it->second.quantity <= 0) orders_.erase(it);
    }

    void recompute_best() {
        best_bid_ = kNoBid;
        best_ask_ = kNoAsk;
        for (const auto& [id, order] : orders_) {
            if (order.side == Side::Buy) {
                if (best_bid_ == kNoBid || order.price > best_bid_) best_bid_ = order.price;
            } else {
                if (best_ask_ == kNoAsk || order.price < best_ask_) best_ask_ = order.price;
            }
        }
    }

    static constexpr Price kNoBid = std::numeric_limits<Price>::min();
    static constexpr Price kNoAsk = std::numeric_limits<Price>::max();

    std::unordered_map<OrderId, RestingOrder> orders_;
    Price best_bid_ = kNoBid;
    Price best_ask_ = kNoAsk;
};

}  // namespace lobengine::strategy
