#include "lobengine/strategy/market_maker.hpp"

#include <array>
#include <utility>

namespace lobengine::strategy {

MarketMakerStrategyClient::MarketMakerStrategyClient(net::UdpSocket md_socket, net::UdpSocket order_socket,
                                                       std::string gateway_host, std::uint16_t gateway_port,
                                                       MarketMakerConfig config)
    : md_socket_(std::move(md_socket)),
      order_socket_(std::move(order_socket)),
      gateway_host_(std::move(gateway_host)),
      gateway_port_(gateway_port),
      config_(config) {}

void MarketMakerStrategyClient::send_initial_quote() {
    protocol::NewOrderMessage bid{config_.bid_order_id, Side::Buy, OrderType::Limit,
                                   static_cast<Price>(config_.reference_price - config_.half_spread),
                                   config_.quote_quantity, config_.start_seq};
    protocol::NewOrderMessage ask{config_.ask_order_id, Side::Sell, OrderType::Limit,
                                   static_cast<Price>(config_.reference_price + config_.half_spread),
                                   config_.quote_quantity, static_cast<SeqNum>(config_.start_seq + 1)};

    for (const protocol::FixLiteMessage& msg : {protocol::FixLiteMessage{bid}, protocol::FixLiteMessage{ask}}) {
        std::string wire = protocol::encode(msg);
        order_socket_.send_to(gateway_host_, gateway_port_,
                               std::span(reinterpret_cast<const std::byte*>(wire.data()), wire.size()));
    }
}

void MarketMakerStrategyClient::run(const std::atomic<bool>& stop) {
    send_initial_quote();

    std::array<std::byte, protocol::kMaxEncodedSize> buf{};
    while (!stop.load(std::memory_order_relaxed)) {
        std::size_t received = md_socket_.receive(std::span(buf.data(), buf.size()));
        if (received == 0) continue;  // timeout or error — re-check stop and try again

        protocol::MarketDataMessage msg;
        std::size_t consumed = 0;
        if (protocol::decode(std::span(buf.data(), received), msg, consumed) != protocol::MarketDataDecodeResult::Ok) continue;

        book_view_.apply(msg);
    }
}

}  // namespace lobengine::strategy
