#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "lobengine/net/udp_socket.hpp"
#include "lobengine/protocol/fix_lite.hpp"
#include "lobengine/strategy/market_data_book_view.hpp"

namespace lobengine::strategy {

struct MarketMakerConfig {
    Price reference_price;
    Price half_spread;
    Qty quote_quantity;
    OrderId bid_order_id;
    OrderId ask_order_id;
    SeqNum start_seq = 0;
};

// The client side of the simulated exchange (see CLAUDE.md's architecture
// diagram: "feed handler -> market-maker strategy client"). Subscribes to
// the market-data feed on `md_socket`, applies every message to an
// internal MarketDataBookView (exposed via book_view(), purely for
// observation/testing — this demo strategy doesn't act on it further), and
// places one static two-sided quote (a FIX-lite NewOrder pair sent through
// `order_socket` to the gateway) once, at startup, around
// config.reference_price. A real market maker would continuously re-quote
// and manage inventory as the book moves; this one places a single quote
// to prove the wiring end-to-end, not to be a realistic strategy — see
// CLAUDE.md's M4 scope note.
class MarketMakerStrategyClient {
public:
    MarketMakerStrategyClient(net::UdpSocket md_socket, net::UdpSocket order_socket, std::string gateway_host,
                               std::uint16_t gateway_port, MarketMakerConfig config);

    // Sends the initial two-sided quote, then loops applying incoming
    // market-data to book_view() until `stop` is set. `md_socket` should
    // have been created with a nonzero receive_timeout (see
    // net::UdpSocket::create) so this loop wakes up periodically to check
    // `stop` rather than blocking in recvfrom() forever.
    void run(const std::atomic<bool>& stop);

    const MarketDataBookView& book_view() const noexcept { return book_view_; }

private:
    void send_initial_quote();

    net::UdpSocket md_socket_;
    net::UdpSocket order_socket_;
    std::string gateway_host_;
    std::uint16_t gateway_port_;
    MarketMakerConfig config_;
    MarketDataBookView book_view_;
};

}  // namespace lobengine::strategy
