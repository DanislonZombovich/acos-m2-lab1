#include "server/chat_history.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {

std::string temp_history_path(const std::string& suffix) {
    return "/tmp/acos_m2_lab1_hist_" + std::to_string(::getpid()) + "_" + suffix + ".log";
}

void test_in_memory_eviction_and_recent() {
    chat::ChatHistory history(3);
    assert(history.empty());

    std::string err;
    auto m1 = history.append("Daniil", "first", err);
    auto m2 = history.append("Egor", "second", err);
    auto m3 = history.append("Maxim", "third", err);
    auto m4 = history.append("Daniil", "fourth", err);
    assert(err.empty());

    assert(m1.id == 1);
    assert(m4.id == 4);
    assert(history.size() == 3);

    auto all = history.all();
    assert(all.size() == 3);
    assert(all[0].id == 2 && all[0].text == "second");
    assert(all[1].id == 3 && all[1].text == "third");
    assert(all[2].id == 4 && all[2].text == "fourth");

    auto last2 = history.recent(2);
    assert(last2.size() == 2);
    assert(last2[0].id == 3);
    assert(last2[1].id == 4);

    auto last_all = history.recent(0);
    assert(last_all.size() == 3);
}

void test_file_persistence() {
    std::string path = temp_history_path("persist");
    std::remove(path.c_str());

    {
        chat::ChatHistory h1(10, path);
        std::string err;
        assert(h1.load(err));
        h1.append("Egor", "line1\nline2\\slash", err);
        assert(err.empty());
        h1.append("Maxim", "hello", err);
        assert(err.empty());
    }

    {
        chat::ChatHistory h2(10, path);
        std::string err;
        assert(h2.load(err));
        assert(h2.size() == 2);
        auto msgs = h2.all();
        assert(msgs[0].id == 1 && msgs[0].sender == "Egor" && msgs[0].text == "line1\nline2\\slash");
        assert(msgs[1].id == 2 && msgs[1].sender == "Maxim" && msgs[1].text == "hello");

        auto m3 = h2.append("Daniil", "after reload", err);
        assert(err.empty());
        assert(m3.id == 3);
    }

    std::remove(path.c_str());
}

void test_corrupt_file_rejected() {
    std::string path = temp_history_path("corrupt");
    {
        std::ofstream out(path);
        out << "not_a_valid_history_record\n";
    }

    chat::ChatHistory h(10, path);
    std::string err;
    assert(!h.load(err));
    assert(!err.empty());

    std::remove(path.c_str());

    chat::ChatHistory dir_hist(10, "/tmp");
    err.clear();
    assert(!dir_hist.load(err));
    assert(!err.empty());

    std::string crlf_path = temp_history_path("crlf");
    {
        std::ofstream out(crlf_path, std::ios::binary);
        out << "1|2026-12-04T00:00:00Z|Daniil|hello\\nworld\r\n";
    }
    chat::ChatHistory h_crlf(10, crlf_path);
    err.clear();
    assert(h_crlf.load(err));
    assert(h_crlf.size() == 1);
    assert(h_crlf.all()[0].text == "hello\nworld");
    std::remove(crlf_path.c_str());

    std::string bad_sender_path = temp_history_path("badsender");
    {
        std::ofstream out(bad_sender_path);
        out << "1|2026-12-04T00:00:00Z|bad sender|hello\n";
    }
    chat::ChatHistory h_bad(10, bad_sender_path);
    err.clear();
    assert(!h_bad.load(err));
    std::remove(bad_sender_path.c_str());
}

}

int main() {
    test_in_memory_eviction_and_recent();
    test_file_persistence();
    test_corrupt_file_rejected();
    std::cout << "All history tests passed.\n";
    return 0;
}
