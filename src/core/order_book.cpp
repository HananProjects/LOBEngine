#include "lobengine/core/order_book.hpp"

#include <bit>

namespace lobengine {

namespace {
std::size_t word_count(std::size_t range) { return (range + 63) / 64; }
}  // namespace

OrderBook::OrderBook(Price min_price, Price max_price)
    : min_price_(min_price),
      max_price_(max_price),
      bid_levels_(static_cast<std::size_t>(max_price - min_price + 1)),
      ask_levels_(static_cast<std::size_t>(max_price - min_price + 1)),
      bid_occupied_(word_count(static_cast<std::size_t>(max_price - min_price + 1)), 0),
      ask_occupied_(word_count(static_cast<std::size_t>(max_price - min_price + 1)), 0),
      cached_best_bid_(min_price - 1),
      cached_best_ask_(max_price + 1) {
    for (std::size_t i = 0; i < bid_levels_.size(); ++i) {
        Price price = min_price_ + static_cast<Price>(i);
        bid_levels_[i].price = price;
        ask_levels_[i].price = price;
    }
}

PriceLevel& OrderBook::level(Side side, Price price) noexcept {
    return (side == Side::Buy ? bid_levels_ : ask_levels_)[index_of(price)];
}

const PriceLevel& OrderBook::level(Side side, Price price) const noexcept {
    return (side == Side::Buy ? bid_levels_ : ask_levels_)[index_of(price)];
}

void OrderBook::set_occupied(Side side, Price price, bool occupied) noexcept {
    auto& bits = (side == Side::Buy) ? bid_occupied_ : ask_occupied_;
    std::size_t idx = index_of(price);
    std::size_t word = idx / 64;
    std::uint64_t mask = std::uint64_t{1} << (idx % 64);
    if (occupied) {
        bits[word] |= mask;
    } else {
        bits[word] &= ~mask;
    }
}

Price OrderBook::scan_down(std::size_t hi_idx_inclusive) const noexcept {
    std::size_t word = hi_idx_inclusive / 64;
    unsigned bit_in_word = static_cast<unsigned>(hi_idx_inclusive % 64);
    std::uint64_t mask = (bit_in_word == 63) ? ~std::uint64_t{0} : ((std::uint64_t{1} << (bit_in_word + 1)) - 1);
    std::uint64_t w = bid_occupied_[word] & mask;
    if (w != 0) {
        auto bit = static_cast<std::size_t>(63 - std::countl_zero(w));
        return min_price_ + static_cast<Price>(word * 64 + bit);
    }
    for (std::size_t idx = word; idx-- > 0;) {
        if (bid_occupied_[idx] != 0) {
            auto bit = static_cast<std::size_t>(63 - std::countl_zero(bid_occupied_[idx]));
            return min_price_ + static_cast<Price>(idx * 64 + bit);
        }
    }
    return min_price_ - 1;
}

Price OrderBook::scan_up(std::size_t lo_idx_inclusive) const noexcept {
    std::size_t word = lo_idx_inclusive / 64;
    unsigned bit_in_word = static_cast<unsigned>(lo_idx_inclusive % 64);
    std::uint64_t mask = ~std::uint64_t{0} << bit_in_word;
    std::uint64_t w = ask_occupied_[word] & mask;
    if (w != 0) {
        auto bit = static_cast<std::size_t>(std::countr_zero(w));
        return min_price_ + static_cast<Price>(word * 64 + bit);
    }
    for (std::size_t idx = word + 1; idx < ask_occupied_.size(); ++idx) {
        if (ask_occupied_[idx] != 0) {
            auto bit = static_cast<std::size_t>(std::countr_zero(ask_occupied_[idx]));
            return min_price_ + static_cast<Price>(idx * 64 + bit);
        }
    }
    return max_price_ + 1;
}

Order* OrderBook::add(OrderId id, Price price, Qty quantity, Side side, SeqNum seq) {
    Order* order = pool_.acquire();
    if (order == nullptr) return nullptr;  // pool exhausted — see kOrderPoolCapacity
    order->id = id;
    order->price = price;
    order->quantity = quantity;
    order->side = side;
    order->type = OrderType::Limit;
    order->sequence = seq;

    PriceLevel& lvl = level(side, price);
    bool was_empty = lvl.empty();
    lvl.push_back(order);
    id_index_.emplace(id, order);

    if (was_empty) {
        set_occupied(side, price, true);
        if (side == Side::Buy) {
            if (!in_range(cached_best_bid_) || price > cached_best_bid_) cached_best_bid_ = price;
        } else {
            if (!in_range(cached_best_ask_) || price < cached_best_ask_) cached_best_ask_ = price;
        }
    }
    return order;
}

void OrderBook::remove(Order* order) {
    Side side = order->side;
    Price price = order->price;
    PriceLevel& lvl = level(side, price);
    lvl.unlink(order);
    id_index_.erase(order->id);

    if (lvl.empty()) {
        set_occupied(side, price, false);
        std::size_t idx = index_of(price);
        if (side == Side::Buy && price == cached_best_bid_) {
            cached_best_bid_ = (idx == 0) ? (min_price_ - 1) : scan_down(idx - 1);
        } else if (side == Side::Sell && price == cached_best_ask_) {
            cached_best_ask_ = (idx + 1 >= ask_levels_.size()) ? (max_price_ + 1) : scan_up(idx + 1);
        }
    }
    pool_.release(order);
}

CancelResult OrderBook::cancel(OrderId id) {
    Order* order = find(id);
    if (order == nullptr) return CancelResult::NotFound;
    remove(order);
    return CancelResult::Cancelled;
}

void OrderBook::reduce(Order* order, Qty amount) { level(order->side, order->price).reduce(order, amount); }

Order* OrderBook::find(OrderId id) const {
    auto it = id_index_.find(id);
    return it == id_index_.end() ? nullptr : it->second;
}

}  // namespace lobengine
