#include "lobengine/net/udp_socket.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace lobengine::net {

namespace {

bool make_addr(const std::string& host, std::uint16_t port, sockaddr_in& out) {
    out = sockaddr_in{};
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    return ::inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1;
}

}  // namespace

std::optional<UdpSocket> UdpSocket::create(const std::string& host, std::uint16_t port,
                                            std::chrono::milliseconds receive_timeout) {
    sockaddr_in addr;
    if (!make_addr(host, port, addr)) return std::nullopt;

    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return std::nullopt;

    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        return std::nullopt;
    }

    if (receive_timeout.count() > 0) {
        timeval tv{};
        tv.tv_sec = static_cast<decltype(tv.tv_sec)>(receive_timeout.count() / 1000);
        tv.tv_usec = static_cast<decltype(tv.tv_usec)>((receive_timeout.count() % 1000) * 1000);
        if (::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
            ::close(fd);
            return std::nullopt;
        }
    }

    return UdpSocket(fd);
}

UdpSocket::~UdpSocket() {
    if (fd_ >= 0) ::close(fd_);
}

UdpSocket::UdpSocket(UdpSocket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

bool UdpSocket::send_to(const std::string& host, std::uint16_t port, std::span<const std::byte> data) const {
    sockaddr_in addr;
    if (!make_addr(host, port, addr)) return false;
    ssize_t sent = ::sendto(fd_, data.data(), data.size(), 0, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    return sent == static_cast<ssize_t>(data.size());
}

std::size_t UdpSocket::receive(std::span<std::byte> buffer) const {
    ssize_t received = ::recvfrom(fd_, buffer.data(), buffer.size(), 0, nullptr, nullptr);
    return received < 0 ? 0 : static_cast<std::size_t>(received);
}

std::uint16_t UdpSocket::local_port() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(fd_, reinterpret_cast<sockaddr*>(&addr), &len) < 0) return 0;
    return ntohs(addr.sin_port);
}

}  // namespace lobengine::net
