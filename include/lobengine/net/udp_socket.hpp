#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace lobengine::net {

// Thin RAII wrapper over a POSIX UDP socket — used to simulate a multicast
// market-data feed via loopback (see CLAUDE.md's architecture diagram).
// macOS/Linux only (BSD sockets); this project has no native Windows build
// (see CLAUDE.md's environment notes), so no Winsock port is planned.
class UdpSocket {
public:
    // Binds to (host, port) so this socket can receive; pass port 0 for an
    // ephemeral, OS-assigned port (query it back via local_port()).
    // Returns std::nullopt on an invalid address or a socket()/bind()
    // failure — consistent with this codebase's preference for explicit
    // result types over exceptions (see CancelResult/ModifyResult/
    // DecodeResult), even though, unlike those, this is a one-time
    // startup/resource-acquisition failure rather than a per-message
    // business outcome.
    //
    // `receive_timeout` of zero (the default) means receive() blocks
    // indefinitely, matching M3's original behavior. A nonzero timeout
    // makes receive() return 0 after that long with no datagram — added in
    // M4 so a thread loop reading this socket can wake up periodically to
    // check a stop flag instead of blocking in recvfrom() forever (see
    // exchange/order_gateway.hpp and strategy/market_maker.hpp).
    static std::optional<UdpSocket> create(const std::string& host, std::uint16_t port,
                                            std::chrono::milliseconds receive_timeout = std::chrono::milliseconds{0});

    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;

    // Sends `data` to (host, port) as one datagram. Returns false on an
    // invalid address, a send error, or a short write.
    bool send_to(const std::string& host, std::uint16_t port, std::span<const std::byte> data) const;

    // Receives a single datagram into `buffer`. Returns the number of bytes
    // received, or 0 on error, a zero-length datagram, or (if a nonzero
    // receive_timeout was set at creation) a timeout with nothing received.
    std::size_t receive(std::span<std::byte> buffer) const;

    std::uint16_t local_port() const;

private:
    explicit UdpSocket(int fd) : fd_(fd) {}

    int fd_;
};

}  // namespace lobengine::net
