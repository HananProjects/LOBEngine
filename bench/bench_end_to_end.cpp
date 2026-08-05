#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "lobengine/bench/latency_histogram.hpp"
#include "lobengine/exchange/matching_loop.hpp"
#include "lobengine/exchange/md_publisher.hpp"
#include "lobengine/exchange/order_gateway.hpp"
#include "lobengine/net/udp_socket.hpp"

using namespace lobengine;
using namespace lobengine::exchange;
using namespace lobengine::concurrency;
using namespace lobengine::protocol;
using namespace lobengine::net;
using namespace lobengine::bench;

namespace {

constexpr Price kMin = 0;
constexpr Price kMax = 100000;
constexpr auto kRecvTimeout = std::chrono::milliseconds(20);
constexpr std::size_t kIterations = 2000;
constexpr Price kRestingPrice = 10000;
constexpr Qty kPerTradeQty = 1;

// Real syscalls in the loop (recvfrom, not a spin on shared memory), so
// this polls with a generous per-call timeout rather than busy-spinning.
bool wait_for_market_data(UdpSocket& socket, MarketDataMessage& out, std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<std::byte, kMaxEncodedSize> buf{};
    while (std::chrono::steady_clock::now() < deadline) {
        std::size_t received = socket.receive(std::span(buf.data(), buf.size()));
        if (received == 0) continue;
        std::size_t consumed = 0;
        if (decode(std::span(buf.data(), received), out, consumed) == MarketDataDecodeResult::Ok) return true;
    }
    return false;
}

}  // namespace

int main() {
    MatchingEngine engine(kMin, kMax);
    SPSCRingBuffer<FixLiteMessage> orders_in(1024);
    SPSCRingBuffer<MarketDataMessage> md_out(1024);
    std::atomic<bool> stop{false};

    auto gateway_socket = UdpSocket::create("127.0.0.1", 0, kRecvTimeout);
    auto md_send_socket = UdpSocket::create("127.0.0.1", 0);
    auto monitor_socket = UdpSocket::create("127.0.0.1", 0, kRecvTimeout);
    auto sender_socket = UdpSocket::create("127.0.0.1", 0);
    if (!gateway_socket || !md_send_socket || !monitor_socket || !sender_socket) {
        std::fprintf(stderr, "bench_end_to_end: failed to create sockets\n");
        return 1;
    }
    std::uint16_t gateway_port = gateway_socket->local_port();
    std::vector<Subscriber> subscribers{{"127.0.0.1", monitor_socket->local_port()}};

    std::thread gateway_thread([&] { run_order_gateway(*gateway_socket, orders_in, stop); });
    std::thread matching_thread([&] { run_matching_loop(engine, orders_in, md_out, stop); });
    std::thread publisher_thread([&] { run_md_publisher(*md_send_socket, md_out, subscribers, stop); });

    auto send_message = [&](const FixLiteMessage& msg) {
        std::string wire = encode(msg);
        sender_socket->send_to("127.0.0.1", gateway_port,
                                std::span(reinterpret_cast<const std::byte*>(wire.data()), wire.size()));
    };

    // Seed one large resting order that every timed iteration partially
    // fills against, instead of re-quoting liquidity inside the timed loop.
    send_message(NewOrderMessage{999999, Side::Sell, OrderType::Limit, kRestingPrice,
                                  static_cast<Qty>(kIterations * static_cast<std::size_t>(kPerTradeQty) + 1000), 0});
    MarketDataMessage seed_ack;
    if (!wait_for_market_data(*monitor_socket, seed_ack, std::chrono::seconds(5))) {
        std::fprintf(stderr, "bench_end_to_end: seed order never landed\n");
        stop.store(true);
        gateway_thread.join();
        matching_thread.join();
        publisher_thread.join();
        return 1;
    }

    LatencyHistogram hist(kIterations);
    for (std::size_t i = 0; i < kIterations; ++i) {
        auto t1 = std::chrono::steady_clock::now();
        send_message(NewOrderMessage{static_cast<OrderId>(i + 1), Side::Buy, OrderType::Limit, kRestingPrice,
                                      kPerTradeQty, static_cast<SeqNum>(i)});

        MarketDataMessage msg;
        bool got = wait_for_market_data(*monitor_socket, msg, std::chrono::seconds(2));
        auto t2 = std::chrono::steady_clock::now();
        if (!got || !std::holds_alternative<TradeMd>(msg)) {
            std::fprintf(stderr, "bench_end_to_end: missing/unexpected trade at iteration %zu\n", i);
            break;
        }
        hist.record(t2 - t1);
    }

    stop.store(true);
    gateway_thread.join();
    matching_thread.join();
    publisher_thread.join();

    std::printf("%-28s n=%-8zu p50=%-6llu p90=%-6llu p99=%-6llu p99.9=%-6llu max=%-8llu mean=%.1f ns\n",
                "wire-to-fill", hist.count(), static_cast<unsigned long long>(hist.percentile(50)),
                static_cast<unsigned long long>(hist.percentile(90)),
                static_cast<unsigned long long>(hist.percentile(99)),
                static_cast<unsigned long long>(hist.percentile(99.9)),
                static_cast<unsigned long long>(hist.max()), hist.mean());
    return 0;
}
