#include "client/client.hpp"
#include "common/socket_utils.hpp"

#include <iostream>
#include <string>

namespace {

void print_usage(const char* prog) {
    std::cout << "Usage: " << prog << " [options]\n"
              << "  --host <ip>            Server IPv4 address (default: 127.0.0.1)\n"
              << "  --port <port>          Server TCP port (default: 8080)\n"
              << "  --nick <name>          Initial nickname\n"
              << "  --timeout <ms>         Response timeout in ms (default: 5000)\n"
              << "  --ping                 Send one ping, print pong, and exit\n"
              << "  --ping-count <n>       Send n pings and exit\n"
              << "  --trace-states         Log client state transitions\n"
              << "  --help                 Show this help\n";
}

bool parse_positive_int(const std::string& val, int& out) {
    if (val.empty()) {
        return false;
    }
    for (char c : val) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    try {
        size_t idx = 0;
        int parsed = std::stoi(val, &idx, 10);
        if (idx != val.size() || parsed <= 0) {
            return false;
        }
        out = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

}

int main(int argc, char* argv[]) {
    chat::ClientConfig config;
    int ping_count = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--host") {
            if (i + 1 >= argc) {
                std::cerr << "missing value for --host\n";
                return 1;
            }
            config.host = argv[++i];
        } else if (arg == "--port") {
            if (i + 1 >= argc || !chat::parse_port(argv[i + 1], false, config.port)) {
                std::cerr << "invalid value for --port\n";
                return 1;
            }
            ++i;
        } else if (arg == "--nick") {
            if (i + 1 >= argc) {
                std::cerr << "missing value for --nick\n";
                return 1;
            }
            config.nickname = argv[++i];
        } else if (arg == "--timeout") {
            if (i + 1 >= argc || !parse_positive_int(argv[i + 1], config.timeout_ms)) {
                std::cerr << "invalid value for --timeout\n";
                return 1;
            }
            ++i;
        } else if (arg == "--ping") {
            ping_count = 1;
        } else if (arg == "--ping-count") {
            if (i + 1 >= argc || !parse_positive_int(argv[i + 1], ping_count)) {
                std::cerr << "invalid value for --ping-count\n";
                return 1;
            }
            ++i;
        } else if (arg == "--trace-states") {
            config.trace_states = true;
        } else {
            std::cerr << "unknown option: " << arg << '\n';
            print_usage(argv[0]);
            return 1;
        }
    }

    chat::ChatClient client(config);
    std::string err;
    if (!client.connect_to_server(err)) {
        std::cerr << "connection failed: " << err << '\n';
        return 1;
    }

    if (ping_count > 0) {
        for (int k = 1; k <= ping_count; ++k) {
            std::string reply;
            std::string payload = (ping_count == 1) ? "" : ("seq=" + std::to_string(k));
            if (!client.ping(payload, reply, err)) {
                std::cerr << "ping failed: " << err << '\n';
                return 1;
            }
            if (reply.empty()) {
                std::cout << "pong\n";
            } else {
                std::cout << "pong " << reply << '\n';
            }
        }
        std::string qerr;
        client.quit(qerr);
        return 0;
    }

    return client.run_interactive(std::cout, std::cerr);
}
