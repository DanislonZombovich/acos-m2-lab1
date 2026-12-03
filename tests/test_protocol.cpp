#include "common/protocol.hpp"
#include "common/socket_utils.hpp"
#include "common/state_machine.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {

void test_escaping() {
    std::string original = "hello\nworld\r\t\\end";
    std::string esc = chat::escape_field(original);
    assert(esc == "hello\\nworld\\r\\t\\\\end");

    std::string decoded;
    assert(chat::unescape_field(esc, decoded));
    assert(decoded == original);

    assert(!chat::unescape_field("bad\\", decoded));
    assert(!chat::unescape_field("bad\\x", decoded));
}

void test_nickname_validation() {
    assert(chat::is_valid_nickname("Danislon_1"));
    assert(chat::is_valid_nickname("egor-glazov"));
    assert(chat::is_valid_nickname("A"));
    assert(!chat::is_valid_nickname(""));
    assert(!chat::is_valid_nickname("bad nick"));
    assert(!chat::is_valid_nickname("bad@nick"));
    assert(!chat::is_valid_nickname(std::string(33, 'x')));
}

void test_request_roundtrip_and_errors() {
    chat::Request req;
    std::string err;

    assert(chat::parse_request("ping", req, err));
    assert(req.type == chat::RequestType::Ping);
    assert(req.text.empty());
    assert(chat::serialize_request(req) == "PING\n");

    assert(chat::parse_request("PING hello\\nworld\r", req, err));
    assert(req.type == chat::RequestType::Ping);
    assert(req.text == "hello\nworld");

    assert(chat::parse_request("NICK Max_Zhulin", req, err));
    assert(req.type == chat::RequestType::Nick);
    assert(req.arg == "Max_Zhulin");
    assert(chat::serialize_request(req) == "NICK Max_Zhulin\n");

    assert(chat::parse_request("MSG line1\\nline2", req, err));
    assert(req.type == chat::RequestType::Msg);
    assert(req.text == "line1\nline2");

    assert(chat::parse_request("history 15", req, err));
    assert(req.type == chat::RequestType::History);
    assert(req.has_limit);
    assert(req.limit == 15);
    assert(chat::serialize_request(req) == "HISTORY 15\n");

    assert(chat::parse_request("HISTORY", req, err));
    assert(req.type == chat::RequestType::History);
    assert(!req.has_limit);

    assert(chat::parse_request("USERS", req, err));
    assert(req.type == chat::RequestType::Users);

    assert(chat::parse_request("QUIT", req, err));
    assert(req.type == chat::RequestType::Quit);

    assert(!chat::parse_request("", req, err));
    assert(!chat::parse_request("   ", req, err));
    assert(!chat::parse_request(std::string("PING a\0b", 8), req, err));
    assert(!chat::parse_request("UNKNOWN cmd", req, err));
    assert(!chat::parse_request("NICK bad nick", req, err));
    assert(!chat::parse_request("MSG   ", req, err));
    assert(!chat::parse_request("HISTORY 0", req, err));
    assert(!chat::parse_request("HISTORY -5", req, err));
    assert(!chat::parse_request("HISTORY abc", req, err));
    assert(!chat::parse_request("USERS extra", req, err));
    assert(!chat::parse_request("QUIT extra", req, err));
    assert(!chat::parse_request("MSG " + std::string(chat::kMaxFrameSize + 10, 'a'), req, err));
    std::string many_escapes;
    for (int i = 0; i < 2040; ++i) {
        many_escapes += "\\n";
    }
    assert(!chat::parse_request("MSG " + many_escapes, req, err));
}

void test_response_roundtrip() {
    chat::Response resp;
    std::string err;

    chat::Response pong;
    pong.type = chat::ResponseType::Pong;
    pong.text = "seq=1";
    std::string wire = chat::serialize_response(pong);
    assert(wire == "PONG seq=1\n");
    assert(chat::parse_response(wire, resp, err));
    assert(resp.type == chat::ResponseType::Pong);
    assert(resp.text == "seq=1");

    chat::Response item;
    item.type = chat::ResponseType::HistItem;
    item.id = 42;
    item.timestamp = "2026-12-04T00:00:00Z";
    item.sender = "Alice";
    item.text = "hi\nthere";
    wire = chat::serialize_response(item);
    assert(chat::parse_response(wire, resp, err));
    assert(resp.type == chat::ResponseType::HistItem);
    assert(resp.id == 42);
    assert(resp.timestamp == "2026-12-04T00:00:00Z");
    assert(resp.sender == "Alice");
    assert(resp.text == "hi\nthere");

    chat::Response err_resp;
    err_resp.type = chat::ResponseType::Error;
    err_resp.code = "BAD_REQUEST";
    err_resp.text = "invalid command";
    wire = chat::serialize_response(err_resp);
    assert(chat::parse_response(wire, resp, err));
    assert(resp.type == chat::ResponseType::Error);
    assert(resp.code == "BAD_REQUEST");
    assert(resp.text == "invalid command");
}

void test_extract_frame_and_ports() {
    std::string buf = "PING\nMSG hel";
    std::string line;
    bool too_large = false;
    assert(chat::extract_frame(buf, line, chat::kMaxFrameSize, too_large));
    assert(!too_large);
    assert(line == "PING");
    assert(!chat::extract_frame(buf, line, chat::kMaxFrameSize, too_large));
    assert(!too_large);
    buf += "lo\n";
    assert(chat::extract_frame(buf, line, chat::kMaxFrameSize, too_large));
    assert(line == "MSG hello");
    assert(buf.empty());

    std::string huge(5000, 'a');
    assert(!chat::extract_frame(huge, line, chat::kMaxFrameSize, too_large));
    assert(too_large);
    assert(huge.empty());

    std::string split_buf = std::string(4200, 'x');
    bool discarding = false;
    assert(!chat::extract_frame(split_buf, line, chat::kMaxFrameSize, too_large, discarding));
    assert(too_large);
    assert(discarding);
    assert(split_buf.empty());

    split_buf = "more_oversized_tail";
    assert(!chat::extract_frame(split_buf, line, chat::kMaxFrameSize, too_large, discarding));
    assert(!too_large);
    assert(discarding);

    split_buf = "end_of_oversized\nPING clean\n";
    assert(chat::extract_frame(split_buf, line, chat::kMaxFrameSize, too_large, discarding));
    assert(!too_large);
    assert(!discarding);
    assert(line == "PING clean");
    assert(split_buf.empty());

    uint16_t port = 0;
    assert(chat::parse_port("8080", false, port) && port == 8080);
    assert(!chat::parse_port("0", false, port));
    assert(chat::parse_port("0", true, port) && port == 0);
    assert(chat::parse_port("65535", false, port) && port == 65535);
    assert(!chat::parse_port("65536", false, port));
    assert(!chat::parse_port("-1", false, port));
    assert(!chat::parse_port("abc", false, port));

    assert(chat::to_string(chat::ClientState::CreateRequest) == "CreateRequest");
    assert(chat::to_string(chat::ServerState::WaitRequest) == "WaitRequest");
}

}

int main() {
    test_escaping();
    test_nickname_validation();
    test_request_roundtrip_and_errors();
    test_response_roundtrip();
    test_extract_frame_and_ports();
    std::cout << "All protocol tests passed.\n";
    return 0;
}
