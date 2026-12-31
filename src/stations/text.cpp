#include "text.hpp"

namespace ox::stations {
namespace {
// What the letters from U+00C0 to U+017F are without their accents. A ? falls out, and a # is two letters.
constexpr char base[] =
    "aaaaaa#ceeeeiiiidnooooo?ouuuuy##aaaaaa#ceeeeiiiidnooooo?ouuuuy#y"
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiii##jjkk?llllllllllnnnnnnn??oooooo##rrrrrrssssssss"
    "ttttttuuuuuuuuuuuuwwyyyzzzzzzs";
static_assert(sizeof(base) == 0x180 - 0xC0 + 1);

const char* two_letters(unsigned c) {
    switch (c) {
        case 0xC6:
        case 0xE6:
            return "ae";
        case 0xDE:
        case 0xFE:
            return "th";
        case 0xDF:
            return "ss";
        case 0x132:
        case 0x133:
            return "ij";
        default:
            return "oe";
    }
}
}  // namespace

std::string plain(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : text[i];
        } else if (c >= 0xC3 && c <= 0xC5 && i + 1 < text.size()) {
            const unsigned letter = (c & 0x1Fu) << 6 | (static_cast<unsigned char>(text[++i]) & 0x3Fu);
            const char b = base[letter - 0xC0];
            if (b == '#')
                out += two_letters(letter);
            else if (b != '?')
                out += b;
        }
    }
    return out;
}

std::string letters_only(const std::string& text) {
    std::string out = plain(text);
    std::erase_if(out, [](char c) { return !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')); });
    return out;
}
}  // namespace ox::stations
