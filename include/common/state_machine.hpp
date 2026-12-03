#pragma once

#include <iostream>
#include <string>

namespace chat {

enum class ClientState {
    CreateRequest,
    WaitResponse,
    ReadResponse,
    ErrorHandling
};

enum class ServerState {
    WaitRequest,
    ProcessRequest,
    SendResponse,
    ErrorHandling
};

std::string to_string(ClientState state);
std::string to_string(ServerState state);

class StateTracer {
public:
    explicit StateTracer(bool enabled = false, std::ostream& out = std::clog);

    void set_enabled(bool enabled) noexcept;
    bool enabled() const noexcept;

    void transition(ClientState& current, ClientState next, const std::string& reason = "");
    void transition(ServerState& current, ServerState next, const std::string& reason = "");

private:
    bool enabled_{false};
    std::ostream* out_{&std::clog};
};

}
