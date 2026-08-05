#pragma once

#include <atomic>

#include "lobengine/concurrency/spsc_ring_buffer.hpp"
#include "lobengine/core/matching_engine.hpp"
#include "lobengine/protocol/fix_lite.hpp"
#include "lobengine/protocol/market_data.hpp"

namespace lobengine::exchange {

// The matching-engine thread: pops decoded order-entry messages from
// `orders_in` (populated by exchange/order_gateway.hpp), applies each to
// `engine`, and pushes the resulting market-data events onto `md_out` for
// exchange/md_publisher.hpp to fan out.
//
// Every state-changing operation publishes at least one event: a Trade per
// Fill, an Add for any remainder that rests after a submit(), a Delete for
// a successful cancel(), and a Delete+Add pair for a successful modify() —
// market_data.hpp has no dedicated "Update" message (see its own doc
// comment), so a modify is represented as remove-then-re-add, the same way
// real ITCH represents certain order modifications. Market-data sequence
// numbers are assigned here, independently of the order-entry seq carried
// on the inbound message — a real feed has its own sequencing, not the
// order-entry protocol's.
void run_matching_loop(MatchingEngine& engine,
                        concurrency::SPSCRingBuffer<protocol::FixLiteMessage>& orders_in,
                        concurrency::SPSCRingBuffer<protocol::MarketDataMessage>& md_out,
                        const std::atomic<bool>& stop);

}  // namespace lobengine::exchange
