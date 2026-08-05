#include "lobengine/exchange/matching_loop.hpp"

#include <thread>
#include <type_traits>

namespace lobengine::exchange {

void run_matching_loop(MatchingEngine& engine, concurrency::SPSCRingBuffer<protocol::FixLiteMessage>& orders_in,
                        concurrency::SPSCRingBuffer<protocol::MarketDataMessage>& md_out,
                        const std::atomic<bool>& stop) {
    SeqNum next_md_seq = 0;
    auto publish = [&](const protocol::MarketDataMessage& msg) { md_out.try_push(msg); };

    while (!stop.load(std::memory_order_relaxed)) {
        protocol::FixLiteMessage msg;
        if (!orders_in.try_pop(msg)) {
            std::this_thread::yield();
            continue;
        }

        std::visit(
            [&](const auto& m) {
                using T = std::decay_t<decltype(m)>;
                if constexpr (std::is_same_v<T, protocol::NewOrderMessage>) {
                    auto fills = engine.submit(m.id, m.side, m.type, m.price, m.quantity, m.seq);
                    for (const auto& fill : fills) {
                        publish(protocol::TradeMd{fill.resting_order_id, fill.aggressor_order_id, fill.price,
                                                   fill.quantity, next_md_seq++});
                    }
                    const Order* resting = engine.book().find(m.id);
                    if (resting != nullptr) {
                        publish(protocol::AddOrderMd{m.id, resting->side, resting->price, resting->quantity,
                                                      next_md_seq++});
                    }
                } else if constexpr (std::is_same_v<T, protocol::CancelRequestMessage>) {
                    if (engine.cancel(m.id) == CancelResult::Cancelled) {
                        publish(protocol::DeleteOrderMd{m.id, next_md_seq++});
                    }
                } else {
                    static_assert(std::is_same_v<T, protocol::CancelReplaceMessage>);
                    ModifyResult result = engine.modify(m.id, m.new_price, m.new_quantity, m.seq);
                    if (result == ModifyResult::Applied || result == ModifyResult::AppliedLostPriority) {
                        publish(protocol::DeleteOrderMd{m.id, next_md_seq++});
                        const Order* order = engine.book().find(m.id);
                        if (order != nullptr) {
                            publish(protocol::AddOrderMd{m.id, order->side, order->price, order->quantity,
                                                          next_md_seq++});
                        }
                    }
                }
            },
            msg);
    }
}

}  // namespace lobengine::exchange
