#include "server/chat_history.hpp"
#include "common/protocol.hpp"

#include <cerrno>
#include <ctime>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace chat {

ChatHistory::ChatHistory(size_t max_entries, std::string storage_path)
    : max_entries_(max_entries == 0 ? 1 : max_entries),
      storage_path_(std::move(storage_path)) {}

std::string ChatHistory::current_utc_timestamp() {
    std::time_t now = std::time(nullptr);
    std::tm utc_tm{};
    ::gmtime_r(&now, &utc_tm);
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &utc_tm);
    return std::string(buf);
}

bool ChatHistory::load(std::string& error) {
    if (storage_path_.empty()) {
        return true;
    }

    struct stat st{};
    if (::stat(storage_path_.c_str(), &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            error = "history path is a directory: " + storage_path_;
            return false;
        }
    } else if (errno != ENOENT) {
        error = "cannot access history file: " + storage_path_;
        return false;
    }

    errno = 0;
    std::ifstream in(storage_path_);
    if (!in.is_open()) {
        if (errno == 0 || errno == ENOENT) {
            return true;
        }
        error = "failed to open history file: " + storage_path_;
        return false;
    }

    messages_.clear();
    next_id_ = 1;

    std::string line;
    size_t line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        size_t p1 = line.find('|');
        size_t p2 = (p1 == std::string::npos) ? std::string::npos : line.find('|', p1 + 1);
        size_t p3 = (p2 == std::string::npos) ? std::string::npos : line.find('|', p2 + 1);
        if (p1 == std::string::npos || p2 == std::string::npos || p3 == std::string::npos) {
            error = "corrupt history line " + std::to_string(line_no);
            return false;
        }

        uint64_t id = 0;
        try {
            size_t idx = 0;
            std::string id_str = line.substr(0, p1);
            id = std::stoull(id_str, &idx, 10);
            if (idx != id_str.size() || id == 0) {
                error = "invalid history id on line " + std::to_string(line_no);
                return false;
            }
        } catch (...) {
            error = "invalid history id on line " + std::to_string(line_no);
            return false;
        }

        std::string ts = line.substr(p1 + 1, p2 - p1 - 1);
        std::string sender = line.substr(p2 + 1, p3 - p2 - 1);
        if (ts.empty() || ts.find(' ') != std::string::npos || !is_valid_nickname(sender)) {
            error = "invalid metadata on history line " + std::to_string(line_no);
            return false;
        }
        std::string escaped_text = line.substr(p3 + 1);
        std::string decoded_text;
        if (!unescape_field(escaped_text, decoded_text)) {
            error = "invalid escaped text on history line " + std::to_string(line_no);
            return false;
        }

        messages_.push_back(ChatMessage{id, ts, sender, decoded_text});
        if (messages_.size() > max_entries_) {
            messages_.pop_front();
        }
        if (id >= next_id_) {
            next_id_ = id + 1;
        }
    }

    return true;
}

ChatMessage ChatHistory::append(const std::string& sender, const std::string& text, std::string& error) {
    ChatMessage msg;
    msg.id = next_id_++;
    msg.timestamp = current_utc_timestamp();
    msg.sender = sender;
    msg.text = text;

    messages_.push_back(msg);
    if (messages_.size() > max_entries_) {
        messages_.pop_front();
    }

    if (!storage_path_.empty()) {
        std::ofstream out(storage_path_, std::ios::app);
        if (!out.is_open()) {
            error = "failed to open history file for writing: " + storage_path_;
        } else {
            out << msg.id << '|' << msg.timestamp << '|' << msg.sender << '|' << escape_field(msg.text) << '\n';
            out.flush();
            if (!out.good()) {
                error = "failed to write message to history file: " + storage_path_;
            }
        }
    }

    return msg;
}

std::vector<ChatMessage> ChatHistory::recent(size_t limit) const {
    if (limit == 0 || limit >= messages_.size()) {
        return all();
    }
    std::vector<ChatMessage> result;
    result.reserve(limit);
    size_t skip = messages_.size() - limit;
    for (size_t i = skip; i < messages_.size(); ++i) {
        result.push_back(messages_[i]);
    }
    return result;
}

std::vector<ChatMessage> ChatHistory::all() const {
    return std::vector<ChatMessage>(messages_.begin(), messages_.end());
}

size_t ChatHistory::size() const noexcept {
    return messages_.size();
}

bool ChatHistory::empty() const noexcept {
    return messages_.empty();
}

void ChatHistory::clear() {
    messages_.clear();
    next_id_ = 1;
}

}
