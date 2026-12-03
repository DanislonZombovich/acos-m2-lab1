#include "common/socket_utils.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace chat {

namespace {

bool is_numeric_ipv4_like(const std::string& host) {
    if (host.empty()) {
        return false;
    }
    for (char c : host) {
        if ((c < '0' || c > '9') && c != '.') {
            return false;
        }
    }
    return true;
}

bool resolve_ipv4_address(const std::string& host, uint16_t port, sockaddr_in& out_addr, std::string& error) {
    if (host.empty()) {
        error = "empty IPv4 host";
        return false;
    }

    out_addr = sockaddr_in{};
    out_addr.sin_family = AF_INET;
    out_addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, host.c_str(), &out_addr.sin_addr) == 1) {
        return true;
    }

    if (is_numeric_ipv4_like(host)) {
        error = "invalid IPv4 address: " + host;
        return false;
    }

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    int rc = ::getaddrinfo(host.c_str(), nullptr, &hints, &res);
    if (rc != 0 || res == nullptr) {
        error = "failed to resolve host '" + host + "': " + ::gai_strerror(rc);
        return false;
    }

    const auto* resolved = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
    out_addr.sin_addr = resolved->sin_addr;
    ::freeaddrinfo(res);
    return true;
}

}

SocketFd::SocketFd(int fd) noexcept : fd_(fd) {}

SocketFd::~SocketFd() {
    reset();
}

SocketFd::SocketFd(SocketFd&& other) noexcept : fd_(other.release()) {}

SocketFd& SocketFd::operator=(SocketFd&& other) noexcept {
    if (this != &other) {
        reset(other.release());
    }
    return *this;
}

int SocketFd::get() const noexcept {
    return fd_;
}

bool SocketFd::valid() const noexcept {
    return fd_ >= 0;
}

int SocketFd::release() noexcept {
    int tmp = fd_;
    fd_ = -1;
    return tmp;
}

void SocketFd::reset(int new_fd) noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
    }
    fd_ = new_fd;
}

void ignore_sigpipe() {
    std::signal(SIGPIPE, SIG_IGN);
}

std::string format_errno(const std::string& context, int err_num) {
    return context + ": " + std::strerror(err_num) + " (errno=" + std::to_string(err_num) + ")";
}

bool set_nonblocking(int fd, std::string& error) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        error = format_errno("fcntl(F_GETFL)", errno);
        return false;
    }
    if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        error = format_errno("fcntl(F_SETFL)", errno);
        return false;
    }
    return true;
}

bool parse_port(const std::string& text, bool allow_zero, uint16_t& out_port) {
    if (text.empty()) {
        return false;
    }
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    unsigned long value = 0;
    try {
        size_t idx = 0;
        value = std::stoul(text, &idx, 10);
        if (idx != text.size()) {
            return false;
        }
    } catch (...) {
        return false;
    }
    if (value > std::numeric_limits<uint16_t>::max()) {
        return false;
    }
    if (!allow_zero && value == 0) {
        return false;
    }
    out_port = static_cast<uint16_t>(value);
    return true;
}

SocketFd create_tcp_listener(const std::string& host, uint16_t port, int backlog, uint16_t& out_bound_port, std::string& error) {
    SocketFd sock(::socket(AF_INET, SOCK_STREAM, 0));
    if (!sock.valid()) {
        error = format_errno("socket", errno);
        return SocketFd{};
    }

    int opt = 1;
    if (::setsockopt(sock.get(), SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        error = format_errno("setsockopt(SO_REUSEADDR)", errno);
        return SocketFd{};
    }

    if (!set_nonblocking(sock.get(), error)) {
        return SocketFd{};
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (host.empty() || host == "0.0.0.0") {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        if (!resolve_ipv4_address(host, port, addr, error)) {
            return SocketFd{};
        }
    }

    if (::bind(sock.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) < 0) {
        error = format_errno("bind", errno);
        return SocketFd{};
    }

    if (::listen(sock.get(), backlog) < 0) {
        error = format_errno("listen", errno);
        return SocketFd{};
    }

    sockaddr_in bound{};
    socklen_t len = sizeof(bound);
    if (::getsockname(sock.get(), reinterpret_cast<sockaddr*>(&bound), &len) < 0) {
        error = format_errno("getsockname", errno);
        return SocketFd{};
    }
    out_bound_port = ntohs(bound.sin_port);

    return sock;
}

SocketFd connect_tcp(const std::string& host, uint16_t port, int timeout_ms, std::string& error) {
    sockaddr_in addr{};
    if (!resolve_ipv4_address(host, port, addr, error)) {
        return SocketFd{};
    }

    SocketFd sock(::socket(AF_INET, SOCK_STREAM, 0));
    if (!sock.valid()) {
        error = format_errno("socket", errno);
        return SocketFd{};
    }

    if (!set_nonblocking(sock.get(), error)) {
        return SocketFd{};
    }

    int rc = ::connect(sock.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
    if (rc == 0) {
        sockaddr_in local{};
        socklen_t local_len = sizeof(local);
        if (::getsockname(sock.get(), reinterpret_cast<sockaddr*>(&local), &local_len) == 0 &&
            local.sin_addr.s_addr == addr.sin_addr.s_addr &&
            local.sin_port == addr.sin_port) {
            error = format_errno("connect", ECONNREFUSED);
            return SocketFd{};
        }
        return sock;
    }

    if (errno != EINPROGRESS) {
        error = format_errno("connect", errno);
        return SocketFd{};
    }

    pollfd pfd{};
    pfd.fd = sock.get();
    pfd.events = POLLOUT;

    while (true) {
        int prc = ::poll(&pfd, 1, timeout_ms);
        if (prc < 0) {
            if (errno == EINTR) {
                continue;
            }
            error = format_errno("poll(connect)", errno);
            return SocketFd{};
        }
        if (prc == 0) {
            error = "connect timed out after " + std::to_string(timeout_ms) + " ms";
            return SocketFd{};
        }
        break;
    }

    int so_err = 0;
    socklen_t len = sizeof(so_err);
    if (::getsockopt(sock.get(), SOL_SOCKET, SO_ERROR, &so_err, &len) < 0) {
        error = format_errno("getsockopt(SO_ERROR)", errno);
        return SocketFd{};
    }
    if (so_err != 0) {
        error = format_errno("connect", so_err);
        return SocketFd{};
    }

    sockaddr_in local{};
    socklen_t local_len = sizeof(local);
    if (::getsockname(sock.get(), reinterpret_cast<sockaddr*>(&local), &local_len) == 0 &&
        local.sin_addr.s_addr == addr.sin_addr.s_addr &&
        local.sin_port == addr.sin_port) {
        error = format_errno("connect", ECONNREFUSED);
        return SocketFd{};
    }

    return sock;
}

bool send_all(int fd, const std::string& data, int timeout_ms, std::string& error) {
    size_t sent_total = 0;
    while (sent_total < data.size()) {
        ssize_t n = ::send(fd, data.data() + sent_total, data.size() - sent_total, MSG_NOSIGNAL);
        if (n > 0) {
            sent_total += static_cast<size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            pollfd pfd{};
            pfd.fd = fd;
            pfd.events = POLLOUT;
            int prc = ::poll(&pfd, 1, timeout_ms);
            if (prc < 0) {
                if (errno == EINTR) {
                    continue;
                }
                error = format_errno("poll(send)", errno);
                return false;
            }
            if (prc == 0) {
                error = "send timed out";
                return false;
            }
            if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                error = "socket closed or error during send";
                return false;
            }
            continue;
        }
        error = format_errno("send", errno);
        return false;
    }
    return true;
}

}
