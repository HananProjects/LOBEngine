#include "lobengine/core/matching_engine.hpp"

#include <gtest/gtest.h>
#include <numeric>

using namespace lobengine;

namespace {
constexpr Price kMin = 0;
constexpr Price kMax = 999;

Qty total_fill_quantity(const std::vector<Fill>& fills) {
    return std::accumulate(fills.begin(), fills.end(), Qty{0},
                            [](Qty acc, const Fill& f) { return acc + f.quantity; });
}
}  // namespace

TEST(MatchingEngine, FifoWithinASingleLevel) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Sell, OrderType::Limit, 100, 5, 0);  // resting, first
    engine.submit(2, Side::Sell, OrderType::Limit, 100, 5, 1);  // resting, second

    auto fills = engine.submit(3, Side::Buy, OrderType::Market, 0, 7, 2);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_EQ(fills[0].resting_order_id, 1u);
    EXPECT_EQ(fills[0].quantity, 5);
    EXPECT_EQ(fills[1].resting_order_id, 2u);
    EXPECT_EQ(fills[1].quantity, 2);

    Order* remaining = engine.book().find(2);
    ASSERT_NE(remaining, nullptr);
    EXPECT_EQ(remaining->quantity, 3);
}

TEST(MatchingEngine, BetterPriceMatchesBeforeEarlierTime) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Sell, OrderType::Limit, 101, 5, 0);  // posted first, worse price
    engine.submit(2, Side::Sell, OrderType::Limit, 100, 5, 1);  // posted second, better price

    auto fills = engine.submit(3, Side::Buy, OrderType::Market, 0, 3, 2);

    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].resting_order_id, 2u);  // best price wins over time priority
}

TEST(MatchingEngine, PartialFillReducesRestingOrderInPlace) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Buy, OrderType::Limit, 100, 10, 0);

    auto fills = engine.submit(2, Side::Sell, OrderType::Limit, 100, 4, 1);

    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].quantity, 4);
    Order* resting = engine.book().find(1);
    ASSERT_NE(resting, nullptr);
    EXPECT_EQ(resting->quantity, 6);
    EXPECT_EQ(engine.book().level(Side::Buy, 100).head, resting);
}

TEST(MatchingEngine, MarketableLimitSweepsMultipleLevels) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Sell, OrderType::Limit, 100, 5, 0);
    engine.submit(2, Side::Sell, OrderType::Limit, 101, 5, 1);
    engine.submit(3, Side::Sell, OrderType::Limit, 102, 5, 2);

    auto fills = engine.submit(4, Side::Buy, OrderType::Limit, 102, 12, 3);

    ASSERT_EQ(fills.size(), 3u);
    EXPECT_EQ(total_fill_quantity(fills), 12);
    EXPECT_EQ(fills[0].price, 100);
    EXPECT_EQ(fills[1].price, 101);
    EXPECT_EQ(fills[2].price, 102);
    EXPECT_EQ(fills[2].quantity, 2);  // 5 + 5 + 2 = 12
    Order* level3_remainder = engine.book().find(3);
    ASSERT_NE(level3_remainder, nullptr);
    EXPECT_EQ(level3_remainder->quantity, 3);
    EXPECT_EQ(engine.book().find(4), nullptr);  // aggressor fully filled, nothing rests
}

TEST(MatchingEngine, MarketOrderWalksBookAndDropsUnfilledRemainder) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Sell, OrderType::Limit, 100, 5, 0);

    auto fills = engine.submit(2, Side::Buy, OrderType::Market, 0, 10, 1);

    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].quantity, 5);
    EXPECT_EQ(engine.book().find(2), nullptr);          // market orders never rest
    EXPECT_FALSE(engine.book().in_range(engine.best_bid()));  // remainder was dropped, not resting
}

TEST(MatchingEngine, MarketOrderAgainstEmptyBookProducesNoFillsAndDoesNotRest) {
    MatchingEngine engine(kMin, kMax);
    auto fills = engine.submit(1, Side::Buy, OrderType::Market, 0, 10, 0);
    EXPECT_TRUE(fills.empty());
    EXPECT_FALSE(engine.book().in_range(engine.best_bid()));
}

TEST(MatchingEngine, CancelIsolatesSingleOrder) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Buy, OrderType::Limit, 100, 5, 0);
    engine.submit(2, Side::Buy, OrderType::Limit, 100, 5, 1);
    ASSERT_EQ(engine.cancel(1), CancelResult::Cancelled);

    auto fills = engine.submit(3, Side::Sell, OrderType::Market, 0, 3, 2);

    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].resting_order_id, 2u);
}

TEST(MatchingEngine, CancelUnknownIdReturnsNotFound) {
    MatchingEngine engine(kMin, kMax);
    EXPECT_EQ(engine.cancel(999), CancelResult::NotFound);
}

TEST(MatchingEngine, ModifyQuantityDownKeepsTimePriority) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Buy, OrderType::Limit, 100, 10, 0);  // first, head
    engine.submit(2, Side::Buy, OrderType::Limit, 100, 10, 1);  // second, tail

    EXPECT_EQ(engine.modify(1, 100, 3, 2), ModifyResult::Applied);

    auto fills = engine.submit(3, Side::Sell, OrderType::Market, 0, 3, 3);
    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].resting_order_id, 1u);  // still head — priority preserved
    EXPECT_EQ(engine.book().find(1), nullptr);  // fully filled at its reduced size
}

TEST(MatchingEngine, ModifyQuantityIncreaseLosesTimePriority) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Buy, OrderType::Limit, 100, 5, 0);  // first, head
    engine.submit(2, Side::Buy, OrderType::Limit, 100, 5, 1);  // second, tail

    EXPECT_EQ(engine.modify(1, 100, 8, 2), ModifyResult::AppliedLostPriority);

    auto fills = engine.submit(3, Side::Sell, OrderType::Market, 0, 5, 3);
    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].resting_order_id, 2u);  // order 2 is now head; order 1 moved to the back
}

TEST(MatchingEngine, ModifyPriceChangeLosesTimePriority) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Sell, OrderType::Limit, 100, 5, 0);
    engine.submit(2, Side::Sell, OrderType::Limit, 101, 5, 1);

    EXPECT_EQ(engine.modify(1, 101, 5, 2), ModifyResult::AppliedLostPriority);
    EXPECT_EQ(engine.best_ask(), 101);  // level 100 correctly vacated

    auto fills = engine.submit(3, Side::Buy, OrderType::Market, 0, 5, 3);
    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].resting_order_id, 2u);  // order 2 was already at 101; order 1 lands behind it
}

TEST(MatchingEngine, ModifyUnknownIdReturnsNotFound) {
    MatchingEngine engine(kMin, kMax);
    EXPECT_EQ(engine.modify(999, 100, 5, 0), ModifyResult::NotFound);
}

TEST(MatchingEngine, ModifyRejectsNonPositiveQuantity) {
    MatchingEngine engine(kMin, kMax);
    engine.submit(1, Side::Buy, OrderType::Limit, 100, 5, 0);
    EXPECT_EQ(engine.modify(1, 100, 0, 1), ModifyResult::Rejected);
    Order* order = engine.book().find(1);
    ASSERT_NE(order, nullptr);
    EXPECT_EQ(order->quantity, 5);  // rejected modify leaves the original order untouched
}

TEST(MatchingEngine, LimitOrderOutsideConfiguredRangeIsRejected) {
    MatchingEngine engine(kMin, kMax);
    auto fills = engine.submit(1, Side::Buy, OrderType::Limit, kMax + 500, 5, 0);
    EXPECT_TRUE(fills.empty());
    EXPECT_EQ(engine.book().find(1), nullptr);
    EXPECT_FALSE(engine.book().in_range(engine.best_bid()));
}
