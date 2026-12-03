#include "common/protocol.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

namespace chat {

namespace {

std::string to_upper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim_cr_and_spaces(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    return s;
}

std::string trim_both(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool split_first_token(const std::string& input, std::string& head, std::string& tail) {
    size_t start = 0;
    while (start < input.size() && input[start] == ' ') {
        ++start;
    }
    if (start >= input.size()) {
        return false;
    }
    size_t space = input.find(' ', start);
    if (space == std::string::npos) {
        head = input.substr(start);
        tail.clear();
        return true;
    }
    head = input.substr(start, space - start);
    tail = input.substr(space + 1);
    return true;
}

bool parse_positive_size(const std::string& s, size_t& out) {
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
        if (idx != s.size() || val == 0 || val > std::numeric_limits<size_t>::max()) {
            return false;
        }
        out = static_cast<size_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_nonnegative_size(const std::string& s, size_t& out) {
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
        if (idx != s.size() || val > std::numeric_limits<size_t>::max()) {
            return false;
        }
        out = static_cast<size_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_u64(const std::string& s, uint64_t& out) {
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
        if (idx != s.size()) {
            return false;
        }
        out = static_cast<uint64_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

}

std::string escape_field(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        switch (c) {
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

bool unescape_field(const std::string& input, std::string& output) {
    output.clear();
    output.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] != '\\') {
            output.push_back(input[i]);
            continue;
        }
        if (i + 1 >= input.size()) {
            return false;
        }
        char next = input[++i];
        switch (next) {
            case '\\':
                output.push_back('\\');
                break;
            case 'n':
                output.push_back('\n');
                break;
            case 'r':
                output.push_back('\r');
                break;
            case 't':
                output.push_back('\t');
                break;
            default:
                return false;
        }
    }
    return true;
}

bool is_valid_nickname(const std::string& nick) {
    if (nick.empty() || nick.size() > kMaxNickLength) {
        return false;
    }
    for (char c : nick) {
        bool ok = (c >= 'A' && c <= 'Z') ||
                  (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') ||
                  c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool parse_request(const std::string& raw_line, Request& out, std::string& error) {
    if (raw_line.find('\0') != std::string::npos) {
        error = "frame contains NUL byte";
        return false;
    }

    std::string line = trim_cr_and_spaces(raw_line);
    if (line.size() > kMaxFrameSize) {
        error = "frame exceeds maximum length";
        return false;
    }

    std::string cmd;
    std::string rest;
    if (!split_first_token(line, cmd, rest)) {
        error = "empty request";
        return false;
    }

    cmd = to_upper(cmd);

    if (cmd == "PING") {
        out = Request{};
        out.type = RequestType::Ping;
        if (!rest.empty()) {
            std::string decoded;
            if (!unescape_field(rest, decoded)) {
                error = "invalid escape sequence in PING payload";
                return false;
            }
            if (decoded.size() > kMaxPayloadLength || rest.size() > kMaxEscapedPayloadLength) {
                error = "PING payload too long";
                return false;
            }
            out.text = decoded;
        }
        return true;
    }

    if (cmd == "NICK") {
        std::string nick = trim_both(rest);
        if (!is_valid_nickname(nick)) {
            error = "invalid nickname (use 1..32 chars: A-Z, a-z, 0-9, _, -)";
            return false;
        }
        out = Request{};
        out.type = RequestType::Nick;
        out.arg = nick;
        return true;
    }

    if (cmd == "MSG") {
        if (rest.empty()) {
            error = "MSG requires non-empty text";
            return false;
        }
        std::string decoded;
        if (!unescape_field(rest, decoded)) {
            error = "invalid escape sequence in MSG text";
            return false;
        }
        if (trim_both(decoded).empty()) {
            error = "MSG text cannot be blank";
            return false;
        }
        if (decoded.size() > kMaxMessageLength || escape_field(decoded).size() > kMaxEscapedMessageLength) {
            error = "MSG text exceeds maximum length";
            return false;
        }
        out = Request{};
        out.type = RequestType::Msg;
        out.text = decoded;
        return true;
    }

    if (cmd == "HISTORY") {
        out = Request{};
        out.type = RequestType::History;
        std::string arg = trim_both(rest);
        if (!arg.empty()) {
            size_t lim = 0;
            if (!parse_positive_size(arg, lim)) {
                error = "HISTORY limit must be a positive integer";
                return false;
            }
            out.has_limit = true;
            out.limit = lim;
        }
        return true;
    }

    if (cmd == "USERS") {
        if (!trim_both(rest).empty()) {
            error = "USERS does not accept arguments";
            return false;
        }
        out = Request{};
        out.type = RequestType::Users;
        return true;
    }

    if (cmd == "QUIT") {
        if (!trim_both(rest).empty()) {
            error = "QUIT does not accept arguments";
            return false;
        }
        out = Request{};
        out.type = RequestType::Quit;
        return true;
    }

    error = "unknown command: " + cmd;
    return false;
}

std::string serialize_request(const Request& req) {
    switch (req.type) {
        case RequestType::Ping:
            if (req.text.empty()) {
                return "PING\n";
            }
            return "PING " + escape_field(req.text) + "\n";
        case RequestType::Nick:
            return "NICK " + req.arg + "\n";
        case RequestType::Msg:
            return "MSG " + escape_field(req.text) + "\n";
        case RequestType::History:
            if (req.has_limit) {
                return "HISTORY " + std::to_string(req.limit) + "\n";
            }
            return "HISTORY\n";
        case RequestType::Users:
            return "USERS\n";
        case RequestType::Quit:
            return "QUIT\n";
    }
    return "PING\n";
}

bool parse_response(const std::string& raw_line, Response& out, std::string& error) {
    if (raw_line.find('\0') != std::string::npos) {
        error = "response contains NUL byte";
        return false;
    }

    std::string line = trim_cr_and_spaces(raw_line);
    if (line.size() > kMaxFrameSize) {
        error = "response exceeds maximum length";
        return false;
    }

    std::string cmd;
    std::string rest;
    if (!split_first_token(line, cmd, rest)) {
        error = "empty response";
        return false;
    }

    cmd = to_upper(cmd);

    if (cmd == "PONG") {
        out = Response{};
        out.type = ResponseType::Pong;
        if (!rest.empty()) {
            if (!unescape_field(rest, out.text)) {
                error = "invalid escape in PONG";
                return false;
            }
        }
        return true;
    }

    if (cmd == "OK") {
        out = Response{};
        out.type = ResponseType::Ok;
        if (!rest.empty()) {
            if (!unescape_field(rest, out.text)) {
                error = "invalid escape in OK";
                return false;
            }
        }
        return true;
    }

    if (cmd == "CHAT" || cmd == "HIST_ITEM") {
        std::string id_str;
        std::string after_id;
        std::string ts;
        std::string after_ts;
        std::string sender;
        std::string escaped_text;
        if (!split_first_token(rest, id_str, after_id) ||
            !split_first_token(after_id, ts, after_ts) ||
            !split_first_token(after_ts, sender, escaped_text)) {
            error = "malformed chat/history item";
            return false;
        }
        uint64_t id_val = 0;
        if (!parse_u64(id_str, id_val)) {
            error = "invalid message id";
            return false;
        }
        std::string decoded_text;
        if (!unescape_field(escaped_text, decoded_text)) {
            error = "invalid escape in message text";
            return false;
        }
        out = Response{};
        out.type = (cmd == "CHAT") ? ResponseType::Chat : ResponseType::HistItem;
        out.id = id_val;
        out.timestamp = ts;
        out.sender = sender;
        out.text = decoded_text;
        return true;
    }

    if (cmd == "HIST_BEGIN") {
        size_t cnt = 0;
        if (!parse_nonnegative_size(trim_both(rest), cnt)) {
            error = "invalid HIST_BEGIN count";
            return false;
        }
        out = Response{};
        out.type = ResponseType::HistBegin;
        out.count = cnt;
        return true;
    }

    if (cmd == "HIST_END") {
        out = Response{};
        out.type = ResponseType::HistEnd;
        return true;
    }

    if (cmd == "USERS_LIST") {
        out = Response{};
        out.type = ResponseType::UsersList;
        out.text = trim_both(rest);
        return true;
    }

    if (cmd == "BYE") {
        out = Response{};
        out.type = ResponseType::Bye;
        return true;
    }

    if (cmd == "ERR") {
        std::string code;
        std::string escaped_msg;
        if (!split_first_token(rest, code, escaped_msg)) {
            error = "malformed ERR response";
            return false;
        }
        std::string decoded;
        if (!unescape_field(escaped_msg, decoded)) {
            error = "invalid escape in ERR response";
            return false;
        }
        out = Response{};
        out.type = ResponseType::Error;
        out.code = code;
        out.text = decoded;
        return true;
    }

    error = "unknown response command: " + cmd;
    return false;
}

std::string serialize_response(const Response& resp) {
    switch (resp.type) {
        case ResponseType::Pong:
            if (resp.text.empty()) {
                return "PONG\n";
            }
            return "PONG " + escape_field(resp.text) + "\n";
        case ResponseType::Ok:
            if (resp.text.empty()) {
                return "OK\n";
            }
            return "OK " + escape_field(resp.text) + "\n";
        case ResponseType::Chat:
            return "CHAT " + std::to_string(resp.id) + " " + resp.timestamp + " " +
                   resp.sender + " " + escape_field(resp.text) + "\n";
        case ResponseType::HistBegin:
            return "HIST_BEGIN " + std::to_string(resp.count) + "\n";
        case ResponseType::HistItem:
            return "HIST_ITEM " + std::to_string(resp.id) + " " + resp.timestamp + " " +
                   resp.sender + " " + escape_field(resp.text) + "\n";
        case ResponseType::HistEnd:
            return "HIST_END\n";
        case ResponseType::UsersList:
            if (resp.text.empty()) {
                return "USERS_LIST\n";
            }
            return "USERS_LIST " + resp.text + "\n";
        case ResponseType::Bye:
            return "BYE\n";
        case ResponseType::Error:
            return "ERR " + resp.code + " " + escape_field(resp.text) + "\n";
    }
    return "ERR INTERNAL unknown\n";
}

bool extract_frame(std::string& buffer, std::string& out_line, size_t max_frame_size, bool& frame_too_large) {
    bool discarding = false;
    return extract_frame(buffer, out_line, max_frame_size, frame_too_large, discarding);
}

bool extract_frame(std::string& buffer, std::string& out_line, size_t max_frame_size, bool& frame_too_large, bool& discarding_oversized) {
    frame_too_large = false;
    if (discarding_oversized) {
        size_t nl = buffer.find('\n');
        if (nl == std::string::npos) {
            buffer.clear();
            return false;
        }
        buffer.erase(0, nl + 1);
        discarding_oversized = false;
    }

    size_t nl = buffer.find('\n');
    if (nl == std::string::npos) {
        if (buffer.size() > max_frame_size) {
            frame_too_large = true;
            discarding_oversized = true;
            buffer.clear();
        }
        return false;
    }
    if (nl > max_frame_size) {
        buffer.erase(0, nl + 1);
        frame_too_large = true;
        return false;
    }
    out_line = buffer.substr(0, nl);
    buffer.erase(0, nl + 1);
    return true;
}

}
