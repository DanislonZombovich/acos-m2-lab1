#pragma once

#include <cstdint>
#include <string>

namespace chat {

class SocketFd {
public:
    SocketFd() = default;
    explicit SocketFd(int fd) noexcept;
    ~SocketFd();

    SocketFd(const SocketFd&) = delete;
    SocketFd& operator=(const SocketFd&) = delete;

    SocketFd(SocketFd&& other) noexcept;
    SocketFd& operator=(SocketFd&& other) noexcept;

    int get() const noexcept;
    bool valid() const noexcept;
    int release() noexcept;
    void reset(int new_fd = -1) noexcept;

private:
    int fd_{-1};
};

void ignore_sigpipe();
std::string format_errno(const std::string& context, int err_num);
bool set_nonblocking(int fd, std::string& error);
bool parse_port(const std::string& text, bool allow_zero, uint16_t& out_port);

SocketFd create_tcp_listener(const std::string& host, uint16_t port, int backlog, uint16_t& out_bound_port, std::string& error);
SocketFd connect_tcp(const std::string& host, uint16_t port, int timeout_ms, std::string& error);
bool send_all(int fd, const std::string& data, int timeout_ms, std::string& error);

}
