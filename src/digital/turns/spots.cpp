#include "spots.hpp"

#include <cmath>
#include <set>
#include <sstream>

#include "common/geo.hpp"

namespace ox::digital {
namespace {
constexpr size_t most = 500;
constexpr size_t most_countries = 1000;
constexpr size_t asked_at_once = 100;    // Stations answers no more
constexpr auto together = Millis(1000);  // those of one turn come at almost the same time

struct Message {
    std::string call, grid;
    int dbm = 0;
};

// "Q0ABC IO91 37", "Q0ABC/P 37", "<Q0ABC/P> IO91WM 37", or "<...>" for a callsign that isn't known yet.
std::optional<Message> parts_of(const std::string& text) {
    std::istringstream in(text);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back(w);
    if (words.size() < 2 || words.size() > 3) return {};
    Message m;
    m.call = words[0];
    std::erase_if(m.call, [](char c) { return c == '<' || c == '>'; });
    if (words.size() == 3) m.grid = words[1];
    try {
        m.dbm = std::stoi(words.back());
    } catch (const std::exception&) {
        return {};
    }
    if (!grid_position(m.grid)) m.grid.clear();
    if (m.call.empty() || m.call == "..." || m.dbm < -30 || m.dbm > 60) return {};
    return m;
}

double tenth(float v) {
    return std::round(static_cast<double>(v) * 10) / 10;
}
}  // namespace

Spots::Spots(Digital& digital)
    : digital_(digital),
      stations_(digital.service().bus(), "Stations"),
      logbook_(digital.service().bus(), "Logbook") {}

void Spots::read(const Row& row) {
    const auto message = parts_of(row.text);
    if (!message) return;
    const Open& open = *digital_.open_now();
    const int64_t hz = open.hz + std::lround(row.hz);
    spots_.push_front({{"time", row.time},
                       {"call", message->call},
                       {"grid", message->grid},
                       {"country", ""},
                       {"flag", ""},
                       {"lat", nullptr},
                       {"lon", nullptr},
                       {"placed_by", nullptr},
                       {"km", nullptr},
                       {"power_dbm", message->dbm},
                       {"band", open.band},
                       {"snr_db", std::lround(row.snr_db)},
                       {"drift_hz", tenth(row.drift_hz)},
                       {"late_s", tenth(row.late_s)},
                       {"hz", hz}});
    place(spots_.front());
    if (spots_.size() > most) spots_.pop_back();
    heard_.push_back({{"call", message->call},
                      {"grid", message->grid},
                      {"hz", hz},
                      {"mode", "WSPR"},
                      {"snr", std::lround(row.snr_db)},
                      {"time", static_cast<int64_t>(row.time)}});
    if (!telling_)
        telling_ = digital_.loop().after(together, [this] {
            telling_ = 0;
            tell();
        });
}

json Spots::newest_first() const {
    return json(spots_);
}

// On the map by the grid square, else in the middle of the country.
void Spots::place(json& spot) const {
    auto at = grid_position(spot["grid"].get<std::string>());
    const char* by = "grid";
    if (const auto c = countries_.find(spot["call"]); c != countries_.end() && c->second.contains("iso")) {
        spot["country"] = c->second.value("name", "");
        spot["flag"] = c->second.value("iso", "");
        if (!at) {
            at = Position{c->second.value("lat", 0.0), c->second.value("lon", 0.0)};
            by = "country";
        }
    }
    if (!at) return;
    spot.update({{"lat", at->lat}, {"lon", at->lon}, {"placed_by", by}});
    if (const auto here = grid_position(digital_.me().grid)) spot["km"] = std::lround(km_between(*here, *at));
}

void Spots::tell() {
    digital_.service().changed("spots");
    logbook_.listen("heard_add", std::exchange(heard_, json::array()));
    std::set<std::string> unknown;
    for (const json& s : spots_)
        if (const std::string call = s["call"]; !countries_.contains(call) && unknown.size() < asked_at_once)
            unknown.insert(call);
    if (!unknown.empty())
        stations_.look("country_of", {{"calls", unknown}}, [this](const Answer& a) {
            if (a.ok) countries(a.value);
        });
}

void Spots::countries(const json& answer) {
    if (countries_.size() > most_countries) countries_.clear();
    for (const json& c : answer) countries_[c.value("call", "")] = c;
    for (json& s : spots_) place(s);
    digital_.service().changed("spots");
}
}  // namespace ox::digital
