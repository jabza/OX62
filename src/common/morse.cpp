#include "morse.hpp"

#include <algorithm>
#include <array>

namespace ox {
namespace {
// From OpenX6X00's src/cw_decoder/morse_code.c. "CH" comes after the letters, so that a typed CH goes out as
// C and H; it is only there for reading.
constexpr std::array signs = std::to_array<MorseSign>({
    {".-", "A"},         {"-...", "B"},        {"-.-.", "C"},          {"-..", "D"},
    {".", "E"},          {"..-.", "F"},        {"--.", "G"},           {"....", "H"},
    {"..", "I"},         {".---", "J"},        {"-.-", "K"},           {".-..", "L"},
    {"--", "M"},         {"-.", "N"},          {"---", "O"},           {".--.", "P"},
    {"--.-", "Q"},       {".-.", "R"},         {"...", "S"},           {"-", "T"},
    {"..-", "U"},        {"...-", "V"},        {".--", "W"},           {"-..-", "X"},
    {"-.--", "Y"},       {"--..", "Z"},        {".--.-", "Å"},         {".-.-", "Ä"},
    {"---.", "Ö"},       {"..--", "Ü"},        {"..-..", "É"},         {"--.--", "Ñ"},
    {"----", "CH"},      {".----", "1"},       {"..---", "2"},         {"...--", "3"},
    {"....-", "4"},      {".....", "5"},       {"-....", "6"},         {"--...", "7"},
    {"---..", "8"},      {"----.", "9"},       {"-----", "0"},         {"-.-.--", "!"},
    {"..--.", "!"},      {".-..-.", "\""},     {"...-..-", "$"},       {".----.", "'"},
    {"--..--", ","},     {"-....-", "-"},      {".-.-.-", "."},        {"-..-.", "/"},
    {"---...", ":"},     {"-.-.-.", ";"},      {"-...-", "="},         {"..--..", "?"},
    {".--.-.", "@"},     {"..--.-", "_"},      {".-.-.", "<AR>"},      {".-...", "<AS>"},
    {"-...-.-", "<BK>"}, {"-.-..-..", "<CL>"}, {"-.-.-", "<CT>"},      {"-.--.", "<KN>"},
    {"...-.-", "<SK>"},  {"...-.", "<SN>"},    {"...---...", "<SOS>"}, {"-.-.--.-", "<CQ>"},
    {"......", "<ERR>"}, {".......", "<ERR>"}, {"........", "<ERR>"},
});

// The byte at i in capitals: ASCII's, and those of the letters above, whose second byte is 0x20 lower.
char upper(std::string_view s, size_t i) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - 0x20);
    if (i > 0 && s[i - 1] == '\xc3' && c >= 0xa0 && c <= 0xbe && c != 0xb7)
        return static_cast<char>(c - 0x20);
    return static_cast<char>(c);
}
}  // namespace

std::span<const MorseSign> morse_signs() {
    return signs;
}

const MorseSign* morse_at(std::string_view text) {
    for (const MorseSign& s : signs) {
        const std::string_view sign = s.text;
        if (sign.size() > text.size()) continue;
        size_t i = 0;
        while (i < sign.size() && upper(text, i) == sign[i]) ++i;
        if (i == sign.size()) return &s;
    }
    return nullptr;
}

std::vector<MorseStep> morse_steps(const std::string& text, double wpm, double dash) {
    using std::chrono::microseconds;
    const auto dots = [dot = 1'200'000 / wpm](double n) {
        return microseconds(static_cast<int64_t>(dot * n));
    };
    std::vector<MorseStep> steps;
    for (size_t at = 0; at < text.size();) {
        const MorseSign* sign = morse_at(std::string_view(text).substr(at));
        if (!sign) {
            // A space, or something Morse doesn't have.
            if (text[at] == ' ' && !steps.empty()) steps.back().up = dots(7);
            ++at;
            continue;
        }
        at += std::string_view(sign->text).size();
        for (const char* c = sign->code; *c; ++c)
            steps.push_back({dots(*c == '-' ? dash : 1), dots(c[1] ? 1 : dash), at});
    }
    return steps;
}
}  // namespace ox
