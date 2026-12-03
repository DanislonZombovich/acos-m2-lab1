#include "client/client.hpp"
#include "common/protocol.hpp"
#include "common/socket_utils.hpp"
#include "server/server.hpp"

#include <arpa/inet.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

std::string temp_file(const std::string& tag) {
    return "/tmp/acos_m2_lab1_it_" + std::to_string(::getpid()) + "_" + tag + ".log";
}

class ScopedServer {
public:
    explicit ScopedServer(chat::ServerConfig cfg) : server_(std::move(cfg)) {
        std::string err;
        bool started = server_.start(err);
        assert(started && err.empty());
        thread_ = std::thread([this]() { server_.run(); });
    }

    ~ScopedServer() {
        server_.stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    uint16_t port() const {
        return server_.bound_port();
    }

    size_t client_count() const {
        return server_.client_count();
    }

private:
    chat::ChatServer server_;
    std::thread thread_;
};

std::string recv_line_blocking(int fd) {
    std::string acc;
    char ch = 0;
    while (true) {
        ssize_t n = ::recv(fd, &ch, 1, 0);
        if (n > 0) {
            if (ch == '\n') {
                return acc;
            }
            acc.push_back(ch);
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } else {
            return acc;
        }
    }
}

void test_ping_pong_and_chat_history() {
    chat::ServerConfig scfg;
    scfg.host = "127.0.0.1";
    scfg.port = 0;
    scfg.max_clients = 8;
    scfg.poll_timeout_ms = 10;
    ScopedServer srv(scfg);

    chat::ClientConfig c1_cfg;
    c1_cfg.host = "127.0.0.1";
    c1_cfg.port = srv.port();
    c1_cfg.nickname = "Daniil";
    c1_cfg.timeout_ms = 2000;

    chat::ChatClient c1(c1_cfg);
    std::string err;
    assert(c1.connect_to_server(err));
    assert(c1.state() == chat::ClientState::CreateRequest);

    std::string pong_reply;
    assert(c1.ping("", pong_reply, err));
    assert(pong_reply.empty());
    assert(c1.ping("healthcheck", pong_reply, err));
    assert(pong_reply == "healthcheck");
    assert(c1.state() == chat::ClientState::CreateRequest);

    chat::ClientConfig c2_cfg;
    c2_cfg.host = "127.0.0.1";
    c2_cfg.port = srv.port();
    c2_cfg.nickname = "Egor";
    c2_cfg.timeout_ms = 2000;

    chat::ChatClient c2(c2_cfg);
    assert(c2.connect_to_server(err));

    assert(!c2.set_nickname("Daniil", err));
    assert(err.find("NICK_IN_USE") != std::string::npos);
    assert(c2.state() == chat::ClientState::CreateRequest);

    uint64_t msg_id1 = 0;
    uint64_t msg_id2 = 0;
    assert(c1.send_message("Hello from Daniil", msg_id1, err));
    assert(msg_id1 == 1);
    assert(c1.send_message("Second message", msg_id2, err));
    assert(msg_id2 == 2);

    std::vector<chat::ChatMessageInfo> incoming;
    for (int attempt = 0; attempt < 20 && incoming.size() < 2; ++attempt) {
        std::vector<chat::ChatMessageInfo> batch;
        assert(c2.poll_incoming(20, batch, err));
        incoming.insert(incoming.end(), batch.begin(), batch.end());
    }
    assert(incoming.size() == 2);
    assert(incoming[0].sender == "Daniil");
    assert(incoming[0].text == "Hello from Daniil");
    assert(incoming[1].text == "Second message");

    uint64_t msg_id3 = 0;
    assert(c2.send_message("Reply from Egor", msg_id3, err));
    assert(msg_id3 == 3);

    chat::ClientConfig c3_cfg;
    c3_cfg.host = "127.0.0.1";
    c3_cfg.port = srv.port();
    c3_cfg.nickname = "Maxim";
    c3_cfg.timeout_ms = 2000;

    chat::ChatClient c3(c3_cfg);
    assert(c3.connect_to_server(err));

    std::vector<chat::ChatMessageInfo> hist_all;
    assert(c3.fetch_history(0, false, hist_all, err));
    assert(hist_all.size() == 3);
    assert(hist_all[0].sender == "Daniil" && hist_all[0].text == "Hello from Daniil");
    assert(hist_all[1].sender == "Daniil" && hist_all[1].text == "Second message");
    assert(hist_all[2].sender == "Egor" && hist_all[2].text == "Reply from Egor");

    std::vector<chat::ChatMessageInfo> hist_two;
    assert(c3.fetch_history(2, true, hist_two, err));
    assert(hist_two.size() == 2);
    assert(hist_two[0].id == 2);
    assert(hist_two[1].id == 3);

    std::vector<std::string> users;
    assert(c3.fetch_users(users, err));
    assert(users.size() == 3);

    assert(c1.quit(err));
    assert(c2.quit(err));
    assert(c3.quit(err));
}

void test_error_paths_and_partial_frames() {
    chat::ServerConfig scfg;
    scfg.host = "127.0.0.1";
    scfg.port = 0;
    scfg.max_clients = 2;
    scfg.poll_timeout_ms = 10;
    ScopedServer srv(scfg);

    std::string err;
    chat::SocketFd raw = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
    assert(raw.valid());

    assert(chat::send_all(raw.get(), "PI", 1000, err));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    assert(chat::send_all(raw.get(), "NG partial\n", 1000, err));
    std::string line = recv_line_blocking(raw.get());
    assert(line == "PONG partial");

    assert(chat::send_all(raw.get(), "BADCMD arg\n", 1000, err));
    line = recv_line_blocking(raw.get());
    assert(line.rfind("ERR BAD_REQUEST ", 0) == 0);

    assert(chat::send_all(raw.get(), "ping after_error\n", 1000, err));
    line = recv_line_blocking(raw.get());
    assert(line == "PONG after_error");

    std::string huge = "MSG " + std::string(chat::kMaxFrameSize + 100, 'z') + "\n";
    assert(chat::send_all(raw.get(), huge, 1000, err));
    line = recv_line_blocking(raw.get());
    assert(line.rfind("ERR FRAME_TOO_LARGE ", 0) == 0);

    chat::ClientConfig c_cfg;
    c_cfg.host = "127.0.0.1";
    c_cfg.port = srv.port();
    c_cfg.timeout_ms = 2000;
    chat::ChatClient c2(c_cfg);
    assert(c2.connect_to_server(err));

    chat::SocketFd overflow_sock = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
    assert(overflow_sock.valid());
    line = recv_line_blocking(overflow_sock.get());
    assert(line.rfind("ERR SERVER_FULL ", 0) == 0);
    overflow_sock.reset();

    raw.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    assert(srv.client_count() == 1);

    std::string reply;
    assert(c2.ping("still_alive", reply, err));
    assert(reply == "still_alive");
    assert(c2.quit(err));
}

void test_persistent_history_across_restart() {
    std::string hist_path = temp_file("restart");
    std::remove(hist_path.c_str());

    {
        chat::ServerConfig scfg;
        scfg.host = "127.0.0.1";
        scfg.port = 0;
        scfg.history_file = hist_path;
        scfg.poll_timeout_ms = 10;
        ScopedServer srv(scfg);

        chat::ClientConfig ccfg;
        ccfg.host = "127.0.0.1";
        ccfg.port = srv.port();
        ccfg.nickname = "Egor";
        chat::ChatClient client(ccfg);
        std::string err;
        assert(client.connect_to_server(err));
        uint64_t id = 0;
        assert(client.send_message("persisted msg", id, err));
        assert(id == 1);
        assert(client.quit(err));
    }

    {
        chat::ServerConfig scfg;
        scfg.host = "127.0.0.1";
        scfg.port = 0;
        scfg.history_file = hist_path;
        scfg.poll_timeout_ms = 10;
        ScopedServer srv(scfg);

        chat::ClientConfig ccfg;
        ccfg.host = "127.0.0.1";
        ccfg.port = srv.port();
        ccfg.nickname = "Maxim";
        chat::ChatClient client(ccfg);
        std::string err;
        assert(client.connect_to_server(err));
        std::vector<chat::ChatMessageInfo> hist;
        assert(client.fetch_history(0, false, hist, err));
        assert(hist.size() == 1);
        assert(hist[0].sender == "Egor");
        assert(hist[0].text == "persisted msg");
        assert(client.quit(err));
    }

    std::remove(hist_path.c_str());
}

void test_connection_refused() {
    {
        std::string err;
        chat::ClientConfig bad_cfg;
        bad_cfg.host = "999.999.999.999";
        bad_cfg.port = 8080;
        chat::ChatClient bad_client(bad_cfg);
        assert(!bad_client.connect_to_server(err));
        assert(!err.empty());
    }

    uint16_t unused_port = 0;
    {
        chat::ServerConfig scfg;
        scfg.host = "127.0.0.1";
        scfg.port = 0;
        chat::ChatServer tmp(scfg);
        std::string err;
        assert(tmp.start(err));
        unused_port = tmp.bound_port();
        tmp.stop();
    }

    std::string err;
    chat::ClientConfig ccfg;
    ccfg.host = "127.0.0.1";
    ccfg.port = unused_port;
    ccfg.timeout_ms = 500;
    chat::ChatClient client(ccfg);
    if (client.connect_to_server(err)) {
        std::string reply;
        assert(!client.ping("probe", reply, err));
        assert(!err.empty());
    } else {
        assert(!err.empty());
    }
}

void test_framing_half_close_and_large_history() {
    chat::ServerConfig scfg;
    scfg.host = "127.0.0.1";
    scfg.port = 0;
    scfg.max_clients = 4;
    scfg.max_history = 300;
    scfg.poll_timeout_ms = 10;
    ScopedServer srv(scfg);

    std::string err;

    {
        chat::SocketFd half = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
        assert(half.valid());
        assert(chat::send_all(half.get(), "PING", 1000, err));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    assert(srv.client_count() == 0);

    {
        chat::SocketFd split_raw = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
        assert(split_raw.valid());
        assert(chat::send_all(split_raw.get(), "MSG " + std::string(4200, 'a'), 1000, err));
        std::string line = recv_line_blocking(split_raw.get());
        assert(line.rfind("ERR FRAME_TOO_LARGE ", 0) == 0);

        assert(chat::send_all(split_raw.get(), "PING leaked_tail\nPING clean\n", 1000, err));
        line = recv_line_blocking(split_raw.get());
        assert(line == "PONG clean");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(40));

    {
        chat::SocketFd pipe_raw = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
        assert(pipe_raw.valid());
        std::string one_msg = "MSG " + std::string(1995, 'x') + "\n";
        std::string batch;
        for (int i = 0; i < 6; ++i) {
            batch += one_msg;
        }
        assert(chat::send_all(pipe_raw.get(), batch, 2000, err));
        for (int i = 0; i < 6; ++i) {
            std::string line = recv_line_blocking(pipe_raw.get());
            assert(line.rfind("OK sent id=", 0) == 0);
        }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(40));

    chat::ClientConfig ccfg;
    ccfg.host = "localhost";
    ccfg.port = srv.port();
    ccfg.nickname = "BurstUser";
    ccfg.timeout_ms = 2000;
    chat::ChatClient c(ccfg);
    assert(c.connect_to_server(err));

    for (int i = 0; i < 180; ++i) {
        uint64_t id = 0;
        assert(c.send_message("burst message number " + std::to_string(i) + " payload padding", id, err));
    }

    std::vector<chat::ChatMessageInfo> hist;
    assert(c.fetch_history(0, false, hist, err));
    assert(hist.size() == 186);

    {
        chat::SocketFd shut_raw = chat::connect_tcp("127.0.0.1", srv.port(), 2000, err);
        assert(shut_raw.valid());
        assert(chat::send_all(shut_raw.get(), "HISTORY 2\n", 1000, err));
        ::shutdown(shut_raw.get(), SHUT_WR);
        std::string b1 = recv_line_blocking(shut_raw.get());
        std::string b2 = recv_line_blocking(shut_raw.get());
        std::string b3 = recv_line_blocking(shut_raw.get());
        std::string b4 = recv_line_blocking(shut_raw.get());
        assert(b1 == "HIST_BEGIN 2");
        assert(b2.rfind("HIST_ITEM ", 0) == 0);
        assert(b3.rfind("HIST_ITEM ", 0) == 0);
        assert(b4 == "HIST_END");
    }

    assert(c.quit(err));
}

void test_stalled_server_timeout() {
    uint16_t stalled_port = 0;
    std::string listen_err;
    chat::SocketFd listener = chat::create_tcp_listener("127.0.0.1", 0, 4, stalled_port, listen_err);
    assert(listener.valid() && listen_err.empty());

    chat::ClientConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = stalled_port;
    cfg.timeout_ms = 150;
    chat::ChatClient client(cfg);

    std::string err;
    assert(client.connect_to_server(err));
    std::string reply;
    assert(!client.ping("probe", reply, err));
    assert(err.find("timed out") != std::string::npos);
    assert(client.state() == chat::ClientState::CreateRequest);
}

}

int main() {
    test_ping_pong_and_chat_history();
    test_error_paths_and_partial_frames();
    test_persistent_history_across_restart();
    test_connection_refused();
    test_framing_half_close_and_large_history();
    test_stalled_server_timeout();
    std::cout << "All integration tests passed.\n";
    return 0;
}
