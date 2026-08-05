#include "lobengine/protocol/market_data.hpp"

namespace lobengine::protocol {

namespace {

constexpr std::uint8_t kAddTag = 'A';
constexpr std::uint8_t kTradeTag = 'T';
constexpr std::uint8_t kDeleteTag = 'D';

void write_u8(std::span<std::byte> buf, std::size_t& offset, std::uint8_t v) { buf[offset++] = static_cast<std::byte>(v); }

std::uint8_t read_u8(std::span<const std::byte> buf, std::size_t& offset) {
    return std::to_integer<std::uint8_t>(buf[offset++]);
}

void write_be32(std::span<std::byte> buf, std::size_t& offset, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) {
        write_u8(buf, offset, static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

std::uint32_t read_be32(std::span<const std::byte> buf, std::size_t& offset) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v = static_cast<std::uint32_t>((v << 8) | read_u8(buf, offset));
    }
    return v;
}

void write_be64(std::span<std::byte> buf, std::size_t& offset, std::uint64_t v) {
    for (int i = 7; i >= 0; --i) {
        write_u8(buf, offset, static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

std::uint64_t read_be64(std::span<const std::byte> buf, std::size_t& offset) {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v = (v << 8) | read_u8(buf, offset);
    }
    return v;
}

void write_price(std::span<std::byte> buf, std::size_t& offset, Price v) {
    write_be32(buf, offset, static_cast<std::uint32_t>(v));
}

Price read_price(std::span<const std::byte> buf, std::size_t& offset) {
    return static_cast<Price>(read_be32(buf, offset));
}

void write_qty(std::span<std::byte> buf, std::size_t& offset, Qty v) { write_be64(buf, offset, static_cast<std::uint64_t>(v)); }

Qty read_qty(std::span<const std::byte> buf, std::size_t& offset) { return static_cast<Qty>(read_be64(buf, offset)); }

}  // namespace

std::size_t encode(const MarketDataMessage& msg, std::span<std::byte> out) {
    std::size_t offset = 0;
    std::visit(
        [&](const auto& m) {
            using T = std::decay_t<decltype(m)>;
            if constexpr (std::is_same_v<T, AddOrderMd>) {
                write_u8(out, offset, kAddTag);
                write_be64(out, offset, m.id);
                write_u8(out, offset, static_cast<std::uint8_t>(m.side == Side::Buy ? 0 : 1));
                write_price(out, offset, m.price);
                write_qty(out, offset, m.quantity);
                write_be64(out, offset, m.seq);
            } else if constexpr (std::is_same_v<T, TradeMd>) {
                write_u8(out, offset, kTradeTag);
                write_be64(out, offset, m.resting_id);
                write_be64(out, offset, m.aggressor_id);
                write_price(out, offset, m.price);
                write_qty(out, offset, m.quantity);
                write_be64(out, offset, m.seq);
            } else {
                static_assert(std::is_same_v<T, DeleteOrderMd>);
                write_u8(out, offset, kDeleteTag);
                write_be64(out, offset, m.id);
                write_be64(out, offset, m.seq);
            }
        },
        msg);
    return offset;
}

MarketDataDecodeResult decode(std::span<const std::byte> raw, MarketDataMessage& out, std::size_t& consumed) {
    if (raw.empty()) return MarketDataDecodeResult::TooShort;
    std::size_t offset = 0;
    std::uint8_t tag = read_u8(raw, offset);

    switch (tag) {
        case kAddTag: {
            constexpr std::size_t kSize = 1 + 8 + 1 + 4 + 8 + 8;
            if (raw.size() < kSize) return MarketDataDecodeResult::TooShort;
            OrderId id = read_be64(raw, offset);
            Side side = read_u8(raw, offset) == 0 ? Side::Buy : Side::Sell;
            Price price = read_price(raw, offset);
            Qty quantity = read_qty(raw, offset);
            SeqNum seq = read_be64(raw, offset);
            out = AddOrderMd{id, side, price, quantity, seq};
            consumed = offset;
            return MarketDataDecodeResult::Ok;
        }
        case kTradeTag: {
            constexpr std::size_t kSize = 1 + 8 + 8 + 4 + 8 + 8;
            if (raw.size() < kSize) return MarketDataDecodeResult::TooShort;
            OrderId resting_id = read_be64(raw, offset);
            OrderId aggressor_id = read_be64(raw, offset);
            Price price = read_price(raw, offset);
            Qty quantity = read_qty(raw, offset);
            SeqNum seq = read_be64(raw, offset);
            out = TradeMd{resting_id, aggressor_id, price, quantity, seq};
            consumed = offset;
            return MarketDataDecodeResult::Ok;
        }
        case kDeleteTag: {
            constexpr std::size_t kSize = 1 + 8 + 8;
            if (raw.size() < kSize) return MarketDataDecodeResult::TooShort;
            OrderId id = read_be64(raw, offset);
            SeqNum seq = read_be64(raw, offset);
            out = DeleteOrderMd{id, seq};
            consumed = offset;
            return MarketDataDecodeResult::Ok;
        }
        default:
            return MarketDataDecodeResult::UnknownMsgType;
    }
}

}  // namespace lobengine::protocol
