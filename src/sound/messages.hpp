#pragma once
// The five messages of MSG: what they are called, what they say in Morse, and the recordings of your voice.
// Kept in /data/ox62/messages, and the Morse app uses the same five.
#include <array>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace ox {
using json = nlohmann::json;

struct Message {
    std::string name;
    std::string text;
    bool repeat = false;
    int wait_s = 10;
    int64_t recorded = 0;  // when the voice was, 0 when there is none
    double seconds = 0;    // how long it is
};

// What {MY}, {TO}, {RST} and {NAME} stand for.
struct Names {
    std::string my, his, name;
};

class Messages {
public:
    static constexpr int voice_rate = 24000;

    Messages();
    const Message& at(int n) const;  // 1 to 5. Refused for any other
    // Any of name, text, repeat and wait_s. All of them are changed, or none.
    void change(int n, const json& what);
    void keep_voice(int n, const std::vector<float>& samples);
    void forget_voice(int n);
    std::vector<float> voice(int n) const;
    json list() const;

    // The text as it goes out. Refused with what is missing.
    static std::string fill_in(const std::string& text, const Names& names);

private:
    void save() const;
    std::array<Message, 5> all_;
};
}  // namespace ox
