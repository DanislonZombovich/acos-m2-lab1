#include "common/socket_utils.hpp"
#include "server/server.hpp"

#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;

void handle_signal(int) {
    g_stop_requested = 1;
}

void print_usage(const char* prog) {
    std::cout << "Usage: " << prog << " [options]\n"
              << "  --host <ip>            Bind IPv4 address (default: 0.0.0.0)\n"
              << "  --port <port>          TCP port, 0 for ephemeral (default: 8080)\n"
              << "  --history-file <path>  Optional persistent history file\n"
              << "  --max-history <n>      Max messages kept in memory (default: 1000)\n"
              << "  --max-clients <n>      Max concurrent clients (default: 64)\n"
              << "  --trace-states         Log server state transitions\n"
              << "  --help                 Show this help\n";
}

bool parse_positive_arg(const std::string& val, size_t& out) {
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
        unsigned long long parsed = std::stoull(val, &idx, 10);
        if (idx != val.size() || parsed == 0) {
            return false;
        }
        out = static_cast<size_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

}

int main(int argc, char* argv[]) {
    chat::ServerConfig config;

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
            if (i + 1 >= argc || !chat::parse_port(argv[i + 1], true, config.port)) {
                std::cerr << "invalid value for --port\n";
                return 1;
            }
            ++i;
        } else if (arg == "--history-file") {
            if (i + 1 >= argc) {
                std::cerr << "missing value for --history-file\n";
                return 1;
            }
            config.history_file = argv[++i];
        } else if (arg == "--max-history") {
            if (i + 1 >= argc || !parse_positive_arg(argv[i + 1], config.max_history)) {
                std::cerr << "invalid value for --max-history\n";
                return 1;
            }
            ++i;
        } else if (arg == "--max-clients") {
            if (i + 1 >= argc || !parse_positive_arg(argv[i + 1], config.max_clients)) {
                std::cerr << "invalid value for --max-clients\n";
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

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    chat::ChatServer server(config);
    std::string err;
    if (!server.start(err)) {
        std::cerr << "server startup failed: " << err << '\n';
        return 1;
    }

    std::cout << "LISTENING " << config.host << ":" << server.bound_port() << std::endl;

    while (server.is_running() && g_stop_requested == 0) {
        server.step(50);
    }

    server.stop();
    std::cout << "Server stopped cleanly." << std::endl;
    return 0;
}
