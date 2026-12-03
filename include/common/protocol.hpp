#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace chat {

constexpr size_t kMaxFrameSize = 4096;
constexpr size_t kMaxMessageLength = 2048;
constexpr size_t kMaxEscapedMessageLength = 3968;
constexpr size_t kMaxNickLength = 32;
constexpr size_t kMaxPayloadLength = 1024;
constexpr size_t kMaxEscapedPayloadLength = 2048;

enum class RequestType {
    Ping,
    Nick,
    Msg,
    History,
    Users,
    Quit
};

struct Request {
    RequestType type{RequestType::Ping};
    std::string arg;
    std::string text;
    size_t limit{0};
    bool has_limit{false};
};

enum class ResponseType {
    Pong,
    Ok,
    Chat,
    HistBegin,
    HistItem,
    HistEnd,
    UsersList,
    Bye,
    Error
};

struct Response {
    ResponseType type{ResponseType::Ok};
    uint64_t id{0};
    std::string timestamp;
    std::string sender;
    std::string code;
    std::string text;
    size_t count{0};
};

std::string escape_field(const std::string& input);
bool unescape_field(const std::string& input, std::string& output);
bool is_valid_nickname(const std::string& nick);

bool parse_request(const std::string& raw_line, Request& out, std::string& error);
std::string serialize_request(const Request& req);

bool parse_response(const std::string& raw_line, Response& out, std::string& error);
std::string serialize_response(const Response& resp);

bool extract_frame(std::string& buffer, std::string& out_line, size_t max_frame_size, bool& frame_too_large);
bool extract_frame(std::string& buffer, std::string& out_line, size_t max_frame_size, bool& frame_too_large, bool& discarding_oversized);

}
