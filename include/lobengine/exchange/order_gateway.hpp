#pragma once

#include <atomic>

#include "lobengine/concurrency/spsc_ring_buffer.hpp"
#include "lobengine/net/udp_socket.hpp"
#include "lobengine/protocol/fix_lite.hpp"

namespace lobengine::exchange {

// Order-entry side of the simulated exchange (see CLAUDE.md's architecture
// diagram): receives FIX-lite datagrams on `listen_socket` — expected to
// have been created with a nonzero receive_timeout (see
// net::UdpSocket::create) so this loop wakes up periodically to check
// `stop` rather than blocking in recvfrom() forever — decodes each one, and
// pushes it onto `orders_out` for the matching-engine thread
// (exchange/matching_loop.hpp) to consume.
//
// Malformed datagrams and a full `orders_out` are both silently dropped. A
// real gateway would NAK the sender in either case (reject/business-reject
// in FIX terms); that's a client-facing feature this milestone's
// wiring-focused goal doesn't need — see CLAUDE.md's M4 scope note.
void run_order_gateway(net::UdpSocket& listen_socket,
                        concurrency::SPSCRingBuffer<protocol::FixLiteMessage>& orders_out,
                        const std::atomic<bool>& stop);

}  // namespace lobengine::exchange
