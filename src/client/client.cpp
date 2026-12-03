#include "client/client.hpp"

#include <cerrno>
#include <chrono>
#include <poll.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace chat {

namespace {

std::string trim_spaces(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) {
        ++a;
    }
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) {
        --b;
    }
    return s.substr(a, b - a);
}

bool parse_positive_limit(const std::string& s, size_t& out) {
    if (s.empty()) {
        return false;
    }
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    try {
        size_t idx = 0;
        unsigned long long val = std::stoull(s, &idx, 10);
        if (idx != s.size() || val == 0) {
            return false;
        }
        out = static_cast<size_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> split_commas(const std::string& s) {
    std::vector<std::string> items;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (!item.empty()) {
            items.push_back(item);
        }
    }
    return items;
}

void print_chat_help(std::ostream& out) {
    out << "Commands:\n"
        << "  /ping [text]     Send ping and wait for pong\n"
        << "  /nick <name>     Change nickname\n"
        << "  /history [n]     Fetch last n chat messages (or all)\n"
        << "  /users           List connected users\n"
        << "  /help            Show this help\n"
        << "  /quit            Disconnect and exit\n"
        << "  <message>        Send chat message\n";
}

}

ChatClient::ChatClient(ClientConfig config)
    : config_(std::move(config)),
      tracer_(config_.trace_states, std::clog) {
    ignore_sigpipe();
}

ChatClient::~ChatClient() {
    disconnect();
}

bool ChatClient::connect_to_server(std::string& error) {
    disconnect();
    state_ = ClientState::CreateRequest;
    sock_ = connect_tcp(config_.host, config_.port, config_.timeout_ms, error);
    if (!sock_.valid()) {
        tracer_.transition(state_, ClientState::ErrorHandling, error);
        tracer_.transition(state_, ClientState::CreateRequest, "connect failed");
        return false;
    }
    if (!config_.nickname.empty()) {
        std::string nick_err;
        if (!set_nickname(config_.nickname, nick_err)) {
            error = nick_err;
            disconnect();
            return false;
        }
    }
    return true;
}

void ChatClient::disconnect() {
    sock_.reset();
    recv_buffer_.clear();
    discarding_oversized_ = false;
}

bool ChatClient::is_connected() const noexcept {
    return sock_.valid();
}

ClientState ChatClient::state() const noexcept {
    return state_;
}

std::vector<ChatMessageInfo> ChatClient::take_pending_chats() {
    std::vector<ChatMessageInfo> result;
    result.swap(pending_chats_);
    return result;
}

void ChatClient::handle_error_state(const std::string& reason, bool fatal_disconnect) {
    tracer_.transition(state_, ClientState::ErrorHandling, reason);
    if (fatal_disconnect) {
        disconnect();
    }
    tracer_.transition(state_, ClientState::CreateRequest, "recovered from error");
}

bool ChatClient::wait_and_read_one(int timeout_ms, Response& out_resp, std::string& error) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

    while (true) {
        std::string line;
        bool too_large = false;
        if (extract_frame(recv_buffer_, line, kMaxFrameSize, too_large, discarding_oversized_)) {
            if (state_ != ClientState::ReadResponse) {
                tracer_.transition(state_, ClientState::ReadResponse, "frame extracted");
            }
            if (!parse_response(line, out_resp, error)) {
                return false;
            }
            return true;
        }
        if (too_large) {
            error = "server sent oversized frame";
            return false;
        }

        if (!sock_.valid()) {
            error = "not connected to server";
            return false;
        }

        auto now = std::chrono::steady_clock::now();
        long long remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        if (remaining <= 0) {
            error = "timed out waiting for server response";
            return false;
        }

        pollfd pfd{};
        pfd.fd = sock_.get();
        pfd.events = POLLIN;
        int prc = ::poll(&pfd, 1, static_cast<int>(remaining));
        if (prc < 0) {
            if (errno == EINTR) {
                continue;
            }
            error = format_errno("poll", errno);
            return false;
        }
        if (prc == 0) {
            error = "timed out waiting for server response";
            return false;
        }

        if ((pfd.revents & POLLNVAL) != 0) {
            error = "socket error while waiting response";
            return false;
        }

        if ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
            if (state_ == ClientState::WaitResponse) {
                tracer_.transition(state_, ClientState::ReadResponse, "socket readable");
            }
            char buf[2048];
            while (true) {
                ssize_t n = ::recv(sock_.get(), buf, sizeof(buf), 0);
                if (n > 0) {
                    recv_buffer_.append(buf, static_cast<size_t>(n));
                    if (recv_buffer_.find('\n') != std::string::npos || recv_buffer_.size() > kMaxFrameSize) {
                        break;
                    }
                    continue;
                }
                if (n == 0) {
                    if (recv_buffer_.find('\n') != std::string::npos) {
                        break;
                    }
                    error = "server closed connection";
                    return false;
                }
                if (errno == EINTR) {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    break;
                }
                error = format_errno("recv", errno);
                return false;
            }
            if (extract_frame(recv_buffer_, line, kMaxFrameSize, too_large, discarding_oversized_)) {
                if (!parse_response(line, out_resp, error)) {
                    return false;
                }
                return true;
            }
            if (too_large) {
                error = "server sent oversized frame";
                return false;
            }
            if ((pfd.revents & POLLERR) != 0) {
                error = "socket error while waiting response";
                return false;
            }
            if (state_ == ClientState::ReadResponse) {
                tracer_.transition(state_, ClientState::WaitResponse, "partial frame, waiting remainder");
            }
        }
    }
}

bool ChatClient::execute_request(const Request& req, std::vector<Response>& out_responses, std::string& error) {
    out_responses.clear();
    if (!sock_.valid()) {
        handle_error_state("not connected", false);
        error = "not connected to server";
        return false;
    }

    if (state_ != ClientState::CreateRequest) {
        state_ = ClientState::CreateRequest;
    }

    std::string wire = serialize_request(req);
    std::string send_err;
    if (!send_all(sock_.get(), wire, config_.timeout_ms, send_err)) {
        handle_error_state(send_err, true);
        error = send_err;
        return false;
    }

    tracer_.transition(state_, ClientState::WaitResponse, "request sent");

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(config_.timeout_ms);
    bool reading_history = false;
    size_t expected_history = 0;
    size_t received_history = 0;

    while (true) {
        auto now = std::chrono::steady_clock::now();
        long long remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        if (remaining <= 0) {
            handle_error_state("response timeout", false);
            error = "timed out waiting for server response";
            return false;
        }

        Response resp;
        std::string read_err;
        if (!wait_and_read_one(static_cast<int>(remaining), resp, read_err)) {
            bool fatal = !sock_.valid() || read_err == "server closed connection" || read_err.find("recv") != std::string::npos;
            handle_error_state(read_err, fatal);
            error = read_err;
            return false;
        }

        if (resp.type == ResponseType::Chat) {
            pending_chats_.push_back(ChatMessageInfo{resp.id, resp.timestamp, resp.sender, resp.text});
            tracer_.transition(state_, ClientState::WaitResponse, "buffered async chat push");
            continue;
        }

        if (resp.type == ResponseType::Error) {
            error = resp.code + ": " + resp.text;
            handle_error_state("server error: " + error, false);
            return false;
        }

        if (req.type == RequestType::History) {
            if (!reading_history) {
                if (resp.type != ResponseType::HistBegin) {
                    handle_error_state("unexpected response while expecting HIST_BEGIN", false);
                    error = "protocol mismatch: expected HIST_BEGIN";
                    return false;
                }
                reading_history = true;
                expected_history = resp.count;
                out_responses.push_back(resp);
                tracer_.transition(state_, ClientState::WaitResponse, "reading history entries");
                continue;
            }
            if (resp.type == ResponseType::HistItem) {
                ++received_history;
                out_responses.push_back(resp);
                tracer_.transition(state_, ClientState::WaitResponse, "received history item");
                continue;
            }
            if (resp.type == ResponseType::HistEnd) {
                if (received_history != expected_history) {
                    handle_error_state("history item count mismatch", false);
                    error = "history item count mismatch";
                    return false;
                }
                out_responses.push_back(resp);
                tracer_.transition(state_, ClientState::CreateRequest, "history complete");
                return true;
            }
            handle_error_state("unexpected response inside history stream", false);
            error = "protocol mismatch inside history stream";
            return false;
        }

        bool expected_match = false;
        switch (req.type) {
            case RequestType::Ping:
                expected_match = (resp.type == ResponseType::Pong);
                break;
            case RequestType::Nick:
            case RequestType::Msg:
                expected_match = (resp.type == ResponseType::Ok);
                break;
            case RequestType::Users:
                expected_match = (resp.type == ResponseType::UsersList);
                break;
            case RequestType::Quit:
                expected_match = (resp.type == ResponseType::Bye);
                break;
            case RequestType::History:
                expected_match = true;
                break;
        }
        if (!expected_match) {
            handle_error_state("unexpected response type", false);
            error = "protocol mismatch: unexpected response type";
            return false;
        }

        out_responses.push_back(resp);
        if (req.type == RequestType::Quit && resp.type == ResponseType::Bye) {
            disconnect();
        }
        tracer_.transition(state_, ClientState::CreateRequest, "response processed");
        return true;
    }
}

bool ChatClient::ping(const std::string& payload, std::string& out_reply, std::string& error) {
    Request req;
    req.type = RequestType::Ping;
    req.text = payload;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        return false;
    }
    if (resps.empty() || resps[0].type != ResponseType::Pong) {
        error = "protocol mismatch: expected PONG";
        return false;
    }
    out_reply = resps[0].text;
    return true;
}

bool ChatClient::set_nickname(const std::string& nick, std::string& error) {
    if (!is_valid_nickname(nick)) {
        handle_error_state("invalid local nickname", false);
        error = "invalid nickname (use 1..32 chars: A-Z, a-z, 0-9, _, -)";
        return false;
    }
    Request req;
    req.type = RequestType::Nick;
    req.arg = nick;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        return false;
    }
    if (resps.empty() || resps[0].type != ResponseType::Ok) {
        error = "protocol mismatch: expected OK";
        return false;
    }
    return true;
}

bool ChatClient::send_message(const std::string& text, uint64_t& out_id, std::string& error) {
    if (trim_spaces(text).empty() || text.size() > kMaxMessageLength ||
        escape_field(text).size() > kMaxEscapedMessageLength) {
        handle_error_state("invalid message text", false);
        error = "message must be non-empty and within frame limits";
        return false;
    }
    Request req;
    req.type = RequestType::Msg;
    req.text = text;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        return false;
    }
    if (resps.empty() || resps[0].type != ResponseType::Ok) {
        error = "protocol mismatch: expected OK";
        return false;
    }
    out_id = 0;
    const std::string& info = resps[0].text;
    size_t pos = info.find("id=");
    if (pos != std::string::npos) {
        try {
            out_id = std::stoull(info.substr(pos + 3));
        } catch (...) {
            out_id = 0;
        }
    }
    return true;
}

bool ChatClient::fetch_history(size_t limit, bool has_limit, std::vector<ChatMessageInfo>& out_items, std::string& error) {
    out_items.clear();
    Request req;
    req.type = RequestType::History;
    req.has_limit = has_limit;
    req.limit = limit;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        return false;
    }
    for (const auto& r : resps) {
        if (r.type == ResponseType::HistItem) {
            out_items.push_back(ChatMessageInfo{r.id, r.timestamp, r.sender, r.text});
        }
    }
    return true;
}

bool ChatClient::fetch_users(std::vector<std::string>& out_users, std::string& error) {
    out_users.clear();
    Request req;
    req.type = RequestType::Users;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        return false;
    }
    if (resps.empty() || resps[0].type != ResponseType::UsersList) {
        error = "protocol mismatch: expected USERS_LIST";
        return false;
    }
    out_users = split_commas(resps[0].text);
    return true;
}

bool ChatClient::quit(std::string& error) {
    Request req;
    req.type = RequestType::Quit;

    std::vector<Response> resps;
    if (!execute_request(req, resps, error)) {
        disconnect();
        return false;
    }
    disconnect();
    return true;
}

bool ChatClient::drain_buffered_frames(std::vector<ChatMessageInfo>& out_chats, std::string& error) {
    while (true) {
        std::string line;
        bool too_large = false;
        if (!extract_frame(recv_buffer_, line, kMaxFrameSize, too_large, discarding_oversized_)) {
            if (too_large) {
                error = "server sent oversized frame";
                return false;
            }
            break;
        }
        Response resp;
        if (!parse_response(line, resp, error)) {
            return false;
        }
        if (resp.type == ResponseType::Chat) {
            out_chats.push_back(ChatMessageInfo{resp.id, resp.timestamp, resp.sender, resp.text});
        } else if (resp.type == ResponseType::Error) {
            error = resp.code + ": " + resp.text;
            return false;
        }
    }
    return true;
}

bool ChatClient::poll_incoming(int timeout_ms, std::vector<ChatMessageInfo>& out_chats, std::string& error) {
    out_chats.clear();
    if (!pending_chats_.empty()) {
        out_chats.swap(pending_chats_);
    }

    if (!sock_.valid()) {
        error = "not connected";
        return false;
    }

    if (!drain_buffered_frames(out_chats, error)) {
        handle_error_state(error, true);
        return false;
    }

    pollfd pfd{};
    pfd.fd = sock_.get();
    pfd.events = POLLIN;
    int prc = ::poll(&pfd, 1, timeout_ms);
    if (prc < 0) {
        if (errno == EINTR) {
            return true;
        }
        error = format_errno("poll", errno);
        handle_error_state(error, true);
        return false;
    }
    if (prc == 0) {
        return true;
    }

    if ((pfd.revents & POLLNVAL) != 0) {
        error = "socket error";
        handle_error_state(error, true);
        return false;
    }

    if ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
        tracer_.transition(state_, ClientState::WaitResponse, "incoming event");
        tracer_.transition(state_, ClientState::ReadResponse, "reading incoming data");
        char buf[2048];
        bool eof = false;
        while (true) {
            ssize_t n = ::recv(sock_.get(), buf, sizeof(buf), 0);
            if (n > 0) {
                recv_buffer_.append(buf, static_cast<size_t>(n));
                if (!drain_buffered_frames(out_chats, error)) {
                    handle_error_state(error, true);
                    return false;
                }
                continue;
            }
            if (n == 0) {
                eof = true;
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            error = format_errno("recv", errno);
            handle_error_state(error, true);
            return false;
        }

        if (!drain_buffered_frames(out_chats, error)) {
            handle_error_state(error, true);
            return false;
        }

        if ((pfd.revents & POLLERR) != 0) {
            error = "socket error";
            handle_error_state(error, true);
            return false;
        }

        if (eof) {
            error = "server closed connection";
            handle_error_state(error, true);
            return false;
        }
        tracer_.transition(state_, ClientState::CreateRequest, "incoming data processed");
    }

    return true;
}

bool ChatClient::parse_user_input(const std::string& line, Request& out_req, bool& out_is_help, std::string& error) {
    out_is_help = false;
    std::string trimmed = trim_spaces(line);
    if (trimmed.empty()) {
        error = "empty input";
        return false;
    }

    if (trimmed[0] != '/') {
        if (trimmed.size() > kMaxMessageLength ||
            escape_field(trimmed).size() > kMaxEscapedMessageLength) {
            error = "message exceeds maximum frame length";
            return false;
        }
        out_req = Request{};
        out_req.type = RequestType::Msg;
        out_req.text = trimmed;
        return true;
    }

    size_t sp = trimmed.find(' ');
    std::string cmd = (sp == std::string::npos) ? trimmed : trimmed.substr(0, sp);
    std::string rest = (sp == std::string::npos) ? "" : trim_spaces(trimmed.substr(sp + 1));

    if (cmd == "/help") {
        out_is_help = true;
        return true;
    }
    if (cmd == "/ping") {
        if (rest.size() > kMaxPayloadLength ||
            escape_field(rest).size() > kMaxEscapedPayloadLength) {
            error = "ping payload exceeds maximum length";
            return false;
        }
        out_req = Request{};
        out_req.type = RequestType::Ping;
        out_req.text = rest;
        return true;
    }
    if (cmd == "/nick") {
        if (!is_valid_nickname(rest)) {
            error = "invalid nickname (use 1..32 chars: A-Z, a-z, 0-9, _, -)";
            return false;
        }
        out_req = Request{};
        out_req.type = RequestType::Nick;
        out_req.arg = rest;
        return true;
    }
    if (cmd == "/history") {
        out_req = Request{};
        out_req.type = RequestType::History;
        if (!rest.empty()) {
            size_t lim = 0;
            if (!parse_positive_limit(rest, lim)) {
                error = "history count must be a positive integer";
                return false;
            }
            out_req.has_limit = true;
            out_req.limit = lim;
        }
        return true;
    }
    if (cmd == "/users") {
        if (!rest.empty()) {
            error = "/users does not take arguments";
            return false;
        }
        out_req = Request{};
        out_req.type = RequestType::Users;
        return true;
    }
    if (cmd == "/quit" || cmd == "/exit") {
        out_req = Request{};
        out_req.type = RequestType::Quit;
        return true;
    }

    error = "unknown command: " + cmd + " (type /help)";
    return false;
}

bool ChatClient::handle_interactive_line(const std::string& line, std::ostream& out, std::ostream& err, bool& should_exit, int& exit_code) {
    should_exit = false;
    std::string trimmed = trim_spaces(line);
    if (trimmed.empty()) {
        return true;
    }

    Request req;
    bool is_help = false;
    std::string parse_err;
    if (!parse_user_input(trimmed, req, is_help, parse_err)) {
        handle_error_state(parse_err, false);
        err << "Error: " << parse_err << '\n';
        return true;
    }
    if (is_help) {
        print_chat_help(out);
        out.flush();
        return true;
    }

    std::vector<Response> resps;
    std::string exec_err;
    bool ok = execute_request(req, resps, exec_err);

    auto buffered = take_pending_chats();
    for (const auto& c : buffered) {
        out << "[" << c.timestamp << "] " << c.sender << ": " << c.text << '\n';
    }

    if (!ok) {
        err << "Error: " << exec_err << '\n';
        out.flush();
        if (!sock_.valid()) {
            should_exit = true;
            exit_code = 1;
            return false;
        }
        return true;
    }

    for (const auto& r : resps) {
        switch (r.type) {
            case ResponseType::Pong:
                if (r.text.empty()) {
                    out << "PONG\n";
                } else {
                    out << "PONG " << r.text << '\n';
                }
                break;
            case ResponseType::Ok:
                out << "OK " << r.text << '\n';
                break;
            case ResponseType::HistBegin:
                out << "--- History (" << r.count << " messages) ---\n";
                break;
            case ResponseType::HistItem:
                out << "#" << r.id << " [" << r.timestamp << "] " << r.sender << ": " << r.text << '\n';
                break;
            case ResponseType::HistEnd:
                out << "--- End of History ---\n";
                break;
            case ResponseType::UsersList:
                out << "Users: " << (r.text.empty() ? "(none)" : r.text) << '\n';
                break;
            case ResponseType::Bye:
                out << "Disconnected.\n";
                out.flush();
                should_exit = true;
                exit_code = 0;
                return false;
            case ResponseType::Chat:
            case ResponseType::Error:
                break;
        }
    }
    out.flush();
    return true;
}

int ChatClient::run_interactive(std::ostream& out, std::ostream& err) {
    if (!sock_.valid()) {
        err << "Not connected to server.\n";
        return 1;
    }

    out << "Connected to " << config_.host << ":" << config_.port << ". Type /help for commands.\n";
    out.flush();

    std::string stdin_buf;
    bool stdin_closed = false;

    while (sock_.valid() && !stdin_closed) {
        pollfd pfds[2]{};
        pfds[0].fd = sock_.get();
        pfds[0].events = POLLIN;
        pfds[1].fd = STDIN_FILENO;
        pfds[1].events = POLLIN;

        int prc = ::poll(pfds, 2, 100);
        if (prc < 0) {
            if (errno == EINTR) {
                continue;
            }
            err << format_errno("poll", errno) << '\n';
            return 1;
        }

        if (prc == 0) {
            continue;
        }

        if ((pfds[0].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0) {
            std::vector<ChatMessageInfo> incoming;
            std::string poll_err;
            if (!poll_incoming(0, incoming, poll_err)) {
                for (const auto& c : incoming) {
                    out << "[" << c.timestamp << "] " << c.sender << ": " << c.text << '\n';
                }
                err << "Connection closed: " << poll_err << '\n';
                return 1;
            }
            for (const auto& c : incoming) {
                out << "[" << c.timestamp << "] " << c.sender << ": " << c.text << '\n';
            }
            out.flush();
        }

        if ((pfds[1].revents & (POLLIN | POLLHUP)) != 0) {
            char buf[1024];
            ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
            if (n > 0) {
                stdin_buf.append(buf, static_cast<size_t>(n));
            } else if (n == 0) {
                stdin_closed = true;
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                err << format_errno("read(stdin)", errno) << '\n';
                break;
            }

            size_t nl = 0;
            while ((nl = stdin_buf.find('\n')) != std::string::npos) {
                std::string line = stdin_buf.substr(0, nl);
                stdin_buf.erase(0, nl + 1);
                bool should_exit = false;
                int exit_code = 0;
                if (!handle_interactive_line(line, out, err, should_exit, exit_code) && should_exit) {
                    return exit_code;
                }
            }

            if (stdin_closed && !stdin_buf.empty()) {
                std::string tail = stdin_buf;
                stdin_buf.clear();
                bool should_exit = false;
                int exit_code = 0;
                if (!handle_interactive_line(tail, out, err, should_exit, exit_code) && should_exit) {
                    return exit_code;
                }
            }
        }
    }

    if (sock_.valid()) {
        std::string qerr;
        quit(qerr);
    }
    return 0;
}

}
