#include "lobengine/net/udp_socket.hpp"

#include <gtest/gtest.h>

#include <array>

#include "lobengine/protocol/market_data.hpp"

using namespace lobengine;
using namespace lobengine::net;
using namespace lobengine::protocol;

TEST(UdpSocket, CreateOnEphemeralPortAssignsRealPort) {
    auto sock = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sock.has_value());
    EXPECT_NE(sock->local_port(), 0);
}

TEST(UdpSocket, CreateRejectsInvalidAddress) {
    auto sock = UdpSocket::create("not-an-ip", 0);
    EXPECT_FALSE(sock.has_value());
}

// The "UDP feed producer/handler" primitive M3 delivers: a market-data
// message encoded via protocol/market_data, sent over a real loopback UDP
// socket, received on a different socket, and decoded back byte-for-byte.
// Wiring this into an actual threaded publisher/feed-handler pipeline
// against the live matching engine is M4's explicit scope (see CLAUDE.md).
TEST(UdpSocket, MarketDataMessageSurvivesLoopbackRoundTrip) {
    auto receiver = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(receiver.has_value());
    std::uint16_t port = receiver->local_port();

    auto sender = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sender.has_value());

    AddOrderMd msg{321, Side::Sell, 20025, 75, 6};
    std::array<std::byte, kMaxEncodedSize> encoded{};
    std::size_t size = encode(msg, std::span(encoded.data(), encoded.size()));

    ASSERT_TRUE(sender->send_to("127.0.0.1", port, std::span(encoded.data(), size)));

    std::array<std::byte, kMaxEncodedSize> received_buf{};
    std::size_t received = receiver->receive(std::span(received_buf.data(), received_buf.size()));
    ASSERT_EQ(received, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(received_buf.data(), received), decoded, consumed), MarketDataDecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(decoded));
    EXPECT_EQ(std::get<AddOrderMd>(decoded), msg);
}
