#include "words.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ox {
std::string tr(std::string_view english, std::initializer_list<std::string> values) {
    std::string out;
    for (size_t i = 0; i < english.size(); ++i) {
        const size_t which = i + 2 < english.size() && english[i] == '{' && english[i + 2] == '}'
                                 ? size_t(english[i + 1] - '1')
                                 : values.size();
        if (which < values.size()) {
            out += values.begin()[which];
            i += 2;
        } else {
            out += english[i];
        }
    }
    return out;
}

std::string number(double value, int digits) {
    if (!std::isfinite(value)) return "";
    char text[64];
    snprintf(text, sizeof text, "%.*f", digits, value);
    // What rounds to nothing has no minus.
    return text[0] == '-' && std::string_view(text).find_first_not_of("-0.") == std::string_view::npos
               ? text + 1
               : text;
}

std::string thousands(int64_t value) {
    std::string out = std::to_string(value);
    for (auto at = std::ssize(out) - 3; at > (value < 0 ? 1 : 0); at -= 3) out.insert(size_t(at), ",");
    return out;
}

std::string distance(double km, bool in_miles) {
    if (!(km >= 0 && km < 1e6)) return "";  // nothing on Earth is that far away
    const double way = in_miles ? km / 1.609344 : km, step = way >= 1000 ? 10 : way >= 20 ? 5 : 1;
    const std::string number = thousands(std::llround(way / step) * int64_t(step));
    return tr(in_miles ? "{1} miles" : "{1} km", {number});
}

std::string clock_words(std::time_t time) {
    char text[16];
    const auto minute = (time % 86400 + 86400) % 86400 / 60;
    snprintf(text, sizeof text, "%02d:%02d", int(minute / 60), int(minute % 60));
    return text;
}

std::string date_words(std::time_t time, bool year) {
    static constexpr std::array months{"{1} Jan", "{1} Feb", "{1} Mar", "{1} Apr", "{1} May", "{1} Jun",
                                       "{1} Jul", "{1} Aug", "{1} Sep", "{1} Oct", "{1} Nov", "{1} Dec"};
    std::tm t{};
    gmtime_r(&time, &t);
    const std::string date = tr(months[size_t(t.tm_mon)], {std::to_string(t.tm_mday)});
    return year ? date + " " + std::to_string(t.tm_year + 1900) : date;
}

std::time_t local(std::time_t utc) {
    std::tm t{};
    localtime_r(&utc, &t);
    return utc + t.tm_gmtoff;
}

void live_in(const std::string& zone) {
    const char* now = std::getenv("TZ");
    if (zone.empty() || (now && zone == now)) return;
    setenv("TZ", zone.c_str(), 1);
    tzset();
}

std::string dial(double hz) {
    const auto whole = (unsigned long long)(std::llround(std::clamp(hz, 0., 1e12)));
    char text[48];
    snprintf(text, sizeof text, "%llu.%03llu.%03llu", whole / 1'000'000, whole / 1000 % 1000, whole % 1000);
    return text;
}

std::string mhz(double hz, int digits) {
    std::string out = number(hz / 1e6, 6);
    const size_t least = out.find('.') + 1 + size_t(digits);
    while (out.size() > least && out.back() == '0') out.pop_back();
    return out;
}

std::string span(double hz) {
    if (std::abs(hz) < 1000) return number(hz) + " Hz";
    std::string out = number(hz / 1000, 2);
    while (out.back() == '0') out.pop_back();
    if (out.back() == '.') out.pop_back();
    return out + " kHz";
}

std::string capitals(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; });
    return text;
}

std::string mode_words(const std::string& mode) {
    return capitals(mode);
}
}  // namespace ox
