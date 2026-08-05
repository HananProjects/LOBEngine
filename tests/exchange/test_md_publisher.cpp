#include "lobengine/exchange/md_publisher.hpp"

#include <gtest/gtest.h>

#include <array>
#include <thread>
#include <vector>

#include "test_support/poll_until.hpp"

using namespace lobengine;
using namespace lobengine::exchange;
using namespace lobengine::concurrency;
using namespace lobengine::protocol;
using namespace lobengine::net;
using namespace lobengine::test_support;

TEST(MdPublisher, EncodesAndSendsToSingleSubscriber) {
    auto sender = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sender.has_value());

    auto subscriber = UdpSocket::create("127.0.0.1", 0, std::chrono::milliseconds(20));
    ASSERT_TRUE(subscriber.has_value());
    std::uint16_t sub_port = subscriber->local_port();

    SPSCRingBuffer<MarketDataMessage> md_in(64);
    std::atomic<bool> stop{false};
    std::vector<Subscriber> subs{{"127.0.0.1", sub_port}};

    std::thread publisher_thread([&] { run_md_publisher(*sender, md_in, subs, stop); });

    AddOrderMd sent{5, Side::Buy, 100, 20, 0};
    ASSERT_TRUE(md_in.try_push(MarketDataMessage{sent}));

    std::array<std::byte, kMaxEncodedSize> buf{};
    std::size_t received = 0;
    ASSERT_TRUE(poll_until([&] {
        received = subscriber->receive(std::span(buf.data(), buf.size()));
        return received > 0;
    }));

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(buf.data(), received), decoded, consumed), MarketDataDecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(decoded));
    EXPECT_EQ(std::get<AddOrderMd>(decoded), sent);

    stop.store(true);
    publisher_thread.join();
}

TEST(MdPublisher, FansOutToMultipleSubscribers) {
    auto sender = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(sender.has_value());

    auto sub_a = UdpSocket::create("127.0.0.1", 0, std::chrono::milliseconds(20));
    auto sub_b = UdpSocket::create("127.0.0.1", 0, std::chrono::milliseconds(20));
    ASSERT_TRUE(sub_a.has_value());
    ASSERT_TRUE(sub_b.has_value());

    SPSCRingBuffer<MarketDataMessage> md_in(64);
    std::atomic<bool> stop{false};
    std::vector<Subscriber> subs{{"127.0.0.1", sub_a->local_port()}, {"127.0.0.1", sub_b->local_port()}};

    std::thread publisher_thread([&] { run_md_publisher(*sender, md_in, subs, stop); });

    ASSERT_TRUE(md_in.try_push(MarketDataMessage{DeleteOrderMd{9, 0}}));

    std::array<std::byte, kMaxEncodedSize> buf_a{};
    std::array<std::byte, kMaxEncodedSize> buf_b{};
    std::size_t received_a = 0;
    std::size_t received_b = 0;
    ASSERT_TRUE(poll_until([&] {
        received_a = sub_a->receive(std::span(buf_a.data(), buf_a.size()));
        return received_a > 0;
    }));
    ASSERT_TRUE(poll_until([&] {
        received_b = sub_b->receive(std::span(buf_b.data(), buf_b.size()));
        return received_b > 0;
    }));
    EXPECT_EQ(received_a, received_b);

    stop.store(true);
    publisher_thread.join();
}
