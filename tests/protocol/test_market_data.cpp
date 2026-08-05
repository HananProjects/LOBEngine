#include "lobengine/protocol/market_data.hpp"

#include <gtest/gtest.h>

#include <array>

using namespace lobengine;
using namespace lobengine::protocol;

namespace {
std::array<std::byte, kMaxEncodedSize> encode_to_array(const MarketDataMessage& msg, std::size_t& size) {
    std::array<std::byte, kMaxEncodedSize> buf{};
    size = encode(msg, buf);
    return buf;
}
}  // namespace

TEST(MarketData, AddOrderRoundTrips) {
    AddOrderMd msg{123, Side::Buy, 10050, 500, 9};
    std::size_t size = 0;
    auto buf = encode_to_array(msg, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(buf.data(), size), decoded, consumed), MarketDataDecodeResult::Ok);
    EXPECT_EQ(consumed, size);
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(decoded));
    EXPECT_EQ(std::get<AddOrderMd>(decoded), msg);
}

TEST(MarketData, AddOrderRoundTripsSellSideAndNegativeIsh) {
    // Price is signed; exercise a value that would misbehave under naive
    // unsigned byte-shifting if the sign weren't handled via the
    // uint32_t<->int32_t bit-cast in write_price/read_price.
    AddOrderMd msg{7, Side::Sell, -100, 1, 0};
    std::size_t size = 0;
    auto buf = encode_to_array(msg, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(buf.data(), size), decoded, consumed), MarketDataDecodeResult::Ok);
    EXPECT_EQ(std::get<AddOrderMd>(decoded), msg);
}

TEST(MarketData, TradeRoundTrips) {
    TradeMd msg{1, 2, 10075, 25, 3};
    std::size_t size = 0;
    auto buf = encode_to_array(msg, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(buf.data(), size), decoded, consumed), MarketDataDecodeResult::Ok);
    EXPECT_EQ(consumed, size);
    ASSERT_TRUE(std::holds_alternative<TradeMd>(decoded));
    EXPECT_EQ(std::get<TradeMd>(decoded), msg);
}

TEST(MarketData, DeleteOrderRoundTrips) {
    DeleteOrderMd msg{55, 4};
    std::size_t size = 0;
    auto buf = encode_to_array(msg, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(buf.data(), size), decoded, consumed), MarketDataDecodeResult::Ok);
    EXPECT_EQ(consumed, size);
    ASSERT_TRUE(std::holds_alternative<DeleteOrderMd>(decoded));
    EXPECT_EQ(std::get<DeleteOrderMd>(decoded), msg);
}

TEST(MarketData, EncodedSizesMatchDocumentedLayout) {
    std::size_t size = 0;
    encode_to_array(AddOrderMd{0, Side::Buy, 0, 0, 0}, size);
    EXPECT_EQ(size, 30u);  // 1 + 8 + 1 + 4 + 8 + 8
    encode_to_array(TradeMd{0, 0, 0, 0, 0}, size);
    EXPECT_EQ(size, 37u);  // 1 + 8 + 8 + 4 + 8 + 8
    encode_to_array(DeleteOrderMd{0, 0}, size);
    EXPECT_EQ(size, 17u);  // 1 + 8 + 8
}

TEST(MarketData, DecodeRejectsEmptyBuffer) {
    MarketDataMessage decoded;
    std::size_t consumed = 0;
    EXPECT_EQ(decode(std::span<const std::byte>{}, decoded, consumed), MarketDataDecodeResult::TooShort);
}

TEST(MarketData, DecodeRejectsTruncatedMessage) {
    AddOrderMd msg{1, Side::Buy, 100, 10, 0};
    std::size_t size = 0;
    auto buf = encode_to_array(msg, size);

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    // One byte short of the full 30-byte AddOrderMd encoding.
    EXPECT_EQ(decode(std::span(buf.data(), size - 1), decoded, consumed), MarketDataDecodeResult::TooShort);
}

TEST(MarketData, DecodeRejectsUnknownTag) {
    std::array<std::byte, 4> buf{std::byte{'Z'}, std::byte{0}, std::byte{0}, std::byte{0}};
    MarketDataMessage decoded;
    std::size_t consumed = 0;
    EXPECT_EQ(decode(std::span(buf), decoded, consumed), MarketDataDecodeResult::UnknownMsgType);
}

TEST(MarketData, ConsumedAllowsBackToBackFraming) {
    AddOrderMd add{1, Side::Buy, 100, 10, 0};
    DeleteOrderMd del{1, 1};

    std::array<std::byte, kMaxEncodedSize * 2> combined{};
    std::size_t offset = encode(add, std::span(combined.data(), combined.size()));
    offset += encode(del, std::span(combined.data() + offset, combined.size() - offset));

    MarketDataMessage decoded;
    std::size_t consumed = 0;
    ASSERT_EQ(decode(std::span(combined.data(), offset), decoded, consumed), MarketDataDecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<AddOrderMd>(decoded));
    EXPECT_EQ(std::get<AddOrderMd>(decoded), add);

    ASSERT_EQ(decode(std::span(combined.data() + consumed, offset - consumed), decoded, consumed), MarketDataDecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<DeleteOrderMd>(decoded));
    EXPECT_EQ(std::get<DeleteOrderMd>(decoded), del);
}
