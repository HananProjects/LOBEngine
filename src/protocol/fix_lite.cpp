#include "lobengine/protocol/fix_lite.hpp"

#include <charconv>
#include <system_error>
#include <vector>

namespace lobengine::protocol {

namespace {

std::string numeric_field(const char* tag, auto value) {
    std::string s(tag);
    s += '=';
    s += std::to_string(value);
    s += kSoh;
    return s;
}

std::string char_field(const char* tag, char value) {
    std::string s(tag);
    s += '=';
    s += value;
    s += kSoh;
    return s;
}

struct ParsedField {
    std::string_view tag;
    std::string_view value;
};

// Splits `raw` on SOH into tag=value tokens. Tokens without an '=' are
// skipped; decode() checks for missing *required* tags itself, so a
// dropped malformed token still surfaces as Malformed one layer up.
std::vector<ParsedField> tokenize(std::string_view raw) {
    std::vector<ParsedField> fields;
    std::size_t pos = 0;
    while (pos < raw.size()) {
        std::size_t soh = raw.find(kSoh, pos);
        std::string_view token =
            raw.substr(pos, soh == std::string_view::npos ? std::string_view::npos : soh - pos);
        std::size_t eq = token.find('=');
        if (eq != std::string_view::npos) {
            fields.push_back({token.substr(0, eq), token.substr(eq + 1)});
        }
        if (soh == std::string_view::npos) break;
        pos = soh + 1;
    }
    return fields;
}

std::string_view find_tag(const std::vector<ParsedField>& fields, std::string_view tag) {
    for (const auto& f : fields) {
        if (f.tag == tag) return f.value;
    }
    return {};
}

template <typename T>
bool parse_int(std::string_view value, T& out) {
    if (value.empty()) return false;
    auto result = std::from_chars(value.data(), value.data() + value.size(), out);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size();
}

}  // namespace

std::string encode(const FixLiteMessage& msg) {
    return std::visit(
        [](const auto& m) -> std::string {
            using T = std::decay_t<decltype(m)>;
            if constexpr (std::is_same_v<T, NewOrderMessage>) {
                return char_field("35", 'D') + numeric_field("11", m.id) +
                       char_field("54", m.side == Side::Buy ? '1' : '2') +
                       char_field("40", m.type == OrderType::Limit ? '2' : '1') +
                       numeric_field("44", m.price) + numeric_field("38", m.quantity) +
                       numeric_field("34", m.seq);
            } else if constexpr (std::is_same_v<T, CancelRequestMessage>) {
                return char_field("35", 'F') + numeric_field("11", m.id) + numeric_field("34", m.seq);
            } else {
                static_assert(std::is_same_v<T, CancelReplaceMessage>);
                return char_field("35", 'G') + numeric_field("11", m.id) + numeric_field("44", m.new_price) +
                       numeric_field("38", m.new_quantity) + numeric_field("34", m.seq);
            }
        },
        msg);
}

FixLiteDecodeResult decode(std::string_view raw, FixLiteMessage& out) {
    std::vector<ParsedField> fields = tokenize(raw);
    std::string_view msg_type = find_tag(fields, "35");
    if (msg_type.size() != 1) return FixLiteDecodeResult::Malformed;

    OrderId id;
    SeqNum seq;
    if (!parse_int(find_tag(fields, "11"), id) || !parse_int(find_tag(fields, "34"), seq)) {
        return FixLiteDecodeResult::Malformed;
    }

    switch (msg_type[0]) {
        case 'D': {
            std::string_view side_str = find_tag(fields, "54");
            std::string_view type_str = find_tag(fields, "40");
            if (side_str.size() != 1 || type_str.size() != 1) return FixLiteDecodeResult::Malformed;

            Price price;
            Qty quantity;
            if (!parse_int(find_tag(fields, "44"), price) || !parse_int(find_tag(fields, "38"), quantity)) {
                return FixLiteDecodeResult::Malformed;
            }

            Side side;
            if (side_str[0] == '1') {
                side = Side::Buy;
            } else if (side_str[0] == '2') {
                side = Side::Sell;
            } else {
                return FixLiteDecodeResult::Malformed;
            }

            OrderType type;
            if (type_str[0] == '2') {
                type = OrderType::Limit;
            } else if (type_str[0] == '1') {
                type = OrderType::Market;
            } else {
                return FixLiteDecodeResult::Malformed;
            }

            out = NewOrderMessage{id, side, type, price, quantity, seq};
            return FixLiteDecodeResult::Ok;
        }
        case 'F': {
            out = CancelRequestMessage{id, seq};
            return FixLiteDecodeResult::Ok;
        }
        case 'G': {
            Price new_price;
            Qty new_quantity;
            if (!parse_int(find_tag(fields, "44"), new_price) || !parse_int(find_tag(fields, "38"), new_quantity)) {
                return FixLiteDecodeResult::Malformed;
            }
            out = CancelReplaceMessage{id, new_price, new_quantity, seq};
            return FixLiteDecodeResult::Ok;
        }
        default:
            return FixLiteDecodeResult::UnknownMsgType;
    }
}

}  // namespace lobengine::protocol
