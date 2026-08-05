#pragma once

#include <atomic>
#include <span>
#include <string>

#include "lobengine/concurrency/spsc_ring_buffer.hpp"
#include "lobengine/net/udp_socket.hpp"
#include "lobengine/protocol/market_data.hpp"

namespace lobengine::exchange {

struct Subscriber {
    std::string host;
    std::uint16_t port;
};

// The market-data publisher thread: pops events from `md_in` (populated by
// exchange/matching_loop.hpp), encodes each via protocol/market_data, and
// sends it over `send_socket` to every address in `subscribers`.
//
// A real exchange would use IP multicast for one-to-many delivery over a
// single send; net::UdpSocket doesn't implement multicast group membership
// (IGMP), so fan-out unicast over loopback stands in for it instead — see
// CLAUDE.md's architecture diagram: "UDP loopback (simulated multicast)".
void run_md_publisher(net::UdpSocket& send_socket, concurrency::SPSCRingBuffer<protocol::MarketDataMessage>& md_in,
                       std::span<const Subscriber> subscribers, const std::atomic<bool>& stop);

}  // namespace lobengine::exchange
