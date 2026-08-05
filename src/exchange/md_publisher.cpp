#include "lobengine/exchange/md_publisher.hpp"

#include <array>
#include <thread>

namespace lobengine::exchange {

void run_md_publisher(net::UdpSocket& send_socket, concurrency::SPSCRingBuffer<protocol::MarketDataMessage>& md_in,
                       std::span<const Subscriber> subscribers, const std::atomic<bool>& stop) {
    std::array<std::byte, protocol::kMaxEncodedSize> buf{};

    while (!stop.load(std::memory_order_relaxed)) {
        protocol::MarketDataMessage msg;
        if (!md_in.try_pop(msg)) {
            std::this_thread::yield();
            continue;
        }

        std::size_t size = protocol::encode(msg, std::span(buf.data(), buf.size()));
        for (const auto& sub : subscribers) {
            send_socket.send_to(sub.host, sub.port, std::span(buf.data(), size));
        }
    }
}

}  // namespace lobengine::exchange
