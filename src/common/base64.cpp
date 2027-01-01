#include "base64.hpp"

#include <array>
#include <cstdint>

namespace ox {
namespace {
constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::array<int8_t, 256> numbers() {
    std::array<int8_t, 256> all{};
    all.fill(-1);
    for (int i = 0; i < 64; ++i) all[static_cast<unsigned char>(letters[i])] = static_cast<int8_t>(i);
    return all;
}
}  // namespace

std::string base64(std::string_view bytes) {
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const size_t n = std::min<size_t>(3, bytes.size() - i);
        uint32_t three = 0;
        for (size_t k = 0; k < 3; ++k)
            three = three << 8 | (k < n ? static_cast<unsigned char>(bytes[i + k]) : 0);
        for (size_t k = 0; k < 4; ++k) out += k <= n ? letters[three >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}

std::optional<std::string> from_base64(std::string_view text) {
    static const std::array<int8_t, 256> number = numbers();
    std::string out;
    out.reserve(text.size() / 4 * 3);
    uint32_t bits = 0;
    size_t n = 0, ends = 0;
    for (const char c : text) {
        if (c == ' ' || c == '\r' || c == '\n') continue;
        const int value = number[static_cast<unsigned char>(c)];
        if (c == '=' ? ++ends > 2 : value < 0 || ends > 0) return {};
        bits = bits << 6 | static_cast<uint32_t>(c == '=' ? 0 : value);
        if (++n % 4) continue;
        for (const int shift : {16, 8, 0}) out += static_cast<char>(bits >> shift & 0xff);
    }
    if (n % 4) return {};
    out.resize(out.size() - ends);
    return out;
}
}  // namespace ox
