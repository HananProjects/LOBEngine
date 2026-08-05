#include "lobengine/protocol/fix_lite.hpp"

#include <gtest/gtest.h>

using namespace lobengine;
using namespace lobengine::protocol;

TEST(FixLite, NewOrderRoundTrips) {
    NewOrderMessage msg{42, Side::Buy, OrderType::Limit, 10050, 100, 7};
    std::string wire = encode(msg);

    FixLiteMessage decoded;
    ASSERT_EQ(decode(wire, decoded), DecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<NewOrderMessage>(decoded));
    EXPECT_EQ(std::get<NewOrderMessage>(decoded), msg);
}

TEST(FixLite, NewOrderRoundTripsSellMarket) {
    NewOrderMessage msg{1, Side::Sell, OrderType::Market, 0, 5, 0};
    FixLiteMessage decoded;
    ASSERT_EQ(decode(encode(msg), decoded), DecodeResult::Ok);
    EXPECT_EQ(std::get<NewOrderMessage>(decoded), msg);
}

TEST(FixLite, CancelRequestRoundTrips) {
    CancelRequestMessage msg{99, 3};
    FixLiteMessage decoded;
    ASSERT_EQ(decode(encode(msg), decoded), DecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<CancelRequestMessage>(decoded));
    EXPECT_EQ(std::get<CancelRequestMessage>(decoded), msg);
}

TEST(FixLite, CancelReplaceRoundTrips) {
    CancelReplaceMessage msg{7, 10100, 250, 12};
    FixLiteMessage decoded;
    ASSERT_EQ(decode(encode(msg), decoded), DecodeResult::Ok);
    ASSERT_TRUE(std::holds_alternative<CancelReplaceMessage>(decoded));
    EXPECT_EQ(std::get<CancelReplaceMessage>(decoded), msg);
}

TEST(FixLite, EncodedMessageIsSohDelimitedAsciiWithMsgTypeFirst) {
    NewOrderMessage msg{1, Side::Buy, OrderType::Limit, 100, 10, 0};
    std::string wire = encode(msg);
    EXPECT_EQ(wire.substr(0, 3), "35=");
    EXPECT_EQ(wire[3], 'D');
    EXPECT_EQ(wire[4], kSoh);
}

TEST(FixLite, DecodeRejectsMissingRequiredTag) {
    FixLiteMessage decoded;
    // 35=D present but no 11 (order id).
    std::string wire = std::string("35=D") + kSoh + "54=1" + kSoh + "40=2" + kSoh + "44=100" + kSoh + "38=10" +
                        kSoh + "34=0" + kSoh;
    EXPECT_EQ(decode(wire, decoded), DecodeResult::Malformed);
}

TEST(FixLite, DecodeRejectsNonNumericField) {
    FixLiteMessage decoded;
    std::string wire = std::string("35=D") + kSoh + "11=abc" + kSoh + "54=1" + kSoh + "40=2" + kSoh + "44=100" +
                        kSoh + "38=10" + kSoh + "34=0" + kSoh;
    EXPECT_EQ(decode(wire, decoded), DecodeResult::Malformed);
}

TEST(FixLite, DecodeRejectsUnknownMsgType) {
    FixLiteMessage decoded;
    std::string wire = std::string("35=Z") + kSoh + "11=1" + kSoh + "34=0" + kSoh;
    EXPECT_EQ(decode(wire, decoded), DecodeResult::UnknownMsgType);
}

TEST(FixLite, DecodeRejectsEmptyInput) {
    FixLiteMessage decoded;
    EXPECT_EQ(decode("", decoded), DecodeResult::Malformed);
}
