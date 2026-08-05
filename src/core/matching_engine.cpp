#include "lobengine/core/matching_engine.hpp"

#include <algorithm>

namespace lobengine {

std::vector<Fill> MatchingEngine::submit(OrderId id, Side side, OrderType type, Price price, Qty quantity,
                                          SeqNum seq) {
    std::vector<Fill> fills;

    if (type == OrderType::Limit && !book_.in_range(price)) {
        return fills;  // reject: outside the book's configured tick range
    }

    Side contra = (side == Side::Buy) ? Side::Sell : Side::Buy;
    Qty remaining = quantity;

    while (remaining > 0) {
        Price contra_best = book_.best(contra);
        if (!book_.in_range(contra_best)) break;  // no liquidity left on the other side

        bool crosses = (type == OrderType::Market) ||
                       (side == Side::Buy ? contra_best <= price : contra_best >= price);
        if (!crosses) break;

        PriceLevel& lvl = book_.level(contra, contra_best);
        while (remaining > 0 && !lvl.empty()) {
            Order* resting = lvl.head;
            Qty trade_qty = std::min(remaining, resting->quantity);
            fills.push_back(Fill{resting->id, id, contra_best, trade_qty});
            book_.reduce(resting, trade_qty);
            remaining -= trade_qty;
            if (resting->quantity == 0) {
                book_.remove(resting);
            }
        }
    }

    if (remaining > 0 && type == OrderType::Limit) {
        book_.add(id, price, remaining, side, seq);
    }
    // Market orders: any unfilled remainder is dropped here (IOC) — never rests.

    return fills;
}

ModifyResult MatchingEngine::modify(OrderId id, Price new_price, Qty new_quantity, SeqNum new_seq) {
    Order* order = book_.find(id);
    if (order == nullptr) return ModifyResult::NotFound;
    if (new_quantity <= 0) return ModifyResult::Rejected;

    bool price_changed = (new_price != order->price);
    bool quantity_increased = (new_quantity > order->quantity);

    if (!price_changed && !quantity_increased) {
        Qty delta = order->quantity - new_quantity;
        if (delta > 0) book_.reduce(order, delta);
        return ModifyResult::Applied;
    }

    if (!book_.in_range(new_price)) return ModifyResult::Rejected;  // original order left untouched

    Side side = order->side;
    book_.remove(order);  // order is now deleted; must not be dereferenced again
    book_.add(id, new_price, new_quantity, side, new_seq);
    return ModifyResult::AppliedLostPriority;
}

}  // namespace lobengine
