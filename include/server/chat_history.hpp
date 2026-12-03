#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace chat {

struct ChatMessage {
    uint64_t id{0};
    std::string timestamp;
    std::string sender;
    std::string text;
};

class ChatHistory {
public:
    explicit ChatHistory(size_t max_entries = 1000, std::string storage_path = "");

    bool load(std::string& error);
    ChatMessage append(const std::string& sender, const std::string& text, std::string& error);

    std::vector<ChatMessage> recent(size_t limit) const;
    std::vector<ChatMessage> all() const;

    size_t size() const noexcept;
    bool empty() const noexcept;
    void clear();

    static std::string current_utc_timestamp();

private:
    size_t max_entries_{1000};
    std::string storage_path_;
    std::deque<ChatMessage> messages_;
    uint64_t next_id_{1};
};

}
