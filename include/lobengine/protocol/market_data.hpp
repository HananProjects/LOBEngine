#pragma once

#include <cstddef>
#include <span>
#include <variant>

#include "lobengine/core/types.hpp"

namespace lobengine::protocol {

// Binary, big-endian, fixed-layout ITCH-inspired market-data protocol — the
// opposite tradeoff from fix_lite.hpp: dense and fast to encode/decode, not
// human-readable on the wire. Every message is a 1-byte type tag followed
// by its fields; fields are serialized one at a time into the output
// buffer (never memcpy'd from the struct directly — struct layout/padding
// isn't portable across compilers/platforms, field-by-field serialization
// always is).

struct AddOrderMd {
    OrderId id;
    Side side;
    Price price;
    Qty quantity;
    SeqNum seq;

    bool operator==(const AddOrderMd&) const = default;
};

struct TradeMd {
    OrderId resting_id;
    OrderId aggressor_id;
    Price price;
    Qty quantity;
    SeqNum seq;

    bool operator==(const TradeMd&) const = default;
};

struct DeleteOrderMd {
    OrderId id;
    SeqNum seq;

    bool operator==(const DeleteOrderMd&) const = default;
};

using MarketDataMessage = std::variant<AddOrderMd, TradeMd, DeleteOrderMd>;

// Upper bound on any single encoded message's size (the largest, TradeMd,
// is 37 bytes) — callers size buffers with this.
inline constexpr std::size_t kMaxEncodedSize = 64;

// Precondition: out.size() >= kMaxEncodedSize. Returns the number of bytes
// actually written.
std::size_t encode(const MarketDataMessage& msg, std::span<std::byte> out);

enum class MarketDataDecodeResult { Ok, TooShort, UnknownMsgType };

// Decodes exactly one message starting at raw[0]. `consumed` is set to the
// number of bytes that message occupied, so a caller framing several
// messages back-to-back in one buffer can advance and decode the next.
MarketDataDecodeResult decode(std::span<const std::byte> raw, MarketDataMessage& out, std::size_t& consumed);

}  // namespace lobengine::protocol
