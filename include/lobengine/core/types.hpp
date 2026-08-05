#pragma once

#include <cstdint>

namespace lobengine {

// Tick offset from OrderBook::min_price(), NOT raw currency — the array index
// into a price-level vector *is* the price, so there is no currency <-> index
// conversion on the insert/match hot path.
using Price = std::int32_t;
using Qty = std::int64_t;
using OrderId = std::uint64_t;
using SeqNum = std::uint64_t;

enum class Side : std::uint8_t { Buy, Sell };
enum class OrderType : std::uint8_t { Limit, Market };

}  // namespace lobengine
