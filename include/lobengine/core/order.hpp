#pragma once

#include "lobengine/core/types.hpp"

namespace lobengine {

// Allocated via plain new/delete in M1; replaced by ObjectPool<Order, Capacity>
// in M2 (TODO(M2)) to remove per-order heap allocation from the matching path.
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
