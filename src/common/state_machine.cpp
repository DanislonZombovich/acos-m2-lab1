#include "common/state_machine.hpp"

namespace chat {

std::string to_string(ClientState state) {
    switch (state) {
        case ClientState::CreateRequest:
            return "CreateRequest";
        case ClientState::WaitResponse:
            return "WaitResponse";
        case ClientState::ReadResponse:
            return "ReadResponse";
        case ClientState::ErrorHandling:
            return "ErrorHandling";
    }
    return "Unknown";
}

std::string to_string(ServerState state) {
    switch (state) {
        case ServerState::WaitRequest:
            return "WaitRequest";
        case ServerState::ProcessRequest:
            return "ProcessRequest";
        case ServerState::SendResponse:
            return "SendResponse";
        case ServerState::ErrorHandling:
            return "ErrorHandling";
    }
    return "Unknown";
}

StateTracer::StateTracer(bool enabled, std::ostream& out) : enabled_(enabled), out_(&out) {}

void StateTracer::set_enabled(bool enabled) noexcept {
    enabled_ = enabled;
}

bool StateTracer::enabled() const noexcept {
    return enabled_;
}

void StateTracer::transition(ClientState& current, ClientState next, const std::string& reason) {
    if (enabled_ && out_) {
        *out_ << "[ClientState] " << to_string(current) << " -> " << to_string(next);
        if (!reason.empty()) {
            *out_ << " (" << reason << ")";
        }
        *out_ << '\n';
    }
    current = next;
}

void StateTracer::transition(ServerState& current, ServerState next, const std::string& reason) {
    if (enabled_ && out_) {
        *out_ << "[ServerState] " << to_string(current) << " -> " << to_string(next);
        if (!reason.empty()) {
            *out_ << " (" << reason << ")";
        }
        *out_ << '\n';
    }
    current = next;
}

}
