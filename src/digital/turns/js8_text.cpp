// The order in which the kinds of frames are tried is JS8Call's, taken from OpenX6X00's
// src/js8/frame_text.cpp.
#include "js8_text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <vector>

#include "js8core/protocol/varicode.hpp"

namespace ox::digital {
namespace {
namespace varicode = js8core::protocol::varicode;

std::string trimmed(const std::string& s) {
    const size_t begin = s.find_first_not_of(' ');
    return begin == std::string::npos ? "" : s.substr(begin);
}

std::string joined(const std::vector<std::string>& parts, const std::string& after_first) {
    std::string text;
    int words = 0;
    for (const std::string& part : parts) {
        const std::string word = trimmed(part);
        if (word.empty()) continue;
        if (words) text += words == 1 ? after_first : " ";
        text += word;
        ++words;
    }
    return text;
}

bool like_a_call(const std::string& word) {
    if (word.size() < 3 || word.size() > 12) return false;
    const auto letter = [](unsigned char c) { return std::isalnum(c) || c == '/'; };
    return std::all_of(word.begin(), word.end(), letter) &&
           std::any_of(word.begin(), word.end(), [](unsigned char c) { return std::isdigit(c); });
}

// "Q0ABC Q9XYZ HELLO" is "Q0ABC: Q9XYZ HELLO": the first of two callsigns is the sender.
std::string with_sender(const std::string& text, bool begins) {
    const size_t one = text.find(' ');
    if (!begins || one == std::string::npos || !like_a_call(text.substr(0, one))) return text;
    const size_t next = text.find_first_not_of(' ', one);
    if (next == std::string::npos) return text;
    const size_t two = text.find(' ', next);
    return like_a_call(text.substr(next, two - next)) ? text.substr(0, one) + ":" + text.substr(one) : text;
}

std::string heartbeat(const std::string& frame) {
    static const char* const calls[] = {"CQ CQ CQ", "CQ DX", "CQ QRP", "CQ CONTEST",
                                        "CQ FIELD", "CQ FD", "CQ CQ",  "CQ"};
    uint8_t kind = 0, which = 0;
    bool is_cq = false;
    const auto parts = varicode::unpack_heartbeat_message(frame, &kind, &is_cq, &which);
    if (parts.empty()) return {};
    std::string call = parts[0];
    if (parts.size() > 1 && !parts[1].empty()) call += (call.empty() ? "" : "/") + parts[1];
    std::string text = call + ": " + (is_cq ? "@ALLCALL " + std::string(calls[which % 8]) : "@HB HEARTBEAT");
    if (parts.size() > 2 && !parts[2].empty()) text += " " + parts[2];
    return text;
}

// A callsign with something before or behind a stroke doesn't fit in with the rest of a message. It's sent in
// a frame of its own with its grid square, and the next one says for whom the message is.
std::string compound(const std::string& frame, bool ends) {
    uint8_t kind = 0, more = 0;
    uint16_t number = 0;
    const auto parts = varicode::unpack_compound_message(frame, &kind, &number, &more);
    if (kind == 1 && !ends && !parts.empty()) return parts.front() + ":";
    return joined(parts, " ");
}

// Nothing that isn't an ordinary letter gets any further.
std::string plain(std::string text) {
    std::erase_if(text, [](char c) { return c < ' ' || c > '~'; });
    return text;
}
}  // namespace

std::string js8_text(const std::string& frame, int bits) {
    if (frame.size() != 12 || frame.find(' ') != std::string::npos) return {};
    const bool begins = bits & js8_first, ends = bits & js8_last;
    if (bits & js8_typed) return plain(with_sender(varicode::unpack_fast_data_message(frame), begins));
    if (const auto text = varicode::unpack_data_message(frame); !text.empty())
        return plain(with_sender(text, begins));
    std::string text = heartbeat(frame);
    if (text.empty()) text = compound(frame, ends);
    uint8_t kind = 0;
    if (text.empty()) text = joined(varicode::unpack_directed_message(frame, &kind), ": ");
    if (!text.empty() && !ends) text += ' ';
    return plain(text);
}
}  // namespace ox::digital
