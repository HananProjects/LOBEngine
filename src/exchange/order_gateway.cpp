#include "lobengine/exchange/order_gateway.hpp"

#include <array>
#include <string_view>

namespace lobengine::exchange {

void run_order_gateway(net::UdpSocket& listen_socket,
                        concurrency::SPSCRingBuffer<protocol::FixLiteMessage>& orders_out,
                        const std::atomic<bool>& stop) {
    constexpr std::size_t kBufSize = 256;
    std::array<std::byte, kBufSize> buf{};

    while (!stop.load(std::memory_order_relaxed)) {
        std::size_t received = listen_socket.receive(std::span(buf.data(), buf.size()));
        if (received == 0) continue;  // timeout or error — re-check stop and try again

        std::string_view raw(reinterpret_cast<const char*>(buf.data()), received);
        protocol::FixLiteMessage msg;
        if (protocol::decode(raw, msg) != protocol::FixLiteDecodeResult::Ok) continue;

        orders_out.try_push(msg);  // dropped silently if full — see header doc
    }
}

}  // namespace lobengine::exchange
