#pragma once

#include "lobengine/core/types.hpp"

namespace lobengine {

// Produced by MatchingEngine::submit() for each trade. Small trivially-copyable
// POD by design — this is the shape that will later travel over an SPSC queue
// (M3), so it must never grow a heap-owning member.
struct Fill {
    OrderId resting_order_id = 0;
    OrderId aggressor_order_id = 0;
    Price price = 0;
    Qty quantity = 0;
};

}  // namespace lobengine
