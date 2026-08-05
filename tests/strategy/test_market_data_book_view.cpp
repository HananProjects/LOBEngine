#include "lobengine/strategy/market_data_book_view.hpp"

#include <gtest/gtest.h>

#include <limits>

using namespace lobengine;
using namespace lobengine::strategy;
using namespace lobengine::protocol;

TEST(MarketDataBookView, StartsWithNoLiquidity) {
    MarketDataBookView view;
    EXPECT_EQ(view.best_bid(), std::numeric_limits<Price>::min());
    EXPECT_EQ(view.best_ask(), std::numeric_limits<Price>::max());
    EXPECT_EQ(view.resting_order_count(), 0u);
}

TEST(MarketDataBookView, AddTracksBestBidAndAsk) {
    MarketDataBookView view;
    view.apply(AddOrderMd{1, Side::Buy, 100, 10, 0});
    EXPECT_EQ(view.best_bid(), 100);

    view.apply(AddOrderMd{2, Side::Buy, 105, 10, 1});  // better bid
    EXPECT_EQ(view.best_bid(), 105);

    view.apply(AddOrderMd{3, Side::Sell, 110, 10, 2});
    EXPECT_EQ(view.best_ask(), 110);

    view.apply(AddOrderMd{4, Side::Sell, 108, 10, 3});  // better ask
    EXPECT_EQ(view.best_ask(), 108);

    EXPECT_EQ(view.resting_order_count(), 4u);
}

TEST(MarketDataBookView, TradeReducesRestingOrderQuantity) {
    MarketDataBookView view;
    view.apply(AddOrderMd{1, Side::Buy, 100, 10, 0});
    view.apply(TradeMd{1, 99, 100, 4, 1});  // 4 of the 10 traded away
    EXPECT_EQ(view.resting_order_count(), 1u);
    EXPECT_EQ(view.best_bid(), 100);  // still resting, still best
}

TEST(MarketDataBookView, TradeFullyConsumingOrderRemovesIt) {
    MarketDataBookView view;
    view.apply(AddOrderMd{1, Side::Buy, 100, 10, 0});
    view.apply(TradeMd{1, 99, 100, 10, 1});  // fully filled
    EXPECT_EQ(view.resting_order_count(), 0u);
    EXPECT_EQ(view.best_bid(), std::numeric_limits<Price>::min());
}

TEST(MarketDataBookView, DeleteRemovesOnlyThatOrder) {
    MarketDataBookView view;
    view.apply(AddOrderMd{1, Side::Buy, 100, 10, 0});
    view.apply(AddOrderMd{2, Side::Buy, 95, 10, 1});
    view.apply(DeleteOrderMd{1, 2});

    EXPECT_EQ(view.resting_order_count(), 1u);
    EXPECT_EQ(view.best_bid(), 95);  // the better order (1) is gone, 95 is what's left
}

TEST(MarketDataBookView, TradeForUnknownIdIsIgnored) {
    MarketDataBookView view;
    // No prior Add for id 7 — this view never saw it rest (e.g. it fully
    // filled as an aggressor and never got an AddOrderMd). Must not crash
    // or fabricate a negative-quantity entry.
    view.apply(TradeMd{7, 8, 100, 5, 0});
    EXPECT_EQ(view.resting_order_count(), 0u);
}
