#pragma once

#include "common/protocol.hpp"
#include "common/socket_utils.hpp"
#include "common/state_machine.hpp"
#include "server/chat_history.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace chat {

struct ServerConfig {
    std::string host{"0.0.0.0"};
    uint16_t port{8080};
    size_t max_clients{64};
    size_t max_history{1000};
    std::string history_file;
    bool trace_states{false};
    int poll_timeout_ms{50};
};

struct ClientSession {
    SocketFd fd;
    uint64_t client_id{0};
    std::string nickname;
    std::string peer_addr;
    std::string recv_buffer;
    std::string send_buffer;
    ServerState state{ServerState::WaitRequest};
    bool discarding_oversized{false};
    bool eof_received{false};
    bool close_after_flush{false};
    bool drop_now{false};
};

class ChatServer {
public:
    explicit ChatServer(ServerConfig config);
    ~ChatServer();

    ChatServer(const ChatServer&) = delete;
    ChatServer& operator=(const ChatServer&) = delete;

    bool start(std::string& error);
    void run();
    void step(int timeout_ms);
    void stop();

    uint16_t bound_port() const noexcept;
    size_t client_count() const noexcept;
    bool is_running() const noexcept;

private:
    void accept_pending();
    void handle_client_read(size_t index);
    void handle_client_write(size_t index);
    void drain_session_frames(ClientSession& session);
    void process_line(ClientSession& session, const std::string& line);
    void handle_valid_request(ClientSession& session, const Request& req);
    void queue_response(ClientSession& session, const Response& resp);
    void broadcast_chat(const ChatMessage& msg, uint64_t exclude_client_id);
    bool try_flush(ClientSession& session);
    bool is_nickname_taken(const std::string& nick, uint64_t exclude_client_id) const;
    void cleanup_dropped();

    ServerConfig config_;
    SocketFd listener_;
    uint16_t bound_port_{0};
    uint64_t next_client_id_{1};
    std::vector<ClientSession> sessions_;
    ChatHistory history_;
    StateTracer tracer_;
    std::atomic<bool> running_{false};
};

}
