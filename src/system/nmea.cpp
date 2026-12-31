#include "nmea.hpp"

#include <cstdlib>
#include <utility>
#include <vector>

namespace ox::system {
namespace {
constexpr size_t longest = 200;  // the standard says 82, but some receivers say more

// The fields between the $ and the *, when the checksum after it is right.
std::vector<std::string> fields(const std::string& text) {
    const size_t start = text.rfind('$'), star = text.find('*', start == std::string::npos ? 0 : start);
    if (start == std::string::npos || star == std::string::npos || star + 3 > text.size()) return {};
    unsigned sum = 0;
    std::vector<std::string> out(1);
    for (size_t i = start + 1; i < star; ++i) {
        sum ^= static_cast<unsigned char>(text[i]);
        if (text[i] == ',')
            out.emplace_back();
        else
            out.back() += text[i];
    }
    char* end;
    const std::string said = text.substr(star + 1, 2);
    return std::strtoul(said.c_str(), &end, 16) == sum && *end == '\0' ? out : std::vector<std::string>();
}

// "5130.6000", "N": 51 degrees and 30.6 minutes.
std::optional<double> degrees(const std::string& number, const std::string& side, double most) {
    if (number.empty() || side.size() != 1) return {};
    const double value = std::atof(number.c_str());
    const double whole = double(int(value / 100));
    const double out = whole + (value - whole * 100) / 60;
    if (out < 0 || out > most) return {};
    return side == "S" || side == "W" ? -out : out;
}

std::optional<Position> position(const std::string* f) {
    const auto lat = degrees(f[0], f[1], 90), lon = degrees(f[2], f[3], 180);
    if (!lat || !lon) return {};
    return Position{*lat, *lon};
}

// "143005.00" and "311226".
std::optional<double> when(const std::string& clock, const std::string& date) {
    if (clock.size() < 6 || date.size() != 6) return {};
    const auto two = [](const std::string& s, size_t at) { return std::atoi(s.substr(at, 2).c_str()); };
    tm t{};
    t.tm_hour = two(clock, 0), t.tm_min = two(clock, 2);
    t.tm_mday = two(date, 0), t.tm_mon = two(date, 2) - 1, t.tm_year = 100 + two(date, 4);
    // Old receivers lose count of the weeks and say a date of twenty years ago.
    if (t.tm_year < 126 || t.tm_year > 179 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1) return {};
    return double(timegm(&t)) + std::atof(clock.c_str() + 4);
}
}  // namespace

bool Nmea::line(const std::string& text) {
    const auto f = fields(text);
    // The first two letters say whose satellites: GP, GL, GN and so on.
    if (f.empty() || f[0].size() != 5) return false;
    const std::string kind = f[0].substr(2);
    if (kind == "RMC" && f.size() >= 10) {
        const bool known = f[2] == "A";
        fix_.at = known ? position(&f[3]) : std::nullopt;
        // It goes on counting without satellites, but then nobody knows how well.
        fix_.time = known ? when(f[1], f[9]) : std::nullopt;
        new_time_ = fix_.time;
    } else if (kind == "GGA" && f.size() >= 8) {
        fix_.satellites = f[6] == "0" ? 0 : std::atoi(f[7].c_str());
    }
    return true;
}

bool Nmea::take(const std::string& bytes) {
    bool right = false;
    for (const char c : bytes) {
        if (c == '\n' || c == '\r') {
            right |= line(left_);
            left_.clear();
        } else if (left_.size() < longest) {
            left_ += c;
        }
    }
    return right;
}

std::optional<double> Nmea::new_time() {
    return std::exchange(new_time_, std::nullopt);
}
}  // namespace ox::system
