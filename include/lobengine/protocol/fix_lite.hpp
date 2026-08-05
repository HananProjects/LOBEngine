#pragma once

#include <string>
#include <variant>

#include "lobengine/core/types.hpp"

namespace lobengine::protocol {

// ASCII, SOH (0x01)-delimited, tag=value order-entry protocol — a
// deliberately trimmed-down FIX: no BeginString/BodyLength/CheckSum
// envelope, no session layer, only the tags the three message types below
// actually need. Real FIX tag numbers are reused where a natural mapping
// exists (35=MsgType, 11=ClOrdID, 54=Side, 40=OrdType, 44=Price, 38=OrderQty)
// so the wire format is recognizable, not just documented; see CLAUDE.md's
// protocol section for why this trade lower message volume for
// human-debuggability, the opposite tradeoff from market_data.hpp's binary
// format.
inline constexpr char kSoh = '\x01';

struct NewOrderMessage {
    OrderId id;
    Side side;
    OrderType type;
    Price price;  // ignored on the receiving MatchingEngine::submit() for Market orders
    Qty quantity;
    SeqNum seq;

    bool operator==(const NewOrderMessage&) const = default;
};

struct CancelRequestMessage {
    OrderId id;
    SeqNum seq;

    bool operator==(const CancelRequestMessage&) const = default;
};

struct CancelReplaceMessage {
    OrderId id;
    Price new_price;
    Qty new_quantity;
    SeqNum seq;

    bool operator==(const CancelReplaceMessage&) const = default;
};

using FixLiteMessage = std::variant<NewOrderMessage, CancelRequestMessage, CancelReplaceMessage>;

// SOH-terminated (the terminator counts as message framing on the wire, so
// a stream of these can be split back into individual messages without a
// length prefix).
std::string encode(const FixLiteMessage& msg);

enum class DecodeResult { Ok, Malformed, UnknownMsgType };

// `raw` should not include the trailing SOH (strip it, or split on it,
// before calling — see encode()'s framing note above).
DecodeResult decode(std::string_view raw, FixLiteMessage& out);

}  // namespace lobengine::protocol
