#include "text.hpp"

#include <algorithm>

namespace ox {
size_t letters(const std::string& text) {
    return static_cast<size_t>(
        std::count_if(text.begin(), text.end(), [](char c) { return (c & 0xc0) != 0x80; }));
}

std::string plain_text(const json& value, const std::string& label, size_t longest) {
    if (!value.is_string()) throw Refused(label + " has to be text.");
    std::string text = value;
    const auto begin = text.find_first_not_of(' ');
    text = begin == std::string::npos ? "" : text.substr(begin, text.find_last_not_of(' ') - begin + 1);
    if (letters(text) > longest)
        throw Refused(label + " can have " + std::to_string(longest) + " letters at most.");
    if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; }))
        throw Refused(label + " has something in it that isn't text.");
    return text;
}
}  // namespace ox
