#pragma once

#include "common/protocol.hpp"
#include "common/socket_utils.hpp"
#include "common/state_machine.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace chat {

struct ClientConfig {
    std::string host{"127.0.0.1"};
    uint16_t port{8080};
    std::string nickname;
    int timeout_ms{5000};
    bool trace_states{false};
};

struct ChatMessageInfo {
    uint64_t id{0};
    std::string timestamp;
    std::string sender;
    std::string text;
};

class ChatClient {
public:
    explicit ChatClient(ClientConfig config);
    ~ChatClient();

    ChatClient(const ChatClient&) = delete;
    ChatClient& operator=(const ChatClient&) = delete;

    bool connect_to_server(std::string& error);
    void disconnect();
    bool is_connected() const noexcept;
    ClientState state() const noexcept;

    bool ping(const std::string& payload, std::string& out_reply, std::string& error);
    bool set_nickname(const std::string& nick, std::string& error);
    bool send_message(const std::string& text, uint64_t& out_id, std::string& error);
    bool fetch_history(size_t limit, bool has_limit, std::vector<ChatMessageInfo>& out_items, std::string& error);
    bool fetch_users(std::vector<std::string>& out_users, std::string& error);
    bool poll_incoming(int timeout_ms, std::vector<ChatMessageInfo>& out_chats, std::string& error);
    bool quit(std::string& error);

    std::vector<ChatMessageInfo> take_pending_chats();

    static bool parse_user_input(const std::string& line, Request& out_req, bool& out_is_help, std::string& error);
    int run_interactive(std::ostream& out, std::ostream& err);

private:
    bool execute_request(const Request& req, std::vector<Response>& out_responses, std::string& error);
    bool wait_and_read_one(int timeout_ms, Response& out_resp, std::string& error);
    bool drain_buffered_frames(std::vector<ChatMessageInfo>& out_chats, std::string& error);
    void handle_error_state(const std::string& reason, bool fatal_disconnect);
    bool handle_interactive_line(const std::string& line, std::ostream& out, std::ostream& err, bool& should_exit, int& exit_code);

    ClientConfig config_;
    SocketFd sock_;
    std::string recv_buffer_;
    bool discarding_oversized_{false};
    ClientState state_{ClientState::CreateRequest};
    StateTracer tracer_;
    std::vector<ChatMessageInfo> pending_chats_;
};

}
