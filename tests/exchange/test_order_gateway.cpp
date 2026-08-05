#include "lobengine/exchange/order_gateway.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "test_support/poll_until.hpp"

using namespace lobengine;
using namespace lobengine::exchange;
using namespace lobengine::concurrency;
using namespace lobengine::protocol;
using namespace lobengine::net;
using namespace lobengine::test_support;

TEST(OrderGateway, DecodesIncomingFixLiteAndPushesToRingBuffer) {
    auto listen_socket = UdpSocket::create("127.0.0.1", 0, std::chrono::milliseconds(20));
    ASSERT_TRUE(listen_socket.has_value());
    std::uint16_t port = listen_socket->local_port();

    SPSCRingBuffer<FixLiteMessage> orders_out(16);
    std::atomic<bool> stop{false};

    std::thread gateway_thread([&] { run_order_gateway(*listen_socket, orders_out, stop); });

    auto sender = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sender.has_value());

    NewOrderMessage sent{42, Side::Buy, OrderType::Limit, 10050, 5, 1};
    std::string wire = encode(FixLiteMessage{sent});
    ASSERT_TRUE(sender->send_to("127.0.0.1", port,
                                 std::span(reinterpret_cast<const std::byte*>(wire.data()), wire.size())));

    FixLiteMessage received;
    bool got = poll_until([&] { return orders_out.try_pop(received); });
    ASSERT_TRUE(got);
    ASSERT_TRUE(std::holds_alternative<NewOrderMessage>(received));
    EXPECT_EQ(std::get<NewOrderMessage>(received), sent);

    stop.store(true);
    gateway_thread.join();
}

TEST(OrderGateway, MalformedDatagramIsSilentlyDropped) {
    auto listen_socket = UdpSocket::create("127.0.0.1", 0, std::chrono::milliseconds(20));
    ASSERT_TRUE(listen_socket.has_value());
    std::uint16_t port = listen_socket->local_port();

    SPSCRingBuffer<FixLiteMessage> orders_out(16);
    std::atomic<bool> stop{false};
    std::thread gateway_thread([&] { run_order_gateway(*listen_socket, orders_out, stop); });

    auto sender = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sender.has_value());

    std::string garbage = "not a fix-lite message";
    ASSERT_TRUE(sender->send_to("127.0.0.1", port,
                                 std::span(reinterpret_cast<const std::byte*>(garbage.data()), garbage.size())));

    // Give the gateway time to receive and (correctly) discard it, then
    // confirm nothing landed in the ring buffer.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    FixLiteMessage received;
    EXPECT_FALSE(orders_out.try_pop(received));

    stop.store(true);
    gateway_thread.join();
}
