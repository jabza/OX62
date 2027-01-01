// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00, under the LGPL 2.1 or later: see forecast.hpp.
#include "forecast.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>

#include "../hostile.hpp"

namespace ox::online::weather {
namespace {
constexpr size_t most_days = 6;
// "Clear sky" to "Thunderstorm with heavy hail", as the World Meteorological Organization counts them.
const std::set<int> codes{0,  1,  2,  3,  45, 48, 51, 53, 55, 56, 57, 61, 63, 65,
                          66, 67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 99};

struct Figure {
    const char *ours, *theirs;
    double least, most, divided_by = 1;
};
constexpr Figure now_figures[] = {{"temp_c", "temperature_2m", -90, 60},
                                  {"feels_c", "apparent_temperature", -120, 80},
                                  {"humidity", "relative_humidity_2m", 0, 100},
                                  {"cloud", "cloud_cover", 0, 100},
                                  {"rain_mm", "precipitation", 0, 2000},
                                  {"pressure_hpa", "pressure_msl", 850, 1100},
                                  {"wind_kmh", "wind_speed_10m", 0, 500},
                                  {"gust_kmh", "wind_gusts_10m", 0, 500},
                                  {"wind_from", "wind_direction_10m", 0, 360},
                                  {"uv", "uv_index", 0, 25},
                                  {"visibility_km", "visibility", 0, 500'000, 1000}};
constexpr Figure day_figures[] = {{"high_c", "temperature_2m_max", -90, 60},
                                  {"low_c", "temperature_2m_min", -90, 60},
                                  {"rain_mm", "precipitation_sum", 0, 2000},
                                  {"rain_percent", "precipitation_probability_max", 0, 100},
                                  {"wind_kmh", "wind_speed_10m_max", 0, 500},
                                  {"gust_kmh", "wind_gusts_10m_max", 0, 500},
                                  {"wind_from", "wind_direction_10m_dominant", 0, 360},
                                  {"uv", "uv_index_max", 0, 25}};

double to_a_tenth(double degrees) {
    return std::round(degrees * 10) / 10 + 0.0;  // never "-0.0"
}

std::string names_of(const auto& figures) {
    std::string all;
    for (const Figure& f : figures) all += std::string(",") + f.theirs;
    return all;
}

json figure(const json& from, const Figure& f) {
    const auto n = number_of(from, f.theirs);
    // And no "-0", which Open-Meteo does send.
    return n && *n >= f.least && *n <= f.most ? json(*n / f.divided_by + 0.0) : json();
}

json code_of(const json& from) {
    const double code = number_of(from, "weather_code").value_or(-1);
    return code >= 0 && code <= 99 && codes.contains(static_cast<int>(code)) ? json(static_cast<int>(code))
                                                                             : json();
}

// "2027-01-01T08:06" to "08:06": the clock there, which can be changed in between.
std::string clock_of(const json& from, const char* field) {
    const std::string time = text_of(from, field, 20);
    return time.size() == 16 && utc_of(time + ":00") ? time.substr(11) : "";
}

std::string date_of(double utc) {
    const auto t = static_cast<std::time_t>(utc);
    std::tm d{};
    gmtime_r(&t, &d);
    char date[16];
    std::strftime(date, sizeof date, "%Y-%m-%d", &d);
    return date;
}

struct Bad {
    const char *what, *figure;
    double from, serious_from;
};
constexpr Bad limits[] = {{"gusts", "gust_kmh", 65, 90},
                          {"rain", "rain_mm", 50, 100},
                          {"heat", "high_c", 36, 40},
                          {"cold", "low_c", -12, -20},
                          {"uv", "uv", 11, 1000}};

// Everything that looks bad on that day.
std::vector<json> bad_on(const json& day, int number) {
    std::vector<json> all;
    const auto add = [&](const char* what, const json& value, bool serious) {
        all.push_back({{"what", what}, {"day", number}, {"value", value}, {"serious", serious}});
    };
    if (const int code = day["code"].is_null() ? 0 : day["code"].get<int>(); code >= 95)
        add("thunder", code, code > 95);
    for (const Bad& b : limits) {
        const json& n = day[b.figure];
        if (n.is_null()) continue;
        const double sign = b.from < 0 ? -1 : 1, value = sign * n.get<double>();
        if (value >= sign * b.from) add(b.what, n, value >= sign * b.serious_from);
    }
    return all;
}
}  // namespace

Position rounded(const Position& you) {
    return {to_a_tenth(you.lat), to_a_tenth(you.lon)};
}

std::string question_for(const Position& you) {
    const Position p = rounded(you);
    char place[80];
    std::snprintf(place, sizeof place, "latitude=%.1f&longitude=%.1f", p.lat, p.lon);
    return "/v1/forecast?" + std::string(place) +
           "&timezone=auto&forecast_days=" + std::to_string(most_days) + "&current=weather_code,is_day" +
           names_of(now_figures) + "&daily=weather_code,sunrise,sunset" + names_of(day_figures);
}

std::optional<json> read_forecast(const std::string& body) {
    const auto all = read_json(body);
    if (!all || !all->is_object()) return {};
    const auto current = all->find("current"), daily = all->find("daily");
    if (current == all->end() || !current->is_object() || daily == all->end() || !daily->is_object())
        return {};
    json now{{"code", code_of(*current)}, {"day", number_of(*current, "is_day").value_or(1) != 0}};
    for (const Figure& f : now_figures) now[f.ours] = figure(*current, f);
    json days = json::array();
    // Each figure has a list of its own, with one for each day.
    for (size_t i = 0; i < std::min(list_of(*daily, "time").size(), most_days); ++i) {
        json that_day = json::object();
        for (const auto& [name, list] : daily->items())
            if (list.is_array() && i < list.size()) that_day[name] = list[i];
        const std::string date = text_of(that_day, "time", 10);
        if (!utc_of(date + "T00:00:00")) return {};
        json day{{"date", date},
                 {"code", code_of(that_day)},
                 {"sunrise", clock_of(that_day, "sunrise")},
                 {"sunset", clock_of(that_day, "sunset")}};
        for (const Figure& f : day_figures) day[f.ours] = figure(that_day, f);
        days.push_back(std::move(day));
    }
    if (days.empty() || now["temp_c"].is_null()) return {};
    const double offset = std::clamp(number_of(*all, "utc_offset_seconds").value_or(0), -50'400.0, 50'400.0);
    return json{{"now", now}, {"days", days}, {"offset_s", offset}};
}

void drop_past(json& forecast, double utc) {
    json& days = forecast["days"];
    const std::string today = date_of(utc + forecast["offset_s"].get<double>());
    while (!days.empty() && days[0]["date"].get<std::string>() < today) days.erase(0);
    if (days.empty()) forecast["now"] = nullptr;
}

json take_care(const json& days) {
    json worst;
    for (size_t i = 0; i < days.size(); ++i) {
        if (i == 2 && !worst.is_null()) break;  // later only counts when today and tomorrow are fine
        for (json& bad : bad_on(days[i], static_cast<int>(i)))
            if (worst.is_null() || (bad["serious"] && !worst["serious"])) worst = std::move(bad);
    }
    return worst;
}
}  // namespace ox::online::weather
