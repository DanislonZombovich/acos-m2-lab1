#include "server/server.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <iostream>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace chat {

ChatServer::ChatServer(ServerConfig config)
    : config_(std::move(config)),
      history_(config_.max_history, config_.history_file),
      tracer_(config_.trace_states, std::clog) {
    ignore_sigpipe();
}

ChatServer::~ChatServer() {
    stop();
    sessions_.clear();
    listener_.reset();
}

bool ChatServer::start(std::string& error) {
    if (!history_.load(error)) {
        return false;
    }

    uint16_t port_out = 0;
    listener_ = create_tcp_listener(config_.host, config_.port, 128, port_out, error);
    if (!listener_.valid()) {
        return false;
    }
    bound_port_ = port_out;
    running_.store(true);
    return true;
}

void ChatServer::run() {
    while (running_.load()) {
        step(config_.poll_timeout_ms);
    }
}

void ChatServer::stop() {
    running_.store(false);
}

uint16_t ChatServer::bound_port() const noexcept {
    return bound_port_;
}

size_t ChatServer::client_count() const noexcept {
    return sessions_.size();
}

bool ChatServer::is_running() const noexcept {
    return running_.load();
}

void ChatServer::step(int timeout_ms) {
    if (!listener_.valid()) {
        return;
    }

    std::vector<pollfd> pfds;
    pfds.reserve(1 + sessions_.size());

    pollfd lfd{};
    lfd.fd = listener_.get();
    lfd.events = POLLIN;
    pfds.push_back(lfd);

    for (const auto& s : sessions_) {
        pollfd cfd{};
        cfd.fd = s.fd.get();
        cfd.events = 0;
        if (!s.eof_received && !s.close_after_flush) {
            cfd.events |= POLLIN;
        }
        if (!s.send_buffer.empty()) {
            cfd.events |= POLLOUT;
        }
        pfds.push_back(cfd);
    }

    int prc = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), timeout_ms);
    if (prc < 0) {
        if (errno == EINTR) {
            return;
        }
        std::cerr << format_errno("server poll", errno) << '\n';
        running_.store(false);
        return;
    }
    if (prc == 0) {
        return;
    }

    if ((pfds[0].revents & POLLIN) != 0) {
        accept_pending();
    }

    size_t existing_count = pfds.size() - 1;
    for (size_t i = 0; i < existing_count; ++i) {
        short rev = pfds[i + 1].revents;
        if (rev == 0) {
            continue;
        }
        if ((rev & (POLLERR | POLLNVAL)) != 0) {
            tracer_.transition(sessions_[i].state, ServerState::ErrorHandling, "socket poll error");
            sessions_[i].drop_now = true;
            continue;
        }
        if ((rev & POLLIN) != 0) {
            handle_client_read(i);
        }
        if (!sessions_[i].drop_now && (rev & POLLHUP) != 0) {
            sessions_[i].eof_received = true;
            sessions_[i].recv_buffer.clear();
            sessions_[i].close_after_flush = true;
            if (sessions_[i].send_buffer.empty()) {
                sessions_[i].drop_now = true;
            }
        }
        if (!sessions_[i].drop_now && (rev & POLLOUT) != 0) {
            handle_client_write(i);
        }
    }

    cleanup_dropped();
}

void ChatServer::accept_pending() {
    while (true) {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        int raw_fd = ::accept(listener_.get(), reinterpret_cast<sockaddr*>(&peer), &len);
        if (raw_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            std::cerr << format_errno("accept", errno) << '\n';
            break;
        }

        SocketFd client_fd(raw_fd);
        if (sessions_.size() >= config_.max_clients) {
            Response full;
            full.type = ResponseType::Error;
            full.code = "SERVER_FULL";
            full.text = "maximum client capacity reached";
            std::string wire = serialize_response(full);
            ::send(client_fd.get(), wire.data(), wire.size(), MSG_NOSIGNAL);
            continue;
        }

        std::string err;
        if (!set_nonblocking(client_fd.get(), err)) {
            std::cerr << "accept nonblocking failed: " << err << '\n';
            continue;
        }

        char ip_buf[INET_ADDRSTRLEN]{};
        ::inet_ntop(AF_INET, &peer.sin_addr, ip_buf, sizeof(ip_buf));
        std::string addr_str = std::string(ip_buf) + ":" + std::to_string(ntohs(peer.sin_port));

        ClientSession session;
        session.fd = std::move(client_fd);
        session.client_id = next_client_id_++;
        session.nickname = "user_" + std::to_string(session.client_id);
        session.peer_addr = addr_str;
        session.state = ServerState::WaitRequest;

        sessions_.push_back(std::move(session));
    }
}

void ChatServer::drain_session_frames(ClientSession& session) {
    while (!session.drop_now && !session.close_after_flush) {
        std::string line;
        bool too_large = false;
        if (!extract_frame(session.recv_buffer, line, kMaxFrameSize, too_large, session.discarding_oversized)) {
            if (too_large) {
                tracer_.transition(session.state, ServerState::ErrorHandling, "frame exceeds 4096 bytes");
                Response err;
                err.type = ResponseType::Error;
                err.code = "FRAME_TOO_LARGE";
                err.text = "frame exceeds maximum length";
                queue_response(session, err);
                tracer_.transition(session.state, ServerState::SendResponse, "send frame size error");
                try_flush(session);
                if (!session.drop_now && !session.close_after_flush) {
                    tracer_.transition(session.state, ServerState::WaitRequest, "ready for next request");
                }
                continue;
            }
            break;
        }
        process_line(session, line);
    }
}

void ChatServer::handle_client_read(size_t index) {
    ClientSession& session = sessions_[index];
    char buf[2048];

    while (!session.drop_now && !session.close_after_flush && !session.eof_received) {
        ssize_t n = ::recv(session.fd.get(), buf, sizeof(buf), 0);
        if (n > 0) {
            session.recv_buffer.append(buf, static_cast<size_t>(n));
            drain_session_frames(session);
            continue;
        }
        if (n == 0) {
            session.eof_received = true;
            break;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }
        tracer_.transition(session.state, ServerState::ErrorHandling, format_errno("recv", errno));
        session.drop_now = true;
        return;
    }

    drain_session_frames(session);

    if (session.eof_received && !session.drop_now) {
        session.recv_buffer.clear();
        session.close_after_flush = true;
        if (session.send_buffer.empty()) {
            session.drop_now = true;
        }
    }
}

void ChatServer::handle_client_write(size_t index) {
    ClientSession& session = sessions_[index];
    if (session.send_buffer.empty()) {
        return;
    }
    if (session.state != ServerState::SendResponse) {
        tracer_.transition(session.state, ServerState::SendResponse, "flush pending outbound data");
    }
    try_flush(session);
    if (!session.drop_now && !session.close_after_flush && session.send_buffer.empty()) {
        tracer_.transition(session.state, ServerState::WaitRequest, "outbound flushed");
    }
}

void ChatServer::process_line(ClientSession& session, const std::string& line) {
    Request req;
    std::string parse_err;
    if (!parse_request(line, req, parse_err)) {
        tracer_.transition(session.state, ServerState::ErrorHandling, parse_err);
        Response err;
        err.type = ResponseType::Error;
        err.code = "BAD_REQUEST";
        err.text = parse_err;
        queue_response(session, err);
        tracer_.transition(session.state, ServerState::SendResponse, "send error response");
        try_flush(session);
        if (!session.drop_now) {
            tracer_.transition(session.state, ServerState::WaitRequest, "ready after error");
        }
        return;
    }

    tracer_.transition(session.state, ServerState::ProcessRequest, "parsed command");
    handle_valid_request(session, req);

    if (!session.drop_now) {
        if (session.state != ServerState::ErrorHandling) {
            tracer_.transition(session.state, ServerState::SendResponse, "sending response");
        } else {
            tracer_.transition(session.state, ServerState::SendResponse, "sending error response");
        }
        try_flush(session);
        if (!session.drop_now && !session.close_after_flush) {
            tracer_.transition(session.state, ServerState::WaitRequest, "waiting next request");
        }
    }
}

void ChatServer::handle_valid_request(ClientSession& session, const Request& req) {
    switch (req.type) {
        case RequestType::Ping: {
            Response resp;
            resp.type = ResponseType::Pong;
            resp.text = req.text;
            queue_response(session, resp);
            break;
        }
        case RequestType::Nick: {
            if (is_nickname_taken(req.arg, session.client_id)) {
                tracer_.transition(session.state, ServerState::ErrorHandling, "nickname already in use");
                Response err;
                err.type = ResponseType::Error;
                err.code = "NICK_IN_USE";
                err.text = "nickname '" + req.arg + "' is already taken";
                queue_response(session, err);
                break;
            }
            session.nickname = req.arg;
            Response ok;
            ok.type = ResponseType::Ok;
            ok.text = "nick=" + session.nickname;
            queue_response(session, ok);
            break;
        }
        case RequestType::Msg: {
            std::string hist_err;
            ChatMessage stored = history_.append(session.nickname, req.text, hist_err);
            if (!hist_err.empty()) {
                std::cerr << "history warning: " << hist_err << '\n';
            }
            Response ok;
            ok.type = ResponseType::Ok;
            ok.text = "sent id=" + std::to_string(stored.id);
            queue_response(session, ok);
            broadcast_chat(stored, session.client_id);
            break;
        }
        case RequestType::History: {
            std::vector<ChatMessage> items = req.has_limit ? history_.recent(req.limit) : history_.all();
            Response begin;
            begin.type = ResponseType::HistBegin;
            begin.count = items.size();
            queue_response(session, begin);
            for (const auto& item : items) {
                Response row;
                row.type = ResponseType::HistItem;
                row.id = item.id;
                row.timestamp = item.timestamp;
                row.sender = item.sender;
                row.text = item.text;
                queue_response(session, row);
            }
            Response end;
            end.type = ResponseType::HistEnd;
            queue_response(session, end);
            break;
        }
        case RequestType::Users: {
            std::string list;
            for (size_t i = 0; i < sessions_.size(); ++i) {
                if (sessions_[i].drop_now) {
                    continue;
                }
                if (!list.empty()) {
                    list.push_back(',');
                }
                list += sessions_[i].nickname;
            }
            Response resp;
            resp.type = ResponseType::UsersList;
            resp.text = list;
            queue_response(session, resp);
            break;
        }
        case RequestType::Quit: {
            Response bye;
            bye.type = ResponseType::Bye;
            queue_response(session, bye);
            session.close_after_flush = true;
            break;
        }
    }
}

void ChatServer::queue_response(ClientSession& session, const Response& resp) {
    session.send_buffer += serialize_response(resp);
}

void ChatServer::broadcast_chat(const ChatMessage& msg, uint64_t exclude_client_id) {
    Response push;
    push.type = ResponseType::Chat;
    push.id = msg.id;
    push.timestamp = msg.timestamp;
    push.sender = msg.sender;
    push.text = msg.text;
    std::string wire = serialize_response(push);

    for (auto& s : sessions_) {
        if (s.client_id == exclude_client_id || s.drop_now || s.close_after_flush) {
            continue;
        }
        s.send_buffer += wire;
        try_flush(s);
    }
}

bool ChatServer::try_flush(ClientSession& session) {
    while (!session.send_buffer.empty()) {
        ssize_t n = ::send(session.fd.get(), session.send_buffer.data(), session.send_buffer.size(), MSG_NOSIGNAL);
        if (n > 0) {
            session.send_buffer.erase(0, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return true;
        }
        session.drop_now = true;
        return false;
    }

    if (session.close_after_flush && session.send_buffer.empty()) {
        session.drop_now = true;
    }
    return true;
}

bool ChatServer::is_nickname_taken(const std::string& nick, uint64_t exclude_client_id) const {
    for (const auto& s : sessions_) {
        if (s.client_id != exclude_client_id && !s.drop_now && s.nickname == nick) {
            return true;
        }
    }
    return false;
}

void ChatServer::cleanup_dropped() {
    for (size_t i = sessions_.size(); i > 0; --i) {
        if (sessions_[i - 1].drop_now) {
            sessions_.erase(sessions_.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }
}

}
