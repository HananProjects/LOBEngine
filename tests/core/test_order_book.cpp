#include "lobengine/core/order_book.hpp"

#include <gtest/gtest.h>

using namespace lobengine;

namespace {
constexpr Price kMin = 0;
constexpr Price kMax = 999;
}  // namespace

TEST(OrderBook, StartsWithNoLiquidity) {
    OrderBook book(kMin, kMax);
    EXPECT_FALSE(book.in_range(book.best(Side::Buy)));
    EXPECT_FALSE(book.in_range(book.best(Side::Sell)));
}

TEST(OrderBook, AddTracksCachedBestBid) {
    OrderBook book(kMin, kMax);
    book.add(1, 100, 10, Side::Buy, 0);
    EXPECT_EQ(book.best(Side::Buy), 100);
    book.add(2, 105, 10, Side::Buy, 1);  // better price
    EXPECT_EQ(book.best(Side::Buy), 105);
    book.add(3, 95, 10, Side::Buy, 2);  // worse price, best unchanged
    EXPECT_EQ(book.best(Side::Buy), 105);
}

TEST(OrderBook, AddTracksCachedBestAsk) {
    OrderBook book(kMin, kMax);
    book.add(1, 100, 10, Side::Sell, 0);
    EXPECT_EQ(book.best(Side::Sell), 100);
    book.add(2, 95, 10, Side::Sell, 1);  // better (lower) price
    EXPECT_EQ(book.best(Side::Sell), 95);
    book.add(3, 105, 10, Side::Sell, 2);  // worse, unchanged
    EXPECT_EQ(book.best(Side::Sell), 95);
}

TEST(OrderBook, CancelUnknownIdReturnsNotFound) {
    OrderBook book(kMin, kMax);
    EXPECT_EQ(book.cancel(42), CancelResult::NotFound);
}

TEST(OrderBook, CancelRemovesOrderAndFindsNothingAfterward) {
    OrderBook book(kMin, kMax);
    book.add(1, 100, 10, Side::Buy, 0);
    ASSERT_NE(book.find(1), nullptr);
    EXPECT_EQ(book.cancel(1), CancelResult::Cancelled);
    EXPECT_EQ(book.find(1), nullptr);
}

TEST(OrderBook, CancelOnlyAffectsTheCancelledOrder) {
    OrderBook book(kMin, kMax);
    book.add(1, 100, 5, Side::Buy, 0);
    book.add(2, 100, 5, Side::Buy, 1);
    book.cancel(1);
    Order* remaining = book.find(2);
    ASSERT_NE(remaining, nullptr);
    EXPECT_EQ(remaining->quantity, 5);
    EXPECT_EQ(book.level(Side::Buy, 100).head, remaining);
    EXPECT_EQ(book.level(Side::Buy, 100).order_count, 1u);
}

// Exercises the bitmap rescan (scan_down): as each level empties, best() must
// jump to the next-lower occupied level rather than staying stale.
TEST(OrderBook, BestRescansDownAcrossLevelsWhenTouchEmpties) {
    OrderBook book(kMin, kMax);
    book.add(1, 100, 10, Side::Buy, 0);
    book.add(2, 90, 10, Side::Buy, 1);
    book.add(3, 80, 10, Side::Buy, 2);
    ASSERT_EQ(book.best(Side::Buy), 100);
    book.cancel(1);
    EXPECT_EQ(book.best(Side::Buy), 90);
    book.cancel(2);
    EXPECT_EQ(book.best(Side::Buy), 80);
    book.cancel(3);
    EXPECT_FALSE(book.in_range(book.best(Side::Buy)));
}

// Same as above but for the ask side (scan_up), and crossing a 64-bit bitmap
// word boundary (levels 60 and 130 land in different words).
TEST(OrderBook, BestRescansUpAcrossLevelsWhenTouchEmpties) {
    OrderBook book(kMin, kMax);
    book.add(1, 60, 10, Side::Sell, 0);
    book.add(2, 130, 10, Side::Sell, 1);
    book.add(3, 200, 10, Side::Sell, 2);
    ASSERT_EQ(book.best(Side::Sell), 60);
    book.cancel(1);
    EXPECT_EQ(book.best(Side::Sell), 130);
    book.cancel(2);
    EXPECT_EQ(book.best(Side::Sell), 200);
    book.cancel(3);
    EXPECT_FALSE(book.in_range(book.best(Side::Sell)));
}

TEST(OrderBook, MultipleOrdersAtSameLevelPreserveInsertionOrder) {
    OrderBook book(kMin, kMax);
    Order* a = book.add(1, 100, 5, Side::Buy, 0);
    Order* b = book.add(2, 100, 5, Side::Buy, 1);
    EXPECT_EQ(book.level(Side::Buy, 100).head, a);
    EXPECT_EQ(book.level(Side::Buy, 100).tail, b);
    EXPECT_EQ(a->next, b);
    EXPECT_EQ(b->prev, a);
}
