#include "lobengine/exchange/matching_loop.hpp"

#include <gtest/gtest.h>

#include <thread>

#include "test_support/poll_until.hpp"

using namespace lobengine;
using namespace lobengine::exchange;
using namespace lobengine::concurrency;
using namespace lobengine::protocol;
using namespace lobengine::test_support;

namespace {
constexpr Price kMin = 0;
constexpr Price kMax = 1000;
}  // namespace

TEST(MatchingLoop, RestingOrderPublishesAddOrderMd) {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(64);
    SPSCRingBuffer<MarketDataMessage> md_out(64);
    std::atomic<bool> stop{false};

    std::thread loop_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });

    ASSERT_TRUE(orders_in.try_push(NewOrderMessage{1, Side::Sell, OrderType::Limit, 100, 10, 0}));

    MarketDataMessage msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(msg); }));
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(msg));
    const auto& add = std::get<AddOrderMd>(msg);
    EXPECT_EQ(add.id, 1u);
    EXPECT_EQ(add.side, Side::Sell);
    EXPECT_EQ(add.price, 100);
    EXPECT_EQ(add.quantity, 10);

    stop.store(true);
    loop_thread.join();
}

TEST(MatchingLoop, CrossingOrderPublishesTrade) {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(64);
    SPSCRingBuffer<MarketDataMessage> md_out(64);
    std::atomic<bool> stop{false};
    std::thread loop_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });

    ASSERT_TRUE(orders_in.try_push(NewOrderMessage{1, Side::Sell, OrderType::Limit, 100, 10, 0}));
    MarketDataMessage add_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(add_msg); }));  // drain the resting Add

    ASSERT_TRUE(orders_in.try_push(NewOrderMessage{2, Side::Buy, OrderType::Market, 0, 4, 1}));
    MarketDataMessage trade_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(trade_msg); }));
    ASSERT_TRUE(std::holds_alternative<TradeMd>(trade_msg));
    const auto& trade = std::get<TradeMd>(trade_msg);
    EXPECT_EQ(trade.resting_id, 1u);
    EXPECT_EQ(trade.aggressor_id, 2u);
    EXPECT_EQ(trade.price, 100);
    EXPECT_EQ(trade.quantity, 4);

    stop.store(true);
    loop_thread.join();
}

TEST(MatchingLoop, CancelPublishesDelete) {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(64);
    SPSCRingBuffer<MarketDataMessage> md_out(64);
    std::atomic<bool> stop{false};
    std::thread loop_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });

    ASSERT_TRUE(orders_in.try_push(NewOrderMessage{1, Side::Buy, OrderType::Limit, 100, 5, 0}));
    MarketDataMessage add_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(add_msg); }));

    ASSERT_TRUE(orders_in.try_push(CancelRequestMessage{1, 1}));
    MarketDataMessage delete_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(delete_msg); }));
    ASSERT_TRUE(std::holds_alternative<DeleteOrderMd>(delete_msg));
    EXPECT_EQ(std::get<DeleteOrderMd>(delete_msg).id, 1u);

    stop.store(true);
    loop_thread.join();
}

TEST(MatchingLoop, ModifyPublishesDeleteThenAdd) {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(64);
    SPSCRingBuffer<MarketDataMessage> md_out(64);
    std::atomic<bool> stop{false};
    std::thread loop_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });

    ASSERT_TRUE(orders_in.try_push(NewOrderMessage{1, Side::Buy, OrderType::Limit, 100, 5, 0}));
    MarketDataMessage add_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(add_msg); }));

    ASSERT_TRUE(orders_in.try_push(CancelReplaceMessage{1, 105, 8, 1}));

    MarketDataMessage delete_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(delete_msg); }));
    ASSERT_TRUE(std::holds_alternative<DeleteOrderMd>(delete_msg));

    MarketDataMessage readd_msg;
    ASSERT_TRUE(poll_until([&] { return md_out.try_pop(readd_msg); }));
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(readd_msg));
    const auto& readd = std::get<AddOrderMd>(readd_msg);
    EXPECT_EQ(readd.id, 1u);
    EXPECT_EQ(readd.price, 105);
    EXPECT_EQ(readd.quantity, 8);

    stop.store(true);
    loop_thread.join();
}
