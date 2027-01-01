#pragma once
// A forecast as Open-Meteo gave it for 51.5, 0.0 on 2027-01-01, and a chart and a warning as Digital says
// them.
#include <nlohmann/json.hpp>
#include <string>

namespace ox::online::weather {
using json = nlohmann::json;

inline const std::string a_forecast = R"({"latitude":51.508366,"longitude":0.0135650635,
"generationtime_ms":0.5102157592773438,"utc_offset_seconds":0,"timezone":"Europe/London","timezone_abbreviation":"GMT",
"elevation":4.0,"current_units":{"time":"iso8601","interval":"seconds","weather_code":"wmo code","is_day":"",
"temperature_2m":"°C","wind_speed_10m":"km/h","visibility":"m"},"current":{"time":"2027-01-01T06:30","interval":900,
"weather_code":51,"is_day":0,"temperature_2m":4.5,"apparent_temperature":0.8,"relative_humidity_2m":83,
"cloud_cover":100,"precipitation":0.08,"pressure_msl":987.4,"wind_speed_10m":12.6,"wind_gusts_10m":25.9,
"wind_direction_10m":118,"uv_index":0.00,"visibility":14620.00},"daily":{"time":["2027-01-01","2027-01-02",
"2027-01-03","2027-01-04","2027-01-05","2027-01-06"],"weather_code":[63,51,53,3,55,3],"sunrise":["2027-01-01T08:05",
"2027-01-02T08:05","2027-01-03T08:05","2027-01-04T08:04","2027-01-05T08:04","2027-01-06T08:04"],"sunset":[
"2027-01-01T16:01","2027-01-02T16:02","2027-01-03T16:03","2027-01-04T16:04","2027-01-05T16:05","2027-01-06T16:07"],
"temperature_2m_max":[4.6,5.7,4.9,4.7,8.6,7.9],"temperature_2m_min":[3.4,2.4,-0.3,1.8,2.1,6.6],"precipitation_sum":[
10.30,0.20,2.70,0.00,6.90,0.00],"precipitation_probability_max":[100,2,51,18,41,37],"wind_speed_10m_max":[23.8,14.8,
11.9,12.2,19.4,18.4],"wind_gusts_10m_max":[49.0,29.5,23.0,24.1,39.6,36.4],"wind_direction_10m_dominant":[324,293,259,
291,205,250],"uv_index_max":[0.15,0.25,1.05,1.15,0.50,0.45]}})";

// dial_hz: where the radio is, 1.5 kHz below the station.
inline json a_chart(const std::string& file, double time, int64_t dial_hz, int lines = 1300,
                    const json& mark = 80) {
    return {{"file", file},     {"time", time}, {"hz", dial_hz}, {"lines", lines}, {"ended", !mark.is_null()},
            {"complete", true}, {"mark", mark}};
}

inline json a_warning(const std::string& letter, int number, double time, const std::string& text,
                      int missing = 0) {
    return {{"id", 1},          {"time", time}, {"letter", letter},   {"kind", "Gale warning"},
            {"number", number}, {"text", text}, {"missing", missing}, {"complete", true}};
}
}  // namespace ox::online::weather
