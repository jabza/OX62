#pragma once
// Letters of a text, each of which can be more than one byte long.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace ox {
inline bool begins_letter(char byte) {
    return (byte & 0xC0) != 0x80;
}
inline int letters_in(std::string_view text) {
    return int(std::count_if(text.begin(), text.end(), begins_letter));
}
// The byte where letter n begins, counted from 0, or the end of the text.
inline size_t place_of_letter(std::string_view text, int n) {
    for (size_t i = 0; i < text.size(); ++i)
        if (begins_letter(text[i]) && n-- == 0) return i;
    return text.size();
}
inline std::string to_text(char32_t letter) {
    const auto more = [letter](int shift) { return char(0x80 | ((letter >> shift) & 0x3F)); };
    if (letter < 0x80) return {char(letter)};
    if (letter < 0x800) return {char(0xC0 | (letter >> 6)), more(0)};
    if (letter < 0x10000) return {char(0xE0 | (letter >> 12)), more(6), more(0)};
    return {char(0xF0 | (letter >> 18)), more(12), more(6), more(0)};
}
// Takes the first letter off. What isn't right comes out byte by byte, and never more than was there.
inline char32_t take_letter(std::string& text) {
    const auto first = uint8_t(text[0]);
    const size_t size = first < 0xC0 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
    char32_t letter = size == 1 ? first : first & (0x7F >> size);
    size_t i = 1;
    for (; i < size && i < text.size() && !begins_letter(text[i]); ++i)
        letter = letter << 6 | char32_t(text[i] & 0x3F);
    text.erase(0, i);
    return letter;
}
}  // namespace ox
