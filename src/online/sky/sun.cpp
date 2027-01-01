#include "sun.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../hostile.hpp"

namespace ox::online {
namespace {
constexpr double k_lasts_s = 3 * 3600;

// What can be, with room for a sun we haven't seen yet.
bool between(const std::optional<double>& n, double least, double most) {
    return n && *n >= least && *n <= most;
}

// "2026-06" as a number of months, 0 for anything else.
int month_of(const std::string& text) {
    int year = 0, month = 0, read = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d%n", &year, &month, &read) != 2 || read != 7) return 0;
    return year >= 2000 && year < 2200 && month >= 1 && month <= 12 ? year * 12 + month - 1 : 0;
}

// The newest row of a list whose rows have a time.
std::optional<Figure> newest(std::string_view body, const char* field, double least, double most) {
    const std::optional<json> rows = read_json(body);
    if (!rows || !rows->is_array()) return {};
    std::optional<Figure> found;
    for (const json& row : *rows) {
        const auto value = number_of(row, field);
        const auto time = utc_of(text_of(row, "time_tag", 30));
        if (!time || !between(value, least, most)) return {};
        if (!found || *time > found->time) found = Figure{*value, *time};
    }
    return found;
}
}  // namespace

double Sunspots::in(int year, int month) const {
    const int at = year * 12 + month - 1 - first, last = static_cast<int>(number.size()) - 1;
    return number[static_cast<size_t>(std::clamp(at, 0, last))];
}

const Sunspots& built_in_sunspots() {
    // NOAA's predicted-solar-cycle.json of December 2026, "predicted_ssn". Before a release, take the newest.
    static const Sunspots all{
        2026 * 12 + 5, {84.5, 82.0, 80.0, 80.7, 80.4, 80.6, 80.9, 81.4, 81.8, 81.6, 80.7, 79.1, 76.8, 74.2,
                        71.3, 68.4, 65.6, 62.9, 60.3, 57.8, 55.3, 53.1, 50.8, 48.6, 46.4, 44.3, 42.3, 40.2,
                        38.4, 36.5, 34.7, 32.9, 31.2, 29.7, 28.1, 26.6, 25.2, 23.8, 22.5, 21.2, 20.0, 18.8,
                        17.7, 16.6, 15.6, 14.7, 13.8, 12.9, 12.1, 11.3, 10.6, 9.9,  9.2,  8.6,  8.0}};
    return all;
}

std::optional<Sunspots> read_sunspots(std::string_view body) {
    constexpr size_t a_year = 12, most_months = 600;
    const std::optional<json> rows = read_json(body);
    if (!rows || !rows->is_array() || rows->size() < a_year || rows->size() > most_months) return {};
    Sunspots read;
    for (const json& row : *rows) {
        const int month = month_of(text_of(row, "time-tag", 7));
        const auto number = number_of(row, "predicted_ssn");
        if (!month || !between(number, 0, 400)) return {};
        if (read.number.empty()) read.first = month;
        if (month != read.first + static_cast<int>(read.number.size())) return {};
        read.number.push_back(*number);
    }
    return read;
}

std::optional<Figure> read_flux(std::string_view body) {
    return newest(body, "flux", 50, 1000);
}

std::optional<Figure> read_k(std::string_view body) {
    std::optional<Figure> k = newest(body, "Kp", 0, 9);
    if (k) k->time += k_lasts_s;
    return k;
}

double strength_of(const std::string& size) {
    double number = 0;
    int read = 0;
    if (size.size() < 2 || std::sscanf(size.c_str() + 1, "%8lf%n", &number, &read) != 1 || size[1] == '-' ||
        static_cast<size_t>(read) + 1 != size.size() || !std::isfinite(number))
        return 0;
    return size[0] == 'M' ? number : size[0] == 'X' ? number * 10 : 0;
}

std::optional<Flare> read_flare(std::string_view body) {
    const std::optional<json> rows = read_json(body);
    if (!rows || !rows->is_array() || rows->empty()) return {};
    const json& last = rows->front();
    const auto one = [&](const char* size, const char* time) {
        return Flare{text_of(last, size, 6), utc_of(text_of(last, time, 30)).value_or(0)};
    };
    const Flare now = one("current_class", "time_tag"), worst = one("max_class", "max_time");
    if (!now.time || now.size.empty()) return {};
    return worst.time && strength_of(worst.size) >= strength_of(now.size) ? worst : now;
}
}  // namespace ox::online
