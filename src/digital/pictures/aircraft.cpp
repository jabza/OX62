#include "aircraft.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "ground_stations.hpp"

namespace ox::digital {
namespace {
constexpr double leaves_s = 30 * 60;
constexpr size_t most_aircraft = 64, most_messages = 100, longest_text = 2000, longest_name = 12;

const json& at(const json& j, const char* key) {
    static const json none;
    const auto it = j.is_object() ? j.find(key) : j.end();
    return j.is_object() && it != j.end() ? *it : none;
}

bool is(const json& j, bool wanted) {
    return j.is_boolean() && j.get<bool>() == wanted;
}

// Plain letters. The dots before a registration are only there to fill it up.
std::string name(const json& j) {
    std::string out;
    if (!j.is_string()) return out;
    for (const char c : j.get_ref<const std::string&>())
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c == '-' && !out.empty())) out += c;
    return out.size() <= longest_name ? out : "";
}

std::string text(const json& j) {
    std::string out;
    if (!j.is_string()) return out;
    for (const char c : j.get_ref<const std::string&>()) {
        if (out.size() >= longest_text) break;
        if (c == '\r') continue;
        out += c == '\n' || (c >= ' ' && c < 127) ? c : ' ';
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\n')) out.pop_back();
    return out;
}

std::string on_one_line(std::string s) {
    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
}

std::optional<Position> position(const json& j) {
    const json &lat = at(j, "lat"), &lon = at(j, "lon");
    if (!lat.is_number() || !lon.is_number()) return {};
    const Position p{lat.get<double>(), lon.get<double>()};
    if (!(std::abs(p.lat) <= 90) || !(std::abs(p.lon) <= 180)) return {};  // how it says that it doesn't know
    return p;
}

std::string words(const Position& p) {
    char out[64];
    std::snprintf(out, sizeof out, "Position %.1f %c, %.1f %c", std::abs(p.lat), p.lat < 0 ? 'S' : 'N',
                  std::abs(p.lon), p.lon < 0 ? 'W' : 'E');
    return out;
}

json name_or_null(const std::string& s) {
    return s.empty() ? json() : json(s);
}
}  // namespace

bool AircraftHeard::hear(const std::string& line, double time) {
    const json all = json::parse(line, nullptr, false);
    const json &frame = at(all, "hfdl"), &link = at(frame, "lpdu"), &data = at(link, "hfnpdu");
    if (!is(at(link, "err"), false) && !is(at(at(frame, "spdu"), "err"), false)) return false;
    if (!is(at(link, "err"), false) || !is(at(data, "err"), false)) return true;

    std::string icao = name(at(at(link, "ac_info"), "icao"));
    if (icao.empty()) icao = name(at(at(at(link, "src"), "ac_info"), "icao"));
    const json& acars = at(data, "acars");
    const bool says = is(at(acars, "err"), false) && is(at(acars, "crc_ok"), true);
    std::string flight = name(at(data, "flight_id"));
    if (says && flight.empty()) flight = name(at(acars, "flight"));
    const std::string registration = says ? name(at(acars, "reg")) : "";
    Aircraft* a = find(icao, flight, registration, time);
    if (!a) return true;

    std::optional<Position> place = position(at(data, "pos"));
    if (says) {
        positions(acars, place);
        const std::string message = text(at(acars, "msg_text"));
        ++a->count;
        ++said_;
        a->text = on_one_line(message);
        messages_.push_back({a->flight, a->registration, time, message});
        if (messages_.size() > most_messages) messages_.pop_front();
    }
    if (place) {
        a->place = place;
        if (a->text.empty()) a->text = words(*place);
    }
    return true;
}

// ADS-C: only what it reports of itself.
void AircraftHeard::positions(const json& acars, std::optional<Position>& place) {
    const json &arinc = at(acars, "arinc622"), &reports = at(arinc, "adsc");
    if (!is(at(arinc, "crc_ok"), true) || !is(at(reports, "err"), false)) return;
    for (const json& tag : at(reports, "tags"))
        for (const char* kind : {"basic_report", "emerg_basic_report", "lat_dev_change_event",
                                 "vspd_chg_event", "alt_range_event", "wpt_change_event"})
            if (const auto p = position(at(tag, kind))) place = p;
}

// The one that has any of these names, or a new one. Nothing without a name.
AircraftHeard::Aircraft* AircraftHeard::find(const std::string& icao, const std::string& flight,
                                             const std::string& registration, double time) {
    std::erase_if(aircraft_, [&](const Aircraft& a) { return time - a.time > leaves_s; });
    if (icao.empty() && flight.empty() && registration.empty()) return nullptr;
    const auto same = [](const std::string& a, const std::string& b) { return !a.empty() && a == b; };
    auto it = std::find_if(aircraft_.begin(), aircraft_.end(), [&](const Aircraft& a) {
        return same(a.icao, icao) || same(a.registration, registration) || same(a.flight, flight);
    });
    if (it == aircraft_.end()) {
        if (aircraft_.size() >= most_aircraft)
            aircraft_.erase(
                std::min_element(aircraft_.begin(), aircraft_.end(),
                                 [](const Aircraft& a, const Aircraft& b) { return a.time < b.time; }));
        it = aircraft_.emplace(aircraft_.end());
    }
    if (!icao.empty()) it->icao = icao;
    if (!flight.empty()) it->flight = flight;
    if (!registration.empty()) it->registration = registration;
    it->time = time;
    return &*it;
}

json AircraftHeard::aircraft(double time, const std::optional<Position>& here) const {
    std::vector<Aircraft> all = aircraft_;
    std::erase_if(all, [&](const Aircraft& a) { return time - a.time > leaves_s; });
    std::sort(all.begin(), all.end(), [](const Aircraft& a, const Aircraft& b) { return a.time > b.time; });
    json out = json::array();
    for (const Aircraft& a : all) {
        json j{{"flight", name_or_null(a.flight.empty() && a.registration.empty() ? a.icao : a.flight)},
               {"registration", name_or_null(a.registration)},
               {"lat", nullptr},
               {"lon", nullptr},
               {"km", nullptr},
               {"direction", nullptr},
               {"time", a.time},
               {"text", a.text},
               {"count", a.count}};
        if (a.place) {
            j["lat"] = a.place->lat;
            j["lon"] = a.place->lon;
            if (here)
                j["km"] = std::lround(km_between(*here, *a.place)),
                j["direction"] = direction(*here, *a.place);
        }
        out.push_back(std::move(j));
    }
    return out;
}

json AircraftHeard::messages() const {
    json out = json::array();
    for (auto m = messages_.rbegin(); m != messages_.rend(); ++m)
        out.push_back({{"flight", name_or_null(m->flight)},
                       {"registration", name_or_null(m->registration)},
                       {"time", m->time},
                       {"text", m->text}});
    return out;
}
}  // namespace ox::digital
