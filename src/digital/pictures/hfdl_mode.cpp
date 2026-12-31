#include "hfdl_mode.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "common/mcp.hpp"
#include "hfdl_reader.hpp"

namespace ox::digital {
namespace {
constexpr const char* chosen = "pictures.station";
}

HfdlMode::HfdlMode(Digital& digital) : digital_(digital) {
    Service& service = digital.service();
    service.look("aircraft", [this](const json&, const Caller&) {
        return heard_.aircraft(digital_.clock().now(), here());
    });
    service.look("aircraft_messages", [this](const json&, const Caller&) { return heard_.messages(); });
    service.look("aircraft_signals", [this](const json&, const Caller&) { return signals(); });
    service.look("ground_stations", [this](const json&, const Caller&) { return stations(); });
    digital.on_listen("ground_station", [this](const json& a, const Caller& caller) -> json {
        not_from_mcp(caller);  // it's remembered. MCP tunes to a station itself
        choose(a.at("id").get<int>());
        return nullptr;
    });
    // One that nobody hears any more leaves the list.
    leaving_ = digital.loop().every(Millis(60'000), [this] {
        const size_t n = heard_.aircraft(digital_.clock().now(), {}).size();
        if (n != shown_) digital_.service().changed("aircraft");
        shown_ = n;
    });
}

HfdlMode::~HfdlMode() {
    digital_.loop().cancel(leaving_);
}

Mode HfdlMode::mode() {
    Mode m;
    m.name = "hfdl";
    m.label = "HFDL";
    m.mark_hz = 0;
    // None of them is in a ham band, so the first is where it opens.
    m.places = [this](const std::string&, int) {
        std::vector<Place> out;
        for (const int k : khz()) out.push_back({"", k * int64_t{1000}});
        return out;
    };
    m.reader = [this](const Start& start) {
        return std::make_unique<HfdlReader>(
            start.loop,
            [this] {
                const Open* open = digital_.open_now();
                return open ? open->hz : 0;
            },
            [this](const std::string& line) { heard(line); });
    };
    return m;
}

std::optional<Position> HfdlMode::here() const {
    return grid_position(digital_.me().grid);
}

const GroundStation& HfdlMode::station() const {
    if (const GroundStation* s = ground_station(digital_.kept().get(chosen, 0))) return *s;
    const auto me = here();
    return nearest_ground_station(me ? &*me : nullptr);
}

std::vector<int> HfdlMode::khz() const {
    const GroundStation& s = station();
    return best_first(s, sun_up(here().value_or(s.place), static_cast<time_t>(digital_.clock().now())));
}

json HfdlMode::stations() const {
    const auto me = here();
    std::vector<GroundStation> all = ground_stations();
    if (me)
        std::sort(all.begin(), all.end(), [&](const GroundStation& a, const GroundStation& b) {
            return km_between(*me, a.place) < km_between(*me, b.place);
        });
    json out = json::array();
    for (const GroundStation& s : all)
        out.push_back({{"id", s.id},
                       {"name", s.name},
                       {"lat", s.place.lat},
                       {"lon", s.place.lon},
                       {"km", me ? json(std::lround(km_between(*me, s.place))) : json()},
                       {"khz", s.khz},
                       {"here", s.id == station().id}});
    return out;
}

void HfdlMode::choose(int id) {
    if (!ground_station(id)) throw Refused("There is no ground station with that number.");
    digital_.kept().set(chosen, id);
    const Open* open = digital_.open_now();
    if (open && open->mode->name == "hfdl") digital_.tune(khz().front() * int64_t{1000});
    digital_.service().changed("ground_stations");
}

void HfdlMode::begins() {
    signals_ = 0;
    since_ = digital_.clock().now();
    digital_.service().changed("aircraft_signals", signals());
}

json HfdlMode::signals() const {
    return {{"count", signals_}, {"since_time", since_ ? json(since_) : json()}};
}

void HfdlMode::heard(const std::string& line) {
    const double now = digital_.clock().now();
    const size_t before = heard_.said();
    if (!heard_.hear(line, now)) return;
    ++signals_;
    shown_ = heard_.aircraft(now, {}).size();
    digital_.service().changed("aircraft_signals", signals());
    digital_.service().changed("aircraft");
    if (heard_.said() != before) digital_.service().changed("aircraft_messages");
}
}  // namespace ox::digital
