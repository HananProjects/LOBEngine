#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

#include "lobengine/exchange/matching_loop.hpp"
#include "lobengine/exchange/md_publisher.hpp"
#include "lobengine/exchange/order_gateway.hpp"
#include "lobengine/net/udp_socket.hpp"
#include "lobengine/strategy/market_maker.hpp"
#include "test_support/poll_until.hpp"

using namespace lobengine;
using namespace lobengine::exchange;
using namespace lobengine::concurrency;
using namespace lobengine::protocol;
using namespace lobengine::net;
using namespace lobengine::strategy;
using namespace lobengine::test_support;

namespace {
constexpr Price kMin = 0;
constexpr Price kMax = 100000;
constexpr auto kRecvTimeout = std::chrono::milliseconds(20);
}  // namespace

// Real threads, real UDP loopback sockets, a real MatchingEngine — proves
// the full pipeline in CLAUDE.md's architecture diagram end-to-end: a
// FIX-lite order enters the gateway, the matching engine fills it against
// the market maker's resting quote, and the resulting Trade travels back
// out over the market-data feed to a subscriber, with no test-side mocking
// of the wire anywhere in the path. This is the "end-to-end wire-to-fill
// integration test" M4's phase status calls for; bench_end_to_end.cpp is
// the repeated, percentile-reporting version of the same path.
TEST(EndToEnd, AggressorFillsMarketMakerQuoteAndTradeArrivesOverMdFeed) {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(256);
    SPSCRingBuffer<MarketDataMessage> md_out(256);
    std::atomic<bool> stop{false};

    auto gateway_socket = UdpSocket::create("127.0.0.1", 0, kRecvTimeout);
    ASSERT_TRUE(gateway_socket.has_value());
    std::uint16_t gateway_port = gateway_socket->local_port();

    auto md_send_socket = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(md_send_socket.has_value());

    auto mm_md_socket = UdpSocket::create("127.0.0.1", 0, kRecvTimeout);
    auto mm_order_socket = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(mm_md_socket.has_value());
    ASSERT_TRUE(mm_order_socket.has_value());
    std::uint16_t mm_md_port = mm_md_socket->local_port();

    auto monitor_socket = UdpSocket::create("127.0.0.1", 0, kRecvTimeout);
    ASSERT_TRUE(monitor_socket.has_value());
    std::uint16_t monitor_port = monitor_socket->local_port();

    std::vector<Subscriber> subscribers{{"127.0.0.1", mm_md_port}, {"127.0.0.1", monitor_port}};

    MarketMakerConfig mm_config{/*reference_price=*/10000, /*half_spread=*/50,   /*quote_quantity=*/20,
                                 /*bid_order_id=*/1000,     /*ask_order_id=*/1001, /*start_seq=*/0};
    MarketMakerStrategyClient market_maker(std::move(*mm_md_socket), std::move(*mm_order_socket), "127.0.0.1",
                                            gateway_port, mm_config);

    std::thread gateway_thread([&] { run_order_gateway(*gateway_socket, orders_in, stop); });
    std::thread matching_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });
    std::thread publisher_thread([&] { run_md_publisher(*md_send_socket, md_out, subscribers, stop); });
    std::thread strategy_thread([&] { market_maker.run(stop); });

    // Wait for the market maker's two-sided quote to actually land in the
    // book (observed via the monitor's own copy of the MD feed) before
    // sending an order meant to cross it — otherwise the aggressor could
    // race ahead of the quote and find an empty book.
    std::array<std::byte, kMaxEncodedSize> buf{};
    int add_count = 0;
    ASSERT_TRUE(poll_until(
        [&] {
            std::size_t received = monitor_socket->receive(std::span(buf.data(), buf.size()));
            if (received == 0) return false;
            MarketDataMessage msg;
            std::size_t consumed = 0;
            if (decode(std::span(buf.data(), received), msg, consumed) == MarketDataDecodeResult::Ok &&
                std::holds_alternative<AddOrderMd>(msg)) {
                ++add_count;
            }
            return add_count >= 2;
        },
        std::chrono::seconds(5)));

    auto aggressor_socket = UdpSocket::create("127.0.0.1", 0);
    ASSERT_TRUE(aggressor_socket.has_value());

    NewOrderMessage aggressor{1, Side::Buy, OrderType::Limit, mm_config.reference_price + mm_config.half_spread, 5,
                              0};
    std::string wire = encode(FixLiteMessage{aggressor});

    auto t1 = std::chrono::steady_clock::now();
    ASSERT_TRUE(aggressor_socket->send_to(
        "127.0.0.1", gateway_port, std::span(reinterpret_cast<const std::byte*>(wire.data()), wire.size())));

    TradeMd observed_trade{};
    bool got_trade = poll_until(
        [&] {
            std::size_t received = monitor_socket->receive(std::span(buf.data(), buf.size()));
            if (received == 0) return false;
            MarketDataMessage msg;
            std::size_t consumed = 0;
            if (decode(std::span(buf.data(), received), msg, consumed) != MarketDataDecodeResult::Ok) return false;
            if (!std::holds_alternative<TradeMd>(msg)) return false;
            observed_trade = std::get<TradeMd>(msg);
            return true;
        },
        std::chrono::seconds(5));
    auto t2 = std::chrono::steady_clock::now();

    stop.store(true);
    gateway_thread.join();
    matching_thread.join();
    publisher_thread.join();
    strategy_thread.join();

    ASSERT_TRUE(got_trade);
    EXPECT_EQ(observed_trade.resting_id, mm_config.ask_order_id);
    EXPECT_EQ(observed_trade.aggressor_id, 1u);
    EXPECT_EQ(observed_trade.price, mm_config.reference_price + mm_config.half_spread);
    EXPECT_EQ(observed_trade.quantity, 5);

    auto wire_to_fill = std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1);
    EXPECT_GT(wire_to_fill.count(), 0);
    EXPECT_LT(wire_to_fill, std::chrono::seconds(5));  // sanity bound, not a perf assertion
    std::cout << "[ wire-to-fill ] " << wire_to_fill.count() << " us\n";

    // Safe to read only now — the strategy thread that owns book_view_ has
    // been joined, so there's no concurrent writer left.
    EXPECT_EQ(market_maker.book_view().resting_order_count(), 2u);  // bid untouched, ask reduced but still resting
    EXPECT_EQ(market_maker.book_view().best_ask(), mm_config.reference_price + mm_config.half_spread);
}
