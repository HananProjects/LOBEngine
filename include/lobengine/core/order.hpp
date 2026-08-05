#pragma once

#include "lobengine/core/types.hpp"

namespace lobengine {

// Allocated from an ObjectPool<Order, kOrderPoolCapacity> owned by OrderBook
// (see order_book.hpp) — no per-order heap allocation on the matching path.
struct Order {
    OrderId id = 0;
    Price price = 0;    // meaningful for Limit orders; ignored for Market
    Qty quantity = 0;   // remaining (unfilled) quantity
    Side side = Side::Buy;
    OrderType type = OrderType::Limit;
    SeqNum sequence = 0;  // insertion order — FIFO tie-break within a price level

    // Intrusive doubly-linked list within the owning PriceLevel's FIFO.
    Order* prev = nullptr;
    Order* next = nullptr;
};

}  // namespace lobengine
