#pragma once

#include <cstdint>

#include "lobengine/core/order.hpp"

namespace lobengine {

// FIFO of resting orders at a single price. Membership (occupied/empty) is
// tracked externally by OrderBook's bitmap — this struct only owns the list.
struct PriceLevel {
    Price price = 0;
    Qty total_quantity = 0;  // maintained incrementally: O(1) depth query, never re-summed
    std::uint32_t order_count = 0;
    Order* head = nullptr;  // front of FIFO — next order to fill
    Order* tail = nullptr;  // back of FIFO — new resting orders append here

    bool empty() const noexcept { return head == nullptr; }

    void push_back(Order* order) noexcept {
        order->prev = tail;
        order->next = nullptr;
        if (tail != nullptr) {
            tail->next = order;
        } else {
            head = order;
        }
        tail = order;
        total_quantity += order->quantity;
        ++order_count;
    }

    // O(1): intrusive unlink, no shifting/reallocation. Does not free `order`.
    void unlink(Order* order) noexcept {
        if (order->prev != nullptr) {
            order->prev->next = order->next;
        } else {
            head = order->next;
        }
        if (order->next != nullptr) {
            order->next->prev = order->prev;
        } else {
            tail = order->prev;
        }
        order->prev = nullptr;
        order->next = nullptr;
        total_quantity -= order->quantity;
        --order_count;
    }

    // Partial fill or quantity-decrease modify: shrinks the order in place
    // without touching its position in the FIFO.
    void reduce(Order* order, Qty amount) noexcept {
        order->quantity -= amount;
        total_quantity -= amount;
    }
};

}  // namespace lobengine
