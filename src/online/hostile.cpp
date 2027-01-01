#include "hostile.hpp"

#include <cmath>
#include <cstdio>
#include <ctime>

namespace ox::online {
namespace {
constexpr int deepest = 12;

// Looked at before it's read. The library can be asked at each step instead, but then it goes through the
// whole list again for every object in it.
bool too_deep(std::string_view body) {
    int depth = 0;
    bool in_text = false;
    for (size_t i = 0; i < body.size(); ++i) {
        const char c = body[i];
        if (in_text && c == '\\')
            ++i;
        else if (c == '"')
            in_text = !in_text;
        else if (in_text)
            continue;
        else if (c == '[' || c == '{')
            ++depth;
        else if (c == ']' || c == '}')
            --depth;
        if (depth > deepest) return true;
    }
    return false;
}

// The next letter, or 0 for a byte that isn't UTF-8.
char32_t next_letter(std::string_view& text) {
    const auto first = static_cast<unsigned char>(text[0]);
    const size_t size = first < 0x80       ? 1
                        : first >> 5 == 6  ? 2
                        : first >> 4 == 14 ? 3
                        : first >> 3 == 30 ? 4
                                           : 0;
    char32_t letter = size == 1 ? first : first & (0x7f >> size);
    bool whole = size > 0 && size <= text.size();
    for (size_t i = 1; whole && i < size; ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        whole = c >> 6 == 2;
        letter = letter << 6 | (c & 0x3f);
    }
    text.remove_prefix(whole ? size : 1);
    return whole ? letter : 0;
}

bool can_be_drawn(char32_t c) {
    return (c > ' ' && c <= '~') || (c > 0xa0 && c < 0x250 && c != 0xad) || (c >= 0x386 && c < 0x3d0) ||
           (c >= 0x400 && c < 0x500);
}

void put(std::string& to, char32_t c) {
    if (c < 0x80) {
        to += static_cast<char>(c);
    } else {
        to += static_cast<char>(0xc0 | c >> 6);
        to += static_cast<char>(0x80 | (c & 0x3f));
    }
}
}  // namespace

std::optional<json> read_json(std::string_view body) {
    if (too_deep(body)) return {};
    json read = json::parse(body, nullptr, false);
    return read.is_discarded() ? std::nullopt : std::optional(std::move(read));
}

std::string text_of(const json& from, const char* field, size_t most) {
    if (!from.is_object()) return "";
    const auto it = from.find(field);
    return it != from.end() && it->is_string() ? clean(it->get_ref<const std::string&>(), most) : "";
}

std::optional<double> number_of(const json& from, const char* field) {
    if (!from.is_object()) return {};
    const auto it = from.find(field);
    if (it == from.end() || !it->is_number()) return {};
    const double n = it->get<double>();
    return std::isfinite(n) ? std::optional(n) : std::nullopt;
}

bool is_true(const json& from, const char* field) {
    if (!from.is_object()) return false;
    const auto it = from.find(field);
    return it != from.end() && it->is_boolean() && it->get<bool>();
}

const json& list_of(const json& from, const char* field) {
    static const json none = json::array();
    if (!from.is_object()) return none;
    const auto it = from.find(field);
    return it != from.end() && it->is_array() ? *it : none;
}

std::string clean(std::string_view text, size_t most) {
    std::string out;
    bool gap = false;
    for (size_t letters = 0; !text.empty() && letters < most;) {
        const char32_t c = next_letter(text);
        if (!can_be_drawn(c)) {
            gap = true;
            continue;
        }
        if (gap && !out.empty()) {
            if (letters + 2 > most) break;
            out += ' ';
            ++letters;
        }
        gap = false;
        put(out, c);
        ++letters;
    }
    return out;
}

bool is_callsign(const std::string& call) {
    bool digit = false, letter = false;
    for (const char c : call) {
        const bool d = c >= '0' && c <= '9', l = c >= 'A' && c <= 'Z';
        if (!d && !l && c != '/') return false;
        digit |= d;
        letter |= l;
    }
    return digit && letter && call.size() >= 3 && call.size() <= 12;
}

std::optional<double> utc_of(const std::string& text) {
    std::tm t{};
    int read = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d%n", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour,
                    &t.tm_min, &t.tm_sec, &read) != 6 ||
        read != 19)
        return {};
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    const std::tm asked = t;
    const time_t utc = timegm(&t);
    // timegm makes the 2nd of March out of the 30th of February.
    if (t.tm_mon != asked.tm_mon || t.tm_mday != asked.tm_mday || t.tm_hour != asked.tm_hour ||
        t.tm_min != asked.tm_min)
        return {};
    return static_cast<double>(utc);
}
}  // namespace ox::online
